# MONAD-PICO

Standalone groovebox for a Luckfox Pico Mini B with a Maschine MK3 as controller, screens and
sound card. It has eight tracks, six sound engines, a step sequencer, a sampler, a mixer with effects, and projects.

It runs on the Luckfox, where a web page can take the place of the MK3, and as a simulator on Windows and Linux. The
code for the real MK3 is written but not yet tested on one. `docs/ROADMAP.md` has the status.

## Documentation

| File | Contents |
|---|---|
| [`docs/MANUAL.md`](docs/MANUAL.md) | **New here? Your first hour**, step by step with pictures, from the first beat to a finished song |
| [`docs/REFERENCE.md`](docs/REFERENCE.md) | Every screen, with its picture and what each knob, key and pad does there |
| `docs/ROADMAP.md` | Status, next tasks, open questions |
| `docs/ARCHITECTURE.md` | How the program works: layers, threads, data flows, memory. Start here to work on the code |
| `docs/AUDIO_ENGINE.md` | Sequencer, engines, mixer and effects |
| `docs/UI_AND_INPUT.md` | Controls, screens, lights and controller backends |
| `docs/STORAGE.md` | Samples, projects and bundles |
| `docs/BUILD_AND_TEST.md` | Targets, dependencies, tests and CI |
| `docs/DECISIONS.md` | Why things are the way they are |
| `docs/HARDWARE.md` | Maschine MK3 protocol and Luckfox facts |
| `docs/WORKFLOWS.md` | The 20 things people do with it, how, and where they get stuck |
| `docs/WORKFLOW_PLAN.md` | Plan to make these shorter, tasks L1 to L10 |
| `docs/IMAGE_PLAN.md` | Plan for the auto-boot image (Milestone 6b) |
| `docs/design/mk3_pico_groovebox.html` | UI mockup of all four views |
| `AGENTS.md` | Instructions for coding agents |

## Build and run

You need Git, CMake 3.16 or newer and a C++17 compiler. On Windows, that is Visual Studio Build
Tools with "Desktop development with C++". The first configure downloads all libraries, such as SDL2 and DaisySP.

```
cmake -S . -B build
cmake --build build --config Release --parallel
build\Release\monad-pico.exe        (Windows)
./build/monad-pico                  (Linux)
```

On Linux, first install `libasound2-dev libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev`.

| Control | What it does |
|---|---|
| `A W S E D F T G Y H U J K` | Play notes, like a piano. With `EVENTS`, a held step, or `REC` while stopped, they set the note of the chosen step |
| `Z` / `X` | Octave down / up. On the controller and the web page: `<` and `>`, with `SHIFT` where they turn pages. The screen shows it as `OCT` |
| Drag or scroll a knob | Turn it. Hold `Shift` for fine steps |
| `1`-`8`, `F1`-`F4`, `M` | Track, view (`SOUND`, `SEQ`, `SAMPLER`, `MIX / FX`), mute |
| `M` (hold) | The page of all eight tracks. In the simulator, `1`-`8` are then pads 1 to 8 |
| `Space` | Start or stop the sequencer |
| `F5`-`F8` | The keys above the right screen. Their names are on the screen, with `Shift` other ones on some pages. `F8` is `UNDO` in `SOUND` and `SAMPLER` (the sound, with `Shift` `REDO`) and in `SEQ` (the pattern) |
| `N` | Choose the engine of the track: Up / Down to hear one, `Enter` to take it, `N` again to leave it as it was. Holding `Enter` in a view does the same until you let go |
| `L` | Solo, held as `M` (web page only) |
| Up / Down, `Enter` | 4D encoder: turn and push. In `SAMPLER`, pick a file and load it (`Shift`+`Enter`: as mono) |
| Left / Right | Octave down / up. In `SEQ`, or with step pads: the 16 steps before or after, in longer patterns |
| `Shift`+Right | Make the pattern twice as long, with its steps repeated (simulator. On the controller and the web page: `SHIFT` + `DUPLICATE`) |
| `Ctrl`+`Z`, `Ctrl`+`Y` | Undo and redo the last 16 changes to the pattern |
| `Ctrl`+`C`, `Ctrl`+`V` | Copy the pattern, and paste it into any track. On the step page: the step |
| `Ctrl`+arrow keys | Left / Right: move the pattern by a step. Up / Down: move its notes by a semitone, with `Shift` by an octave |
| `Ctrl`+`Delete` | Clear the notes of the pattern, with `Shift` the knobs locked to its steps |
| Click a step in `SEQ` | Switch it on or off (left screen). A new one gets the note that was played last on the track |
| `I` | Open the page of the selected step, on the controller `EVENTS` |
| `O` | Open or close the Song page, on the controller `SCENE`. `Shift`+`O`: the patterns, `PATTERN` |
| `F12` | `SAMPLING`: record a sample. `F11`, on the controller `REC`, starts and ends the take |
| `F10` | `NOTE REPEAT`. `Shift`+`F10`: as an arpeggio |
| `B` | Open or close the sound page. `Shift`+`B` in it: play the preview again |
| `P` | Open or close the project list. Knob 1 or the 4D encoder chooses a project, and a push opens it. Holding the push plays it too, and while something plays, turning opens and plays the next one. `Shift`+`P` at any time: save the project, without leaving the page |
| `V` | Open or close the four macros. `Shift`+`V`, then turning knobs: assign them |
| `R` | `AUTO`: record knobs into the steps while the sequencer plays |
| `C` (hold) | `ERASE`: with a knob, removes what was recorded for it |
| `Q` (hold) | `PERFORM`: click the effects and the amount on the right screen. `Shift`+`Q`: keep them there |
| `F9` | The settings of the device: sound card and buffer, backlight, pads, memory, version. On the controller `SETTINGS`, where a push of the 4D encoder takes a setting and turning changes it |
| `SHIFT` + `SELECT` (controller and web page) | `LEARN`: ten lessons on the instrument itself, see below |
| `Tab` | Show the areas sent to the screens |

**`LEARN`** teaches the instrument in ten lessons of two to five minutes, on the controller or the web page. `SHIFT` + `SELECT` opens
the list, and it opens by itself at the very first start. The 4D encoder chooses a lesson, and a push starts it. A card on the screen says
what to do and why, and the button, pad or knob that comes next blinks. Everything keeps working as always, so take your time and try
things: the lesson notices when the step is done, and leads back if something is in the way. `SELECT` shows the keys `SHOW ME`,
`SKIP`, `START OVER` and `END LESSON`. Your own song waits meanwhile and comes back when you leave the page. Only its undo list is
empty then.

DECAY fully up is `HOLD`: the note sustains while the key is down, which is handy for trying knobs. It says `FULL` for
engines whose sounds end by themselves, such as samples and drums.
The step page (`I`, on the controller `EVENTS`) has everything about one step: its note, velocity, length and chance, in
which passes of the pattern it plays, its repeats, a trick, and the knobs that are different on it. A trick changes the note
every time (`OCTAVE`, `ANY NOTE` of the scale, `LOUDNESS`) or moves on differently after it (`SKIP NEXT`, `TO START`,
`TURN BACK`). The pads choose the note, and Up /
Down goes to another step. While it is on, knobs of `SOUND`, `SAMPLER` and `MIX / FX` are locked to this step. `EVENTS`
again or `DONE` ends that. On the controller and the web page, you can also hold a step pad (after `STEP`) and turn
knobs with the other hand. A short hit adds or removes the step.
On the controller and the web page, `SHIFT` + a pad does what is printed on the pad. The `Ctrl` keys above are the same
functions. They are about what the screens show: the pattern, or the step or scene on its page. Bright pads do something
now, dim ones have nothing to do at the moment. Hold `SHIFT` for half a second on the controller or the web page, and the screens
list what it does with the buttons and pads. What does nothing now is dim. The page goes when `SHIFT` is let go, or as
soon as you use one of the functions.
The factory sounds of `SAMPLER` and `SF2` have files, which are in `presets/samples`. Start the simulator from the main folder of
the source, or say where they are with `--factory FOLDER`.

The `SAMPLER` view (`F3`) lists the WAV and SoundFont (`.sf2`) files in `--samples FOLDER` and its subfolders
(default: `samples`, on the Luckfox `/mnt/sd/SAMPLES`; up to 512 files) and loads them while everything keeps
playing. `SLICES` cuts a sample up for the pads. In a SoundFont, `BANK` and `PRESET` pick the sound.
`SAMPLING` (`F12`) records up to 30 seconds: from the line input, from the output of the groovebox, or from one track before
the mixer. `REC` starts at once, with the next sound, or at the next bar, and ends by itself after a number of bars if one
is set. `KEEP` writes the take to `TAKES` in the sample folder and loads it on the chosen track, cut into slices if you
like. `DISCARD` drops it. The simulator uses the default input of the computer.
The sound page (`B`, on the controller `BROWSER`, or a short push of the 4D encoder in `SOUND`) works in every view.
It has a tab for each kind of sound,
such as `KITS`, `BASS`, `STRINGS` or `BELLS`, and `ENGINE` narrows them to one engine. `BANKS` has the voices of 32-voice DX7
`.syx` banks in the sample folder, `FILES` the WAV files and SoundFonts. Turning to a sound puts it on the track, so it is heard through the pattern and the effects. `USE IT` or `Enter` keeps it, `UNDO` brings the old one back,
and so does leaving the page without keeping it. Files are played as a preview and loaded by `USE IT`. Left / Right
changes the tab. `docs/PRESETS.md` has the rest.
The `MIX / FX` view (`F4`) has a level, a pan and a meter for every track. `Enter` does
nothing there, `M` mutes the selected track. `SEND A` goes to Clouds and is the same knob as `FX SEND` in the
`SOUND` view, `SEND B` goes to a delay in time with the tempo. Up / Down changes the page of the right screen: two
for Clouds, one for the delay, one with the return levels, the output and the limiter, and one for the pump. There,
`PUMP` is how far the selected track goes down at every note of the `SOURCE` track.
A short press of `MUTE` or `SOLO` is about the selected track and takes effect when the button is let go. While one of
them is held, both screens show all eight tracks and pads 1 to 8 change any of them, at once (`NOW`) or all together at
the next bar (`NEXT BAR`). Changes that wait stay when the button is let go, and a second hit takes one back. `ALL ON`
ends every mute and solo.
While `DUPLICATE` is held, the screens show what is copied and what each target holds. Pads 1 to 4 copy the pattern to
another pattern of the track, as before. A group button copies to another track: the pattern to the pattern of the same
number (`PATTERN`), the sound (`SOUND`: engine, its knobs, filter, decay, trim, sample, SoundFont or DX7 voice) or
both (`BOTH`). Level, pan, sends and pump stay with each track. Replacing a sound that was changed wants a second press,
and `SHIFT` + pad 1 brings a replaced pattern back once it plays. While `ERASE` is held, the screens show which steps
of the page a pad would empty and which knobs have a recording to clear.
While `PERFORM` is held, the 16 pads are effects that last as long as the pad is down: beat repeats, filters,
octaves, a drum break and more. `<` and `>` (Left / Right) change to a second page: tape stop, reverse, gate, repeat, filters,
bitcrush and cut, on the lower two rows for the drum tracks and on the upper two for all others. The strip sets the amount. `SHIFT` + `PERFORM` keeps them on the pads until the next
tap. A short tap still selects the strip mode `PERFORM`.
With `REC` on while the sequencer plays, the pads of both pages are recorded step by step and play again by themselves. A
small square marks them. `ERASE` + the pad removes one.

With `BRAIN` on, on the page of the pad modes, the patterns of all tracks with `FOLLOW` are heard in the key of `ROOT` and
`SCALE`. The steps keep their own notes, and drums and sliced samples stay as they are. `LEAD` puts the chords of the
scale on the pads: a hit moves these tracks to that chord, at the bar or wherever `CHANGE AT` on the Song page says.

`NOTE REPEAT` (`F10`) plays the held pads again and again. With one pad that is a roll, with several each of them repeats.
`SHIFT` + `NOTE REPEAT` turns that into an arpeggio and opens its page: the notes come one after the other, in the order and
over the octaves that the page sets, at the same rate and note length. With `HOLD` it goes on after the pads are let go,
until the next pads or `STOP`. `STRUM` on the same page spreads the notes of a chord that is played by hand.

On the strip, `MOD` closes the filter of the track to the left of the middle. To the right it opens it and adds vibrato.

`LOCK` keeps all knobs of the sounds, the mixer, the effects and the macros as they are. Change what you like, and press
it again to see what has moved since: how many knobs on each track, and for the selected track their values then and
now, with the effects and macros at the end of the list. `RESTORE` goes back, `TRACK ONLY` does that for the selected
track, `NEW` keeps the knobs as they are now instead, and `KEEP` ends it and leaves them. `SHIFT` + `LOCK` goes back at
once. Steps, tempo and the choice of engine stay as they are now.

With `AUTO` on and the sequencer playing, a knob you turn is written into every step that passes until you let go of
it. That works for the 8 knobs of the `SOUND` page and for `LEVEL`, `PAN` and both sends. A step holds up to four
knobs, with or without a note. If there is no room for another one, the screen says `STEP FULL`. A white dot marks the
knobs that the pattern moves. `ERASE` + turning or touching a knob removes its recording from the pattern.
`SHIFT` + `AUTO` opens the Automation page: one recorded knob large over the 16 steps of the page, with where the knob
is as a dashed line, and all recorded knobs of the pattern small. The `KNOB` knob or Up / Down picks one, `<` and `>`
turn the pages, `STEP` picks a step and `VALUE` changes it. A step pad chooses its step without changing notes. Hold it
and slide on the strip to set the value there. `ERASE` + a pad removes the value of that step, and `ERASE` + touching
`KNOB` or `VALUE` removes the whole knob. The keys are `CLEAR KNOB`, `CLEAR ALL`, `UNDO` and `DONE`.
`MACRO` (`V`) opens four knobs that each move up to four others, on any tracks. To assign some, touch the macro, press
`SHIFT` + `MACRO` and turn a knob of the `SOUND`, `SAMPLER` or `MIX / FX` page. You can go on with other knobs and
tracks. `SHIFT` + `MACRO` again picks the next macro, and `MACRO` ends it and shows the result. There, knobs 5-8 set how
far each target moves, up or down, and `ERASE` + a knob removes a target, or all targets of a macro.
On the `PATTERN` screen, the key `MIX 1+2 TO 3` puts the rhythm of pattern 1 and the notes of pattern 2 into pattern 3.
The first is the current pattern, and `COPY TO` sets the last. If that one has steps already, the key wants a second press.

A scene is a pattern for each track, the muted tracks and a length in bars. `SCENE` opens the Song page with all 8 in the
order they play, and pads 1-8 play them. The page is about the scene with the white frame. Up / Down or the `SCENE` knob
picks another one without playing it, and `Enter` plays it. The other knobs change its bars, whether it is in the song,
the pattern and mute of each track, and with `MOVE TO` its place in the song. `STORE NOW` puts what plays now into the
scene, `COPY` adds a copy after it, with the same patterns, and `CLEAR` empties it. If something would be lost, the key wants a second press.
`DUPLICATE` + a pad stores in any scene at once, and `ERASE` + a pad empties one. `SONG` plays all scenes
that are in the song, one after another. The button `SELECT` opens and closes the page, like `SCENE`.
Projects (`P`, on the controller `FILE`) hold everything about the 8 tracks: engines, knobs, macros, patterns, scenes,
tempo, key and DX7 voices. Samples and SoundFonts are loaded again from the sample folder. One that was moved to
another subfolder is found by its name and checksum, and `NOT THE SAME FILE` marks one that was replaced. If a file is
not there or not the same, a page opens after loading, and the group buttons of these tracks blink. It offers files with
a similar name (`CHOICE`, or up and down) and plays them (`HEAR IT`). `USE THIS` loads one, `SKIP` and `SKIP ALL` leave
the project as it is: saving keeps the old names. The last entry leads to the browser. A tap on the second knob of the
project list opens the page again. In the project list, the keys `OPEN` and `SAVE` above the right screen do that, and with `SHIFT` `SAVE AS NEW`, which gets the
next free number. If something is not saved, `OPEN` wants a second press. Projects are text files in `--projects FOLDER` (default: `projects`, on the Luckfox
`/mnt/sd/PROJECTS`). `SHIFT` + `RENAME` and `SHIFT` + `DELETE` are about the chosen project or bundle. `DELETE` wants a second press and
takes the older saves with it, or all of a bundle with its samples. On the Name page, hit a pad again within a second
for its next letter. The knobs are `LETTER`, `PLACE` and `CASE`, and the keys `OK`, `SPACE`, `DELETE` (a letter) and
`CANCEL`.
The project that was last opened or saved opens by itself at the start, unless `--new` or `--wav` is given. `NEW` in the
project list starts an empty one.
The last 5 versions before the current one stay in `.history` in that folder. `VERSIONS` in the project list shows them
and what is different in each, track by track. `OPEN COPY` opens the chosen one as a new project, so no file is replaced.
If the open project was never saved, `VERSIONS` is about the one chosen in the list.
A bundle is a folder with a project and all of its samples, to hand on or to back up. `SHIFT` + `EXPORT`, then `BUNDLE`, in the
project list makes one from the saved project, in `--bundles FOLDER` (default: `bundles`, on the
Luckfox `/mnt/sd/BUNDLES`). Copy a bundle into that folder and it is in the project list. Its samples are played from
there, so keep it as long as a project saved from it needs them.
18 demo songs are in `demos` ([what each one shows](docs/DEMOS.md)). Start with `--bundles demos` from the main folder of the source, then `P` lists them.
Note 48, the C one octave below middle C, plays a WAV file at its original pitch: `K` at the Luckfox web page's
default octave, `A` in the simulator. `--wav FILE` loads a file at start-up, the first on track A, the next on
track B and so on.
`--help` lists the options. `--mk3-speed` slows the screens to the real controller's speed.

### MIDI keyboard on the web page

To use keys as the pads, press `KEYS AS PADS` and then the key that should be pad 1. That key and the next 15 then
do what the pads do, including `REC`, `NOTE REPEAT` and `ERASE`. The other keys still play notes.

Plug the keyboard into the computer that shows the web page, press `CONNECT MIDI` and allow it. Keys play the
selected track, the sustain pedal holds notes and the pitch wheel works the Smart Strip. To map a knob, slider,
button or pad: press `LEARN`, click the control on the page, then move the one on the keyboard. Knobs map to
the 8 encoders, the Smart Strip or the 4D turn. The map is saved in the browser; click an entry to remove it.

Browsers allow MIDI only on `localhost` and HTTPS pages. For a page served by the Luckfox, either forward the
port (`ssh -L 8080:localhost:8080 root@<board>`, then open `http://localhost:8080`), or add `http://<board>:8080`
in Chrome or Edge under `chrome://flags/#unsafely-treat-insecure-origin-as-secure`.

On the Luckfox there is a second way: a computer on the USB port also sees a MIDI port called `picosynth`. Each track has
its own channel there, from the `CHANNEL` in `SETTINGS` on. **Not yet tried on the board.**

`FILES` in the web page of the Luckfox shows the files on its card. Samples, SoundFonts, DX7 banks, projects and whole
bundles can be downloaded, and uploaded by dropping them there.

## How it works

This is the short version. `docs/ARCHITECTURE.md` has the whole one.

```
input thread --- AudioEvent queue ---> audio thread (48 kHz, 128 frames)
     |                                      |
     +--- Model (atomics) ---> UI thread <--+--- AudioSnapshot
                                  |
                                  +--- changed rectangles ---> Mk3Backend::Blit

input thread <--- requests, results, file list ---> sample loader thread
```

| Folder | Contents |
|---|---|
| `src/core` | Lock-free queue, snapshot, constants |
| `src/engine` | Sound engines behind the `VoiceEngine` interface, sequencer, filter and envelope, mixer, effects |
| `src/ui` | RGB565 renderer, dirty rects, the views |
| `src/hal` | `AudioBackend` and `Mk3Backend`, with the versions for the desktop and for Linux (ALSA, MK3, web page) |
| `src/app` | Connects the threads, loads samples in the background, reads and writes projects |
| `boardtest` | Program that measures the Luckfox (Milestone 2a), see its README |

Rules worth keeping:

- **Audio thread:** no memory allocation, locks, files or USB. `audio_test` fails if it allocates.
- **Parameters:** slots 0-3 belong to the engine. 4-7 are cutoff, resonance, decay and FX send on
  every track. FX send is `SEND A` of the mixer and goes to Clouds.
- **Screens:** a widget draws only inside its own area and lists everything it shows in its key.
  `ui_test` compares thousands of partial updates with full redraws.
- **MK3 transfers must never be cut short.** The controller's screens then stay locked until it is
  power-cycled.

## Tests

```
ctest --test-dir build -C Release --output-on-failure
```

For the Cortex-A7, with the test programs run in emulation:

```
cmake -S . -B build-arm -DMONAD_DESKTOP=OFF -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-a7.cmake
cmake --build build-arm
QEMU_CPU=cortex-a7 qemu-arm build-arm/audio_test
```

`cmake/deps.cmake` patches some of the libraries. For example, DaisySP uses ARMv8 instructions on every ARM CPU,
and the Cortex-A7 does not have them. `docs/BUILD_AND_TEST.md` lists the patches.

## Licences

The program as a whole is under the GNU General Public License, version 3 only (`LICENSE`), because the drums in
`src/engine/gpl` are derived from Melodee by Ellic Studio and from 9W9 by athousanddetails, which are. The header of
`src/engine/gpl/KitCircuits.h` says what comes from where. Every other file of this project is also available under the MIT
licence (`LICENSE-MIT`): without that folder and the `KIT` engine, the program could be MIT again.

The files in `presets/samples` are made from VSCO 2 Community Edition (CC0) and FluidR3 (MIT), as its `README.md` says.

DaisySP, Mutable Instruments' Plaits, Clouds and stmlib, TinySoundFont and PortAudio are MIT,
MSFA is Apache 2.0, TinyALSA is BSD and SDL2 is zlib. Barlow Semi Condensed (baked in as bitmaps) is under the SIL Open
Font License in `third_party/`. DaisySP's separate LGPL part is not
used. Encdr and maschine-fl, which document the MK3's USB protocol, are GPL-3: use them as
documentation, and do not copy their code into this project.
