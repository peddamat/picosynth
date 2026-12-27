# Audio engine

Everything that runs on the audio thread: the sequencer, eight tracks, the mix and the effects. The code is in
`src/engine`, and its entry point is `AudioCore::Process`. For the threads around it see
[ARCHITECTURE.md](ARCHITECTURE.md).

## Rules on this thread

No allocation, locks, I/O, logging or USB in `AudioCore::Process` or anything it calls. This includes all
`VoiceEngine` methods except `Init`, the constructor and the destructor. A period is 2.67 ms, and a missed one is
heard as a click. `TestNoHeap` in `audio_test` catches allocation, but not a lock or a system call.

The engine always computes at 48 kHz in control blocks of 16 frames (`Config.h`). `Process` can be asked for any
number of frames. It keeps the rest of a control block for the next call, so the output does not depend on the
sound card's period.

> `AlsaBackend` also opens cards that only do 44.1 or 96 kHz. Nothing converts the rate, so pitch and tempo are
> wrong there. An MK3 runs at 48 kHz.

## One control block

```mermaid
flowchart TB
    ev["1. Take all AudioEvents"] --> pat["2. Read PatternSwitch, then PatternState"]
    pat --> seq["3. Sequencer::AdvanceBlock:<br/>notes and locks"]
    seq --> pub["4. New step: end stale locks, publish the playhead"]
    pub --> duck["5. StepDucking: pump, DRUM BREAK, SOLO"]
    duck --> tracks["6. Each sounding track:<br/>engine → TrackStrip → swap fade → MixTrack"]
    tracks --> fx["7. MasterThrows of the drums and of the rest,<br/>then RenderEffects: delay, then Clouds"]
    fx --> thr["8. MasterThrows: stutter, sweeps, bitcrush"]
    thr --> pre["9. Browser preview"]
    pre --> lim["10. Master volume → Limiter → meters"]
```

Two parts of the order are easy to break:

- **The switch is read before the pattern.** The input thread publishes a `PatternState` that contains a switch
  only after the switch happened. Read the other way round, there could be a block with neither.
- **Events come before the sequencer**, so a knob that was turned is in place when the step plays.

### Signal path

```mermaid
flowchart LR
    e["VoiceEngine<br/>mono or stereo"] --> f["Low-pass<br/>12 dB/oct"] --> a["Envelope<br/>and mute"] --> g["Trim, level, pan,<br/>pump, breaks"]
    g --> mix(("Mix"))
    g -- "SEND A" --> ba["Clouds"]
    g -- "SEND B" --> bb["Ping-pong delay"]
    bb -- "DLY > CLD" --> ba
    ba -- return --> mix
    bb -- return --> mix
    mix --> t["Throws"] --> m["Volume<br/>x 0.7"] --> l["Limiter<br/>-0.3 dBFS"]
```

Sends are taken after level, pan and pump. The trim is the gain that comes with a track's
sound (`TrackTrim`), on top of its level. A muted track sends nothing new, but its echoes ring out. The preview
joins between the throws and the volume, so it has no effects but cannot exceed the limiter.

### Idle tracks cost nothing

`TrackActive` decides whether a track is computed. An engine with its own envelope answers with `IsActive`,
otherwise the envelope in `TrackStrip` decides. An engine that never becomes inactive wastes CPU and keeps its
track light on. One that becomes inactive too early cuts off its tail.

Clouds and the delay rest in the same way when nothing audible goes in or comes out.

### Smoothing

Knobs would click if they jumped. `Smoother` is a one-pole filter that is stepped once per control block and
settles in about 10 ms. Gains are also interpolated between two blocks. While a track is silent its values jump
to their targets (`SnapTargets`, `SnapSends`), so that a new note starts with the right sound.

## Engines

Every engine implements `VoiceEngine` (`src/engine/VoiceEngine.h`), so any track can use any of them.

| Engine | Class | Notes | Envelope | Output | Knobs 1 to 4 |
|---|---|---|---|---|---|
| DAISY VA | `DaisyVoice` | 1 | Strip, or of its patch | Mono, or of its patch | SHAPE, DETUNE, FOLD, SUB |
| PLAITS | `PlaitsVoice` | 1 | Own, or of its patch | Mono, or of its patch | MODEL (24), HARMONICS, TIMBRE, MORPH |
| POLY | `PolyVoice` | 8, or 6 with two stacks of saws | Own | Stereo | BLEND, SPREAD, ATTACK, RELEASE |
| KIT | `KitVoice` | 16 drums, one for each pad | Own | Stereo | TUNE, LENGTH, TONE, PUNCH |
| DAISY DRUM | `DaisyDrumVoice` | Kick, snare and hat at once | Own | Mono | TUNE, DECAY, PUNCH, NOISE. For old songs, `ENGINE` does not offer it |
| MSFA DX7 | `Dx7Voice` | 8 | Own | Mono | ALGO, RATIO, INDEX, FEEDBACK |
| SAMPLER | `SampleVoice` | 4, plus 4 that fade out | Own | As the file | START, END, SLICES, PITCH |
| SOUNDFONT | `SoundFontVoice` | 4, on 16 voices | Own | Stereo | BANK, PRESET, DETUNE, STEREO |

Knobs 5 to 8 are the same everywhere: CUTOFF, RESO, DECAY and FX SEND (which is SEND A in the mixer).

### Patches

A knob is something to turn while playing. What makes a sound beyond the knobs is its `EnginePatch`: 128 bytes that travel
with the track, the sound, the project, copies and undo. An engine gets it when it is made, so a new patch is an engine swap.

| Engine | The patch holds | Fields |
|---|---|---|
| `DX7` | The voice as in a `.syx` bank | `Dx7Bank.h` |
| `KIT` | 8 bytes for each pad: drum, tuning, length, tone, punch, level, pan, choke group and drive | `Kit.h` |
| `POLY` | Two oscillators (interval, wave, sync, FM, ring, own tables), sub, noise, filter, envelopes, LFO, `Colour` | `Poly.h` |
| `DAISY VA`, `PLAITS` | An envelope, filter type, LFO, envelopes for pitch and knobs, `Colour` | `Tone.h` |

`Colour` is the end of a patched sound: the resonances of a vowel or a wooden body, drive, crush, one effect (chorus,
ensemble, phaser, flanger, rotary, autopan) and a high-pass. `DAISY VA` and `PLAITS` without a patch play as they always did,
through the filter of the strip.

Details that are not obvious from the code:

- **Plaits** has its internal block size patched from 12 to 16 frames, so one call is one control block. It also
  has its pitch table corrected for a true 48 kHz.
- **MSFA** computes blocks of 64 samples. `Dx7Voice` hands them out in parts of 16.
- **DAISY DRUM** picks the drum by note name: C and C# kick, D to E snare, F to G# closed hat, A to B open hat.
  The kick and hats are Plaits' models, and the snare is DaisySP's.
- **SAMPLER** plays chromatically around note 48 with one slice. With more, note 36 is the first slice. Positions
  are 32.32 fixed point. Three silent frames around each sample make bounds checks for the interpolation unnecessary.
- **SOUNDFONT** shares the presets and samples of a font between tracks. Only the voices belong to the engine.
  They are allocated in `Init`, on the input thread.

### Parameters

A knob is a float from 0 to 1 everywhere: in `Model`, in events, in locks and in macros. `Params.cpp` turns it into
Hz, cents or a name, both for the DSP and for the screen. **Never convert a knob value anywhere else.**

An 8-bit lock value also has to select the same item of a list as the knob. Functions such as `PlaitsModelIndex`
take care of that.

`AudioCore` keeps two values for each knob that can be locked:

| | Set by | Used when |
|---|---|---|
| `baseParams_` | Turning the knob (`SetBase`) | No lock holds it |
| The locked value | A step (`ApplyLocks`), with a bit in `lockMask_` | Until it is restored |

A step holds up to four locks. A lock ends with the next note that does not lock the same knob, when the knob is
turned, when no step of the pattern locks that knob any more, or when a note is played by hand after a stop.
Steps without a note can have locks too, and those change the sound of the note that still rings.

### Changing the engine of a track

Engines are constructed and destroyed on the input thread, and the audio thread only changes a pointer. Each
track therefore has two buffers (`EngineStorage storage[2]`), and one of them is free.

```mermaid
sequenceDiagram
    participant I as Input thread
    participant A as Audio thread
    I->>I: BeginSwap: construct in the spare buffer, Init, set 8 knobs
    I->>A: AudioEvent SwapEngine (buffer number)
    A->>A: fade the old engine out over 96 samples (at once if silent)
    A->>A: CompleteSwap: change the active buffer, play a deferred note
    A->>I: RetireEvent (old buffer)
    I->>I: DrainRetired: destroy the old engine, the buffer is free again
```

- A track can have only one swap on its way. `App::pendingEngine_` holds the newest wish until the buffer is free,
  so turning quickly through engines skips some.
- A note that arrives during the fade waits for the new engine. Only the newest one is kept.
- The engine holds a `shared_ptr` to its sample or font. It is released in the destructor, so files are also freed
  on the input thread, and never while they are played.

The browser preview is a ninth voice that uses the same way back. It has only one buffer, so the caller stops the
old preview and waits for `!PreviewBusy()`.

## Sequencer

`Sequencer` (`src/engine/Sequencer.h`) counts samples on the audio thread and calls back for every note and lock.

- **One global step counter.** Each track plays `global step % its length`. Tracks with different lengths drift
  against each other on purpose, and a pattern does not start at its first step when it is switched on.
- **Timing.** The start of a step is computed from its number and not added up, so it does not drift. A note then
  starts at the next control block, at most 0.33 ms late. Swing delays every second sixteenth by up to 0.375 steps.
- **Note length** is counted in sixteenths of a step, up to 64 steps, and follows the tempo.
- **Per step:** note, velocity, length, probability, condition A:B (play on pass A out of B), ratchet (1 to 4
  hits) and four locks.
- **Note repeat** uses its own clock and also runs while the sequencer is stopped. An arpeggio uses that clock too, set to
  the grid of the pattern while the sequencer plays.

A pattern is changed while it plays, so a note can lose its origin. `EndOrphan` ends it when its step was cleared
or is now behind the end, or when the track got another pattern. The latter is noticed by `source`, a number that
changes with every pattern change.

### Changing patterns exactly on the beat

The input thread sees a new step only after it has started, which is too late. It therefore hands over the next
patterns ahead of time:

```mermaid
sequenceDiagram
    participant I as Input thread
    participant A as Audio thread
    I->>I: PlanSwitch: which patterns, at which step (bar, half or quarter)
    I->>A: PatternSwitch (id 7, atStep 32, patterns, mutes)
    Note over A: steps up to 31 play the old PatternState
    A->>A: step 32: play from the switch
    A-->>I: SwitchedId = 7
    I->>I: ServicePatternQueue: make them the current patterns
    I->>A: PatternState with switchId 7
    Note over A: from now on the PatternState again
```

If the plan changes before the step, because of an edit, a new choice or a solo, the switch is sent again with a
new id. An empty one cancels it.

Mutes that wait for the next bar go the same way, as a second part of the `PatternSwitch` with its own step (`muteAtStep`)
and number (`muteId`), because patterns can switch at an earlier step. The audio thread mutes before the notes of that
step and reports `SwitchedMuteId`. The song chain uses the same way: it plans the next scene after `bars` × 16 steps.

## Effects

| Class | Where | Notes |
|---|---|---|
| `CloudsFx` | SEND A | Mutable Instruments Clouds at its own 32 kHz. Three control blocks are one block there. `SPECTRAL` is left out, because it misses the deadline |
| `StereoDelay` | SEND B | Up to 2 s, 12 lengths in steps. A new length fades in over 20 ms, so the pitch does not slide |
| `MasterThrows` | Whole mix, and once each for the dry drums and the dry rest | Stutter, reverse, tape stop, gate, two filter sweeps, bitcrush and cut. Its stutter memory always records, so a repeat can start at once |
| `Limiter` | Last | Stereo-linked, looks 1 ms ahead. Below the ceiling it changes nothing |

The other pad effects are done where they belong. The octave effects are pitch bend, DRUM BREAK and SOLO are track
gains, DELAY and CLOUDS open the sends, and FREEZE freezes Clouds. A frozen Clouds with less than a second of sound in its
memory records that first, so a project that loads with FREEZE on is not silent.

The pump starts with every note of its source track, also if that track is muted. It needs no detector, so it adds
no latency.

## What the UI gets

`AudioSnapshot` holds the scope picture, meters, the playing step and a bit for each sounding track. It is
published on a new step or scope picture, and about 30 times a second while a meter moves. `sequence` changes only
with the scope picture.

The scope shows about four cycles of the note, starting at a rising zero crossing. The trigger works on a low-passed
copy, because harmonics would make the picture jump.

## CPU

Only measurements on the board count. Timing under QEMU means nothing. Rough figures from the owner's board runs, as
a share of the 2.67 ms period:

| Load | Audio thread |
|---|---|
| Eight Plaits tracks | About 36 % |
| With delay and Clouds | 54 to 58 % |
| With delay, Clouds in `STRETCH`, pump and seven pad effects held | 69 % |

The screens need about 15 % at 30 fps. Details are in [ROADMAP.md](ROADMAP.md) and [measurements](measurements).
`App::AudioLoad` gives the smoothed load, which the web controller shows.

A new effect that is always on should cost only a few percent. Look at the *peak* of a block too. `SPECTRAL` was
fine on average and peaked at 119.9 %.

## How to

### Add an engine

1. Write a class that implements `VoiceEngine`. Get all memory in the constructor or `Init`. Decide on
   `HasOwnEnvelope`, and if it is true, implement `IsActive` so that it becomes false after the tail.
   If notes can ring on after `NoteOff`, implement `Panic` too.
2. Add it to `EngineId` in `Params.h`, before `Count`. Keep the order of the others, because `ProjectV1.cpp` turns
   the engine names of old projects into these numbers.
3. Add its name, knob names, ranges, display text and defaults in `Params.cpp`, and return true from
   `EngineAvailable` if it needs no file.
4. Add it to `AllEngines` and the `static_assert`s in `EngineSlot.h`. If it is larger than Plaits, all 17 buffers
   grow with it. Then use a pointer to memory that is allocated in `Init` instead.
5. Construct it in `AudioCore::SwapEngine`, or in `App::StartEngineSwap` if it needs a file.
6. Add its source file to `DSP_SOURCES` in `CMakeLists.txt`. The code must not depend on NaN or infinity.
7. Give it and its knobs names for project files in `Project.cpp`, where a `static_assert` reminds you, and in
   [PROJECT_FORMAT.md](PROJECT_FORMAT.md). If a knob selects from a list, add it to `ChoiceOf`.
8. Test it in `audio_test`: pitch, clicks, `TestNoHeap`, swaps and silence after the release.
9. Check the ARM build for ARMv8 instructions ([BUILD_AND_TEST.md](BUILD_AND_TEST.md#armv8-check)).

`AllEngines` does not list `SoundFontVoice`. This is safe, because `BeginSwap` checks the size of every engine
at compile time.

### Add an audio event

1. Add a type to `AudioEvent::Type` in `Events.h`, with a comment that says what `index` and `value` mean.
2. Handle it in `AudioCore::Apply`. If it holds something down, end it in the `Panic` case too.
3. Send it with `App::SendToAudio`, from the input thread only.
4. Send it in `TestNoHeap`.

### Add an effect knob

1. Add a slot to `FxSlot`. Slots from `kPumpSource` on are after `kNumProjectFx`, the number that version 1
   projects contain. Leave that number as it is.
2. Add its name, default and text in `Params.cpp`, and its place on a page in `FxSlotAt`.
3. Apply it in `AudioCore::SetFx`.
4. Add it to the project format ([STORAGE.md](STORAGE.md#add-a-field-to-the-project)).
