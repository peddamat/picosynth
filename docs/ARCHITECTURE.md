# Architecture

How MONAD-PICO works as a whole: the layers, the threads, how they talk, and what happens from a pad
hit to a sound and a picture. Start here if you are new to the code.

| Document | Contents |
|---|---|
| This one | Layers, threads, channels, main data flows, memory, start and stop |
| [AUDIO_ENGINE.md](AUDIO_ENGINE.md) | Everything on the audio thread. How to add an engine or an effect |
| [UI_AND_INPUT.md](UI_AND_INPUT.md) | Controls, screens, lights and the controller backends. How to add a page or button |
| [STORAGE.md](STORAGE.md) | Loader thread, sample RAM, projects and bundles. How to add a project field |
| [BUILD_AND_TEST.md](BUILD_AND_TEST.md) | Targets, dependencies, what each test catches, CI |

These describe *how* the code works. Why it is that way is in [DECISIONS.md](DECISIONS.md), the status is
in [ROADMAP.md](ROADMAP.md), and the rules for changing it are in [AGENTS.md](../AGENTS.md).

## The system

One static C++17 binary runs on a Luckfox Pico Mini B: one Cortex-A7 core at 1.2 GHz and 64 MB of RAM. A
Maschine MK3 on USB is the controller, both screens and the sound card. The same core code runs in a desktop
simulator.

```mermaid
flowchart TB
    subgraph hal["src/hal: the hardware, behind two interfaces"]
        direction LR
        mk3["Mk3Backend<br/>SdlMk3 · WebMk3 · Mk3Usb"]
        audio["AudioBackend<br/>PortAudio · ALSA · null"]
    end
    app["src/app: App, SampleLoader, Project"]
    ui["src/ui: Ui, views, Framebuffer"]
    engine["src/engine: AudioCore, Sequencer, engines, effects"]
    core["src/core: SpscRing, Snapshot, Config, Events"]
    hal --> app
    app --> ui
    app --> engine
    ui --> engine
    engine --> core
```

An arrow means "calls or uses". Two of them need a comment:

- `src/hal` has two sides. The interfaces (`Mk3Backend.h`, `AudioBackend.h`) are used by `App`. The programs
  in `src/hal/desktop/main.cpp` and `src/hal/linux/main.cpp` create the backends and the `App`.
- `src/ui` uses `src/engine` for constants, state types and display text, never to make sound. This is how the
  screen always shows the value that the DSP uses (`Params.h`).

Everything except `src/hal/desktop` and `src/hal/linux` is portable C++17 and goes into one static library,
`monad_core`. All tests link against it.

## Threads

| Thread | Function | Pace | Priority on the device |
|---|---|---|---|
| Audio | `App::AudioCallback` → `AudioCore::Process` | One period of 128 frames, 2.67 ms | `SCHED_FIFO` 85, set by `AlsaBackend` |
| Input | `App::InputLoop` | Every control, at the latest every 20 ms | Default |
| UI | `App::UiLoop` | 33 ms per frame | Default |
| Loader | `SampleLoader::Loop` | Looks for requests every 20 ms | Nice 10, set in `main.cpp` |
| MIDI | `MidiPort::Run` | Every message | `SCHED_FIFO` 80 |
| Web server | `WebMk3` only | `poll` on its sockets | Default, 256 KB stack |
| Web files | `WebFiles::Run`, with `WebMk3` only | One request after the other | Nice 10 |
| Main | `main` | Waits for a signal. In the simulator it runs SDL | Default |

The roles are strict:

- **The input thread owns the state.** The pattern, scenes, macros, knob positions and the files on the tracks
  belong to it. Every change goes through `App::Handle` or one of the `Service...` functions, on this thread.
  This is why most of `App` needs no locks.
- **The audio thread owns the sound.** Nothing else touches a running engine, filter or effect.
- **The UI thread only reads.** It copies what it needs into a `UiState`, draws it and sends the pixels.
- **The loader thread does all file access**, so a slow card never holds up the controls, screens or sound.
  The exceptions are `App::LoadFile`, for the `--wav` option before `App::Start`, and `WebFiles`, which only shares the
  folders with it: both write under another name first, so neither sees half a file of the other.

> The input and UI threads both have the default priority and stack size, and the device program does not call
> `mlockall`. [DECISIONS.md](DECISIONS.md) plans more than that. Only `boardtest` locks its memory so far.

## Channels between threads

Threads talk only through the types below. There is no mutex between any of these threads and the audio thread.

| From → to | Channel | Carries |
|---|---|---|
| Input → audio | `SpscRing<AudioEvent, 1024>` | Notes, knobs, mutes, engine swaps, effects |
| MIDI → audio | `SpscRing<AudioEvent, 256>` | Notes and pitch wheel from a computer |
| Input → audio | `Snapshot<PatternState>` | All 8 playing patterns, tempo, swing, play, note repeat, recorded pad effects, notes just played by hand |
| Input → audio | `Snapshot<PatternSwitch>` | Patterns that take over at a later step |
| Audio → input | `SpscRing<RetireEvent, 32>` | An old engine is no longer in use and may be destroyed |
| Audio → input | Atomics `SeqStep`, `SeqPosition`, `SwitchedId` | Where the sequencer is |
| Audio → input | `Snapshot<SeqTime>` | Where the sequencer is and when that was, once per period. `REC` finds the time of a hit with it |
| Audio → UI | `Snapshot<AudioSnapshot>` | Scope, meters, playhead |
| Input → UI | Atomics in `App::Model` | Knobs, view, track, modes |
| Input → UI | `Snapshot`s `uiPattern_`, `uiBrain_`, `uiBank_`, `uiMacros_`, `uiSampler_` | Larger state |
| Input ↔ whoever records | Atomics in `Recorder` | Start, stop, and how far the take is. The memory of the take belongs to one side at a time |
| Input → loader | Ring of requests, 16 | List, load, save, bundle |
| Input → main | Atomics: `WantedPeriods`, `WantedBacklight`, `DeviceShown` | What the `SETTINGS` page wants from the sound card and the MK3 |
| Main → UI | `Snapshot<DeviceStatus>` | How the device is doing, for the `SETTINGS` page |
| Loader → input | Rings of results, `Snapshot<FileList>` | Loaded files, errors, file lists |

### SpscRing: every item arrives

`src/core/SpscRing.h` is a queue for exactly one writer and one reader thread. The capacity is a power of two
and the items are trivially copyable. `Push` returns false when it is full, and the writer decides what then
happens. `App::SendToAudio` waits and retries, because losing a note-off is worse than a short wait.

### Snapshot: only the newest value arrives

`src/core/Snapshot.h` is a triple buffer for one writer and one reader thread. The writer fills `Back()` and calls
`Publish()`. Neither side ever waits, and the reader always sees a whole value. There are two things to remember:

- **The reader may miss values.** Never put a one-shot flag such as `restart = true` in a snapshot. Use a
  counter, and let the reader compare it with the last one it saw. `restartCounter`, `switchId`, `source` and
  `revision` in `PatternState` work like that.
- **`Back()` does not hold the last published value.** It is an older buffer, so write all of it each time.
  `Read()` returns a reference that is valid until the next `Read()`.

### Which one to use

| You want to send | Use |
|---|---|
| Something that must happen once: a note, a swap | `AudioEvent` in the ring |
| State where only the newest counts and that belongs together | A `Snapshot` |
| One number for the UI | An atomic in `App::Model` |

Values in separate atomics are not consistent with each other. The UI may draw one frame with a new track and
an old engine. That is fine for one frame of a picture, and not for anything on the audio thread.

## From a pad to sound and light

```mermaid
sequenceDiagram
    participant B as Mk3Backend
    participant I as Input thread
    participant A as Audio thread
    participant U as UI thread
    B->>I: InputEvent PadHit (pad, velocity)
    Note over I: App::Handle, HandlePadHit:<br/>pad mode, scale and chord give the notes
    I->>A: AudioEvent NoteOn (ring)
    I->>U: Model atomics, pattern snapshot if REC is on
    Note over A: next 16-frame block:<br/>limit of all notes, engine, strip, mix, limiter
    A->>U: AudioSnapshot (scope, meters)
    Note over U: next frame: UiState,<br/>changed widgets, dirty areas
    U->>B: Blit (changed pixels), ShowPanel (lights)
```

- The audio thread reads events before every control block, but computes a whole period at once. So a live note
  waits for up to one period, 2.67 ms. The sound card's buffer of two to four periods and the limiter's 1 ms come
  on top.
- `noteTrack_` and `padHeldNotes_` in `App` remember which notes a pad started, and on which track. The note-off
  reaches the right place even if the track, octave or scale changed while the pad was held.

Three more flows are described where they belong:

- A step that plays, and a pattern that changes on the beat: [AUDIO_ENGINE.md](AUDIO_ENGINE.md#sequencer).
- A track that gets another engine: [AUDIO_ENGINE.md](AUDIO_ENGINE.md#changing-the-engine-of-a-track).
- A file that is picked in the browser: [STORAGE.md](STORAGE.md#loading-a-file-onto-a-track).

## The input loop

`App::InputLoop` waits for a control for up to 20 ms, handles it, and then calls these in this order:

| Function | Work |
|---|---|
| `ServiceStrum` | Plays the notes of a strummed chord that are still to come. While there are some, the loop waits 1 ms, not 20 |
| `ServicePerform` | Turns a long press of `PERFORM` into the pad effects page |
| `ServiceThrowLane` | Records the pad effects that are held |
| `ServicePatternQueue` | Plans pattern and scene changes, and follows the song chain |
| `ServiceBrain` | Plans the key that tracks follow, and which tracks do |
| `ServiceAutomation` | Writes moving knobs into the step that is playing |
| `ServicePage` | Lets the shown 16 steps follow the playhead |
| `ServiceEngineSwaps` | Destroys retired engines, starts swaps that were waiting |
| `ServiceLoader` | Sends load requests, takes results, previews, file lists |
| `ServiceSampling` | Follows the take, opens and closes the line input, takes saved files |
| `ServiceProjects` | Takes loaded and saved projects |

Automation comes after the pattern queue, because the step belongs to the pattern that starts with it.
These functions must return quickly. A slow one delays the next note.

## Memory

The board has 64 MB and no swap. With our own image, 36 to 39 MB are free after boot (Milestone 6a). The
largest user is the sample pool with a limit of 28 MB, so everything else has to stay small and predictable.

Sizes on the Cortex-A7, from `sizeof` at commit 255335b:

| Type | Bytes | Comment |
|---|---|---|
| `App` | 1,299,328 | One, allocated in `main`. Contains the next three |
| `SampleLoader` | 615,104 | Mostly three triple-buffered `FileList`s of 67,596 bytes |
| `AudioCore` | 512,000 | Contains 17 `EngineStorage`: 2 for each track, 1 for the preview |
| `Ui` | 528 | Its four framebuffers of 255 KB are on the heap |
| `EngineStorage` | 25,456 | As large as the largest engine, `PlaitsVoice` |
| `PatternState` | 20,928 | Three per `Snapshot` |
| `SeqTrackPattern`, `SeqStep` | 2,564 and 40 | 64 steps of up to four notes |
| `AudioEvent`, `InputEvent` | 8 | |

The effects, the delay memory and the stutter memory are allocated once, in constructors. What is allocated later is
mainly files, projects, SoundFont voices and the web controller's buffers, and never on the audio thread.

## Start and stop

`src/hal/linux/main.cpp` starts in this order:

1. Read the options, install signal handlers, set the CPU governor to `performance`.
2. Open the controller. `--auto` takes the MK3 if one is connected, otherwise the web controller on port 8080. `--mk3`
   waits until there is one (`Mk3Usb::TryOpen`, `Mk3Watch`).
3. Create the `App`, set its folders and the loader's priority. Load `--wav` files.
4. Start audio. If ALSA fails, `LinuxNullAudioBackend` keeps the clock running without sound.
5. `App::Start`: the loader, then the input and UI threads.

Audio runs before the other threads, which is safe because an empty queue means silence.

**If the MK3 is unplugged**, nothing has to be restarted. The input thread notices it (`Mk3Usb::ReadInput`), lets go of
every held pad and button, and looks for the MK3 about three times a second. `Mk3Backend::Connection` then has a new
number, which tells the UI thread to send both screens and all lights again. The main thread sees that the sound card
is gone (`AudioFallback`): until the same card is back, the song goes on with `LinuxNullAudioBackend`.

It stops in the opposite order: `App::Stop` joins the input and UI threads and then the loader, which still
writes a project that was waiting to be saved. Then audio stops, then the controller. `SIGINT` and `SIGTERM` both
do this. The simulator does the same when its window closes.

`SHUT DOWN` in the settings does the same, and then writes out the card, unmounts it and draws the last page
(`App::SayGoodbye`). The exit status is 3, which asks the start script to switch the board off.

**Always stop the device program this way when an MK3 is connected.** A process that is killed during a screen
transfer leaves the MK3's screens locked until a power cycle.

## Words

| Word | Meaning |
|---|---|
| Period | 128 frames, what the sound card asks for at a time |
| Control block | 16 frames. Events, knobs and the sequencer take effect at its start |
| Slot | A knob's number. 0-3 engine, 4-7 cutoff, resonance, decay, SEND A, 8-10 LEVEL, PAN, SEND B |
| Lock | A knob value stored in a step, for as long as that step's note is the newest |
| Bank | One of the two engine buffers of a track. Also a `.syx` file with 32 DX7 sounds |
| Page | 16 steps of a pattern. In `Ui`, the widgets of one screen |
| View, overlay | What the screens show. An overlay covers the view until it is closed |
| Throw | A pad effect that lasts as long as the pad is held, while `PERFORM` is active |
| Pump | Every note of one track takes the others down for a moment |
| Rest | Where a knob is when all macros are at 0 |
