# Roadmap

Status on 25 December 2026. Update this file in the same PR whenever a task is finished or the
plan changes.

Milestones are listed by number. **Open** tasks inside a finished milestone are marked in its section.
Each task should keep all tests passing and add tests of its own.

| Milestone | Result | Needs | Status |
|---|---|---|---|
| 1. Desktop scaffold | Playable test engine and `SOUND` view on Windows and Linux | Nothing | **Done** |
| 2a. Board test | CPU cost per engine, free RAM, audio timing, USB host mode | Luckfox, UART, hub | **Done (verified on 6a image)** |
| 2b. MK3 test | Real audio format, screen speed, pads, encoders, LEDs | The owner's bench | **Passed** on 24 December 2026. Short USB drops unexplained |
| 3a. Engines and sequencer | Engine slots, Plaits, drums, DX7, `SEQ` view | 6a verified | **Done** |
| 3b. Core MK3 ergonomics & full Web UI | Pad modes (`PAD`/`KEY`/`CHORD`/`STEP`), `FIXED VEL`, `SOLO`, left-column shortcuts, 4D encoder, LED report `0x80`, offline full-MK3 `WebUiHtml.h` | 3a | **Done** |
| 3c. Live transport & Smart Strip | `RESTART`, `STOP`, `REC`, `ERASE`, `TAP`, `FOLLOW`, `TEMPO`/`SWING`/`VOLUME`, `NOTE REPEAT`, Smart Strip (`PITCH`/`MOD`/`PERFORM`/`NOTES`) | 3b | **Done** |
| 3d. Pattern management & edit workflow | 4 pattern slots/track, 8 scenes, `SCENE`, `PATTERN`, `DUPLICATE`, `VARIATION`, `LOCK`, `EVENTS` (p-locks) | 3c | **Done** |
| 4. Sampler | WAV slicing, 16-bit TinySoundFont, loader thread, `SAMPLER` view, `BROWSER`/`SAMPLING`/`FILE` | 3a | **Done**, tried by the owner |
| 5. Mix and FX | Clouds, delay, limiter, `MIX / FX` view, `AUTO`, `MACRO`, `PERFORM` FX strip | 6a verified | **Done**, tried by the owner |
| 6a. Minimal image (SPI NAND) | Stripped Buildroot + PREEMPT/UAC2/HIDRAW kernel, ~36-39 MB free RAM | Luckfox + RKDevTool | **Done** |
| 6b. Auto-boot groovebox image | Boots straight into `monad-pico`, `SETTINGS` (audio/MIDI/brightness/shutdown), final flash layout | 2b, 3a-3d, 4, 5 | **Written** and tried by the owner, state in `IMAGE_PLAN.md`. Results of "Before a release" (`image/README.md`) not recorded |
| 7. Tracker synth engines | Tables and new engines (`TRACKER_ENGINES_PLAN.md`) | The owner's answer | Not started, plan proposed |
| 8. Project format 2 and demo songs | Named-field project files, checksummed samples, save history, bundles, demo songs | Desktop; Luckfox for checksum time | **In progress.** 8a to 8c done, 8d waits for the owner to listen |
| 9. Longer patterns and notes | More than 16 steps per pattern, notes longer than one step | 8a | **In progress.** All parts written and tried by the owner. CPU use still to be measured |
| 10. Sound presets | Factory sounds for the four synth engines, chosen and auditioned in `BROWSER` | 8a; the owner's ears | Approved, tasks in `PRESETS.md`. 10a to 10g and 10i done |
| 12. Sound library | `KIT` and `POLY`, patches for all synths, 40 sounds and more for each engine, chosen by kind | The owner's ears; the load of a whole song on the board | **Built**, `SOUNDS_PLAN.md` |
| 11. Subscreens for the MK3 | Pages, buttons and lights for all common workflows | Redesign PR | **Done**, 11a to 11m of `UI_PLAN.md`, all merged and tried by the owner. Answers to section 5 there not recorded |

## What is next

The owner has tried all current features (25 December 2026). What is left are measurements and answers that nobody has
written down yet.

1. **8d.** The songs are written. The owner has to listen and say what to change. The checksums of 8b still have to be timed on the Luckfox.
2. **9**: measure the CPU use of 8 tracks of 64 steps on the Luckfox while turning knobs with `AUTO`.
3. **11**: write down the owner's answers to the questions in section 5 of `docs/UI_PLAN.md`.
4. **6b**: the owner reviews the decisions in section 9 of `docs/IMAGE_PLAN.md`. Record the results of "Before a release"
   in `image/README.md`.
5. `SAMPLING`: write down what the owner found with the line input. The questions are in `docs/HARDWARE.md`.

## Proposed next (25 December 2026, not yet approved)

| # | Item | What it gives | Needs |
|---|---|---|---|
| 1 | Hardware acceptance | Flash the 6b image, work through "Before a release" in `image/README.md`, the MK3 pages, and CPU figures for the new effects, `DAISY VA` knobs, stem export and 64-step patterns | The owner |
| 2 | Start and run reliability | Find the cause of the MK3 `-110` at power-up, a watchdog for a hanging program, measure and shorten the boot time | Board, MK3 |
| 3 | MIDI sync and DIN | Clock and start/stop from a computer, `REC` of incoming notes, the MK3's DIN MIDI input | Computer, a DIN MIDI source |
| 4 | Loudness matching | The same level across engines, Plaits models and factory sounds, checked by a test | The owner's ears |
| 5 | Recording workflow | Input monitoring, count-in and click, names for takes, resampling a track with its effects | 4 tried on the MK3 first |
| 6 | CPU meter and overload guard | Audio load on the screen, and a defined behaviour (voice or effect limit) before the output drops out | Board |
| 7 | Sound library | Rename and reorder saved sounds. The categories are Milestone 12 | Desktop |
| 8 | Chords and melody in the sequencer | More than one note per step, writing the arpeggio into steps, recording chord changes for `BRAIN` | Desktop, needs a plan (project format) |
| 9 | Computer round trip | MIDI import, whole bundles as one download, delete and rename in the files page | Desktop |
| 10 | Updates without a PC | Update the program from a file on the card, keeping the previous one to fall back to | Board |
| 11 | Fewer steps, no way to get lost | Engine popup, keys that fit the view, tap or hold, a start that sounds. L1 to L10 in `WORKFLOW_PLAN.md` | **Approved.** L1 to L4, L8 and L10 (`LEARN`) are done, L5 comes next. `LEARN` is to be tried by somebody who does not know the instrument |
| 12 | What the owner found on the MK3 | 4D encoder on `SOUND`, pages that close after a choice, a beat without changing modes, lessons. **Approved.** F1 to F4, G1 to G4 and H1 to H5 in `MK3_FEEDBACK_PLAN.md` | One PR per task |
| 13 | FEEL, recording as played | Four notes per step with their own timing, `TIGHT`, click and count-in, and the first pad after `REC` starts the recording. **Answered, comes before what is left of 12.** Tasks in `FEEL_PLAN.md` | Board, to measure task 2 |

## Milestone 1: Desktop scaffold (done)

- Three threads (input, UI, audio) joined by a lock-free queue, a triple buffer and atomics.
- `VoiceEngine` interface, and one engine: `DaisyVoice` (two detuned DaisySP oscillators, wavefolder,
  sub oscillator) with knobs `SHAPE`, `DETUNE`, `FOLD`, `SUB`.
- `TrackStrip` after every engine: SVF low-pass, decay envelope (`HOLD` when fully up), mute, FX send
  (stored only at first, feeds Clouds since 5b).
- `SOUND` view on both screens with per-widget dirty rectangles. The other three views were placeholders, and
  came with 3a, 4 and 5.
- Desktop simulator: knobs by mouse, notes from the keyboard, views and tracks by keys.
- Tests: queue and snapshot under ThreadSanitizer, no heap use on the audio thread, pitch, every knob,
  clipping, clicks, mute, partial screen updates against full redraws, and the whole app with
  a scripted controller.

## Milestone 2: Board and MK3 tests

### 2a. Results on the stock Luckfox Pico Mini B (done)

Measured on the owner's Luckfox Pico Mini B (`1104 MHz`, stock kernel `5.10.110`, `preempt no`).
The full list is in `docs/measurements/2026-12-20-boardtest-part1.md`.

- **CPU fits comfortably:**
  - `DAISY VA + FILTER`: `2.4 %` avg (`2.8 %` peak)
  - `DAISY 808 BASS DRUM`: `2.9 %` (`3.2 %`), `HI-HAT`: `4.4 %` (`4.6 %`), `808 SNARE`: `11.0 %` (`11.3 %`)
  - `MSFA DX7, 1 NOTE`: `0.6 %` (`0.8 %`), `TINYSOUNDFONT, 1 VOICE`: `0.4 %` (`0.9 %`)
  - `PLAITS` (all 24 models): `2.6 %` average; heaviest are `HARMONIC` and `PARTICLE` (`3.5 %` avg, `3.9 %` peak); `MODAL` is `3.2 %` (`3.6 %`)
  - `CLOUDS`: `GRANULAR` `6.2 %` (`8.8 %`), `LOOPING DELAY` `4.0 %` (`5.9 %`), `STRETCH` `21.2 %` (`29.5 %`), **`SPECTRAL` `12.2 %` avg / `119.9 %` peak**
  - `screens`: `4.9 ms`/frame (`15 %` CPU at 30 fps, `106 KB` each)
  - Worst-case 8 heaviest Plaits + Clouds Granular + 30 fps screens is ~`34 %` audio + `15 %` UI ≈ `49 %` CPU. Clouds `SPECTRAL` misses the 2.67 ms deadline on its FFT bursts and will be omitted or offloaded to a buffered thread.

### 2b. MK3 test (passed on 24 December 2026)

The owner ran the guided test, `boardtest mk3` (PR #52), on his MK3. Its report is on the board's card as
`boardtest-mk3.txt`, not in this repository. The figures here were taken from it when it ran:

- 71 of 72 buttons and touches were as in `docs/HARDWARE.md`. `CHANNEL`, the first one asked, registered nothing, and
  no later check of it is recorded.
- All knobs, the 4D encoder and the touch strip worked. 16 of 16 pads were in place.
- 0 of 592 screen transfers failed. Colours matched their names, so RGB565 is right.
- 0 dropouts in 10 s each with 2, 3 and 4 periods of 128 frames (48 kHz, 4 channels, `S32_LE`), screens at 30 fps.
- The pad strength part was not done as asked. The figures in `docs/HARDWARE.md` are from playing afterwards, and PR #55
  made the sensitivity adjustable.

**Open:** short USB drops when the MK3 is moved, cause unknown (`docs/HARDWARE.md`; PR #62 takes it back by itself).
Two pops were heard while playing, with no dropout counted. The questions in section 5 of `docs/UI_PLAN.md` that need
the groovebox itself have no recorded answers yet.

## Milestone 3: Engines, sequencer and controls

### 3a. Engines and sequencer (done)

None of these needed hardware.

1. **Align dirty rectangles to 4 x 2 pixels.** **Done.** `ChangedArea` in `src/ui/DirtyRects.cpp`
   aligns x and width to multiples of 4 and y and height to multiples of 2, clipped to 480x272,
   and `ui_test` enforces it.
2. **Engine slots.** **Done.** Fixed, aligned double-buffered `EngineStorage` with lock-free
   fade-out swap and `RetireEvent` confirmation ring, plus live engine switcher (`N` / `ENGINE`).
3. **Plaits engine.** **Done.** All 24 models on `MODEL`, `kBlockSize = 16` and
   `kCorrectedSampleRate = 48000` patches, `TrackStrip` amp envelope bypassed.
4. **Daisy drum engine.** **Done.** MIDI pitch-class 808 kit (`C/C#` kick, `D/D#/E` snare, `F..G#`
   closed hat choking open hat, `A..B` open hat), knobs `TUNE`, `DECAY`, `PUNCH`, `NOISE`, idle
   sub-voice gating, `DcBlock` + decay envelope workaround for upstream DaisySP snare quirks.
5. **Sequencer and `SEQ` view.** **Done.** Sample-accurate 16-frame control-block clock fed via
   triple-buffered `Snapshot<PatternState>`, swing, polymetric track lengths, Euclidean rhythms,
   dual-screen `SEQ` view, and interactive step grid / pads on `SdlMk3` and `WebMk3`.
6. **DX7 engine (MSFA).** **Done.** 4-voice polyphonic MSFA wrapper using the built-in `epiano`
   bank, knobs `ALGO`, `RATIO`, `INDEX`, `FEEDBACK`, isolated inline storage (no MSFA macro leakage
   or heap allocations), and configure-time patches for modern GCC/Clang/MSVC.
7. **Linux backends** (**Done**, checked on the MK3 in 2b), under `src/hal/linux/`:
   - `AlsaBackend` with TinyALSA: fixed commit `0310596`, MK3/USB/`UAC2Gadget` discovery.
   - `WebMk3`: pure-POSIX RFC 6455 HTTP/WebSocket bridge streaming live RGB565 screens and
     interactive mockup UI, for use without an MK3.
   - `Mk3Usb`: direct Linux kernel `hidraw` (controls + pad LEDs, interface 4) and `usbdevfs`
     bulk transfers (screens, interface 5, RLE + BGR565 switch, never touches DFU interface 6),
     no `libusb`, with byte-fixture tests in `tests/mk3_test.cpp`.
   - `main.cpp` auto-selects `Mk3Usb` when `17cc:1600` is connected, else `WebMk3` (`--auto`,
     `--mk3`, `--web`, `--bgr565`, `--no-rle`, `--dump-hid`).

Later milestones (3b to 3d, 4 to 6b) build on the shared `Button` / `InputEvent` contract in
`src/core/Events.h` so every wired control works identically across `Mk3Usb`, `WebMk3`, and `SdlMk3`.
Subscreen mockups live in `docs/design/mk3_subscreens.html`.

### 3b. Core MK3 ergonomics & full Web UI (done)

- **Pad Mode row (`PAD MODE`, `KEYBOARD`, `CHORDS`, `STEP`):**
  - `PAD MODE`: chromatic / drum hits.
  - `KEYBOARD`: scale-quantized pads (root + scale).
  - `CHORDS`: one-pad triads / 7ths (pairs with 4-voice DX7 and SoundFont).
  - `STEP`: 16-step toggle mode in `SEQ` view.
- **`FIXED VEL`:** toggle fixed velocity (`110/127`, adjustable with knob 4 on the pad mode page). While it is off,
  knob 4 is the sensitivity of the pads. Both are kept over a restart since 6b-3.
- **`SOLO`:** per-track solo bitmask alongside `MUTE` in `App` / `AudioCore`.
- **Left mode column shortcuts:** `CHANNEL`/`PLUGIN` -> `SOUND`, `MIXER` -> `MIX / FX`,
  `ARRANGER`/`PATTERN` -> `SEQ`, `<`/`>` -> prev/next track
  (`SHIFT + </>` -> octave).
- **4D Push Encoder:** turn = `MODEL` / `ALGO` / selected step / file; tilt L/R = track;
  tilt U/D = octave; push = cycle engine or toggle selected step.
- **Button LED report `0x80`:** safe encoder alongside `0x81` pad LEDs in `Mk3Protocol`
  (verified on hardware in Milestone 2b).
- **Full offline Web UI:** mirror the updated `docs/design/mk3_pico_groovebox.html` hardware layout
  into `src/hal/linux/WebUiHtml.h` (zero CDN dependencies).
- **`Brain` / Conductor base state (OP-XY / LOOM-8):** global `root`, `scale`, and opt-in
  `followBrain` flag per track (drums opt out) plus chord strum / basic arpeggiator pairing with
  `KEYBOARD` and `CHORDS` modes. With `BRAIN` on, tracks that follow play their
  patterns in the key, and `LEAD` moves them through its chords from the pads (`DECISIONS.md`). Tried by the
  owner. The arpeggiator belongs to `NOTE REPEAT` and the strum to `CHORDS`, on the page of `SHIFT` + `NOTE REPEAT`.

### 3c. Live transport & Smart Strip (done)

- **`RESTART`:** reset `globalStep_` to `0` on next block.
- **`STOP`:** dedicated stop; double-tap = panic all notes off.
- **`REC`:** live step recording quantized to current playhead.
- **`ERASE`:** hold `ERASE` + tap pad to clear step; `SHIFT + ERASE` clears track pattern.
- **`TAP`:** 4-press average tap tempo updating `pattern_.bpm`.
- **`FOLLOW`:** auto-follow playhead (longer patterns). **Done** in 9b, for patterns of more than one
  page.
- **`TEMPO` / `SWING` / `VOLUME`:** temporary overlay remapping 4D encoder (or knob 8) to global
  BPM, swing, or master volume without leaving the current view.
- **`NOTE REPEAT`:** clock-synced ratchet (`1/4`..`1/32`, with `1/8T` and `1/16T`) while holding a pad.
- **Smart Strip (`PITCH`, `MOD`, `PERFORM`, `NOTES`):** pitch bend, filter/mod macro, chord strum,
  and master FX macro (completed in 5c).
- **Step conditions & ratchets (OP-XY / LOOM-8):** compact per-step modifier (`A:B` cycle
  conditions like `1:2` / `2:4` / `4:4`, and `×2`/`×3`/`×4` sub-step ratchets sharing the
  `NOTE REPEAT` clock math).

### 3d. Pattern management & edit workflow (done)

- **Multi-pattern storage:** 4 pattern slots per track plus 8 full-kit `SCENE` snapshots. On the `SCENE`
  screen, `DUPLICATE` + pad stores what plays, `ERASE` + pad empties a scene, and the knobs change it.
- **`PATTERN` / `SCENE`:** subscreen grid to switch/queue slots per track or globally. Queued switches and song chains
  start exactly on their step (fixed before Milestone 9).
- **`DUPLICATE`:** copy active pattern or sound params to another slot (`DUPLICATE` + pad/track). Sounds
  since 11j.
- **`VARIATION`:** mutate active pattern (velocity, probability and ratchets, and it switches a few steps); `SHIFT` + pad 1
  undoes it, like every change to a pattern.
- **`LOCK`:** snapshot every knob. Pressed again it shows what has moved, `SHIFT` + `LOCK` snaps back (11l).
- **`EVENTS`:** step parameter-lock mode (select a step + turn knob to lock param for that step).
- **`Weave` (LOOM-8):** cross-pollinate two patterns into a third (rhythm-swap: pattern A's
  triggers/velocities with pattern B's notes, triggered via `DUPLICATE` + `VARIATION` or `PATTERN`
  subscreen).
- **Song chain of mute scenes (LOOM-8):** 8 lightweight scenes (`uint8_t mutedMask +
  uint8_t patternIdx[8]` and a length in bars) chainable into full song structures.

## Milestone 4: Sampler (done)

1. **4a. WAV sampler engine:** **Done.** `SampleVoice` (4 voices, 1-16 slices), stereo track path,
   WAV reader (16-bit, stereo or mixed down to mono), and the 28 MB sample pool. `--wav FILE`
   (and `--downmix`) loads files on tracks 1-8 at start-up. Measured on the board:
   4 stereo voices with their filter take 4.6 % CPU (6.6 % peak). With 26 MB of samples loaded,
   10 MB of RAM stays available.
2. **4b. Loader thread and `SAMPLER` view:** **Done.** Left screen: waveform with start, end and slice
   markers. Right screen: file list, pool meter and progress. The 4D encoder picks a file from
   `--samples FOLDER` and a push loads it on the current track (`SHIFT` + push: as mono).
3. **4c. SoundFont engine:** **Done.** TinySoundFont patched to keep 16-bit samples, 4 notes per track,
   `BANK` / `PRESET` / `DETUNE` / `STEREO`. `.sf2` files load like WAV files, and the left screen lists
   their presets. Measured on the board in 16-frame blocks: 4 notes with two filtered layers each take
   4.8 % CPU (8.7 % peak), 1 note 2.1 % (3.1 % peak).
4. **4d. `BROWSER` overlay:** **Done.** Since Milestone 10 it is the sound page (`docs/PRESETS.md`): WAV and SF2 files are
   its `SAMPLER` tab, with a preview while scrolling, and `.syx` voices are on the `DX7` tab.
   Pushing the 4D encoder loads the file on the current track and leaves the browser open.
   `SHIFT` + `BROWSER` plays the preview again. Works on the MK3, the web page and the simulator (`B`).
   This task also corrected the button LED table, whose byte numbers from 3b were wrong
   (`docs/HARDWARE.md`). The lights were checked on the real MK3 in Milestone 2b.
5. **4e. `FILE`:** **Done.** `FILE` lists the projects, `SHIFT` + `FILE` saves the current one, and in the list
   `SHIFT` + push saves a new one. Loading over unsaved changes asks for a second push. DX7 `.syx` banks
   are the browser's third list. Files cannot be deleted or renamed on the device for now.

- **MK3 buttons (Sampler):** `BROWSER`, `SAMPLING`, `FILE` (load/save `.wav`, `.sf2`, `.syx`, projects).
  `SAMPLING` records from the line input, the output or one track, and puts the take on a track (`DECISIONS.md`).

## Milestone 5: Mix and FX (done, plan and details in PR #22)

1. **5a. Mixer:** **Done.** Level (up to +6 dB), pan and meter per track, look-ahead limiter at -0.3 dBFS.
   Projects store level and pan. Measured on the board
   with 8 Plaits tracks: 1.4 to 3.5 points more audio CPU than before (about 36 % in total).
2. **5b. FX buses:** **Done.** `SEND A` to Clouds (`GRANULAR`, `STRETCH`, `LOOP DLY`), `SEND B` to a tempo-synced
   ping-pong delay, and four pages on the right screen of `MIX / FX`. Projects store all of it. Measured on
   the board, audio thread: 8 Plaits tracks alone 36 %, with the delay and Clouds 54 % to 58 % depending on
   the mode, without a dropout. With all sends closed the effects rest and cost nothing noticeable.
3. **5c. `Pump` and throws:** **Done.** A fifth page in `MIX / FX` sets how far each track ducks, the source track
   and the release time. Hold `PERFORM` and the 16 pads are momentary effects: beat repeat (1/4 to 1/32, 1/8T,
   1/16T), low-pass, high-pass, octave down and up, drum break, solo, bitcrush, Clouds freeze, delay and Clouds
   throws. The strip sets the amount. `SHIFT` + `PERFORM` keeps them on the pads. Measured on the
   board, audio thread: 8 Plaits tracks with delay, `STRETCH`, pump and seven pads held 69 %, without a dropout.
4. **5d. `AUTO`:** **Done.** With `AUTO` on and the sequencer playing, a turned knob is written into every step that
   passes until it is let go. A step holds up to 4 locks and needs no note. `LEVEL`, `PAN` and `SEND B` can be
   locked too, also in `EVENTS`. `ERASE` + a knob clears it from the pattern. Projects store all of it.
5. **5e. `MACRO`:** **Done.** An overlay with 4 macro knobs. Each moves up to 4 knobs on any tracks, by a depth of
   -100 % to +100 %: the 8 knobs of the `SOUND` page, `LEVEL`, `PAN` and `SEND B`. `SHIFT` + `MACRO`, then turning
   knobs, adds them to the selected macro. `ERASE` + a knob in the overlay removes them. Projects store all of it.
   Tried by the owner.

- **MK3 buttons (Mix & FX):** `MIXER`, `PERFORM` smart strip FX, `AUTO` (per-step automation), `MACRO`,
  Punch-in `Throws` (OP-XY / LOOM-8 momentary FX on pads/strip: beat stutter, filter sweep, octave
  drop/lift, mute/solo break, delay throw, bitcrush), and zero-latency per-track `Pump` sidechain
  ducker in `TrackStrip` triggered by the drum track. **Done.**

## Milestone 6: Device image

### 6a. Minimal image (done)

It was built before Milestone 3:

- **Why Milestone 6a was brought forward:**
  - Stock memory is `32.8 MB` total / `14.2 MB` available (`24.0 MB` pinned to camera CMA, `0.0 MB` free, plus `12 MB` used by Samba `smbd`/`nmbd`). The real-time test was OOM-killed at `mlockall` (`anon-rss: 12992 kB`).
  - Stock kernel has `preempt no` and `usb sound NO` (`snd-usb-audio` missing), so neither the real-time check nor Part 2 (`boardtest sound`) can run on stock.
  - Building the minimal SPI NAND image (Milestone 6a) now frees ~35+ MB RAM, enables `PREEMPT` / `snd-usb-audio` / `hidraw` / `performance` governor, and lets us finish full `boardtest` Part 1 + Part 2 before writing Milestones 3–5.

### 6b. Auto-boot groovebox image (in progress)

Boots straight into `monad-pico`, with the final flash layout. What is on the USB-C port decides the mode: an MK3, or a
computer that sees a network device and a sound card. See "What is on the USB-C port decides the mode" in `DECISIONS.md`.
The tasks 6b-1 to 6b-11, their order and the open decisions are in `docs/IMAGE_PLAN.md`. **All of it is
written, and the owner has tried it.** Results of the single checks are not recorded yet: they are in "What is written"
there, and the whole list is "Before a release" in `image/README.md`.

1. Try on the board whether the USB port changes its role while running. Done, it works with the MK3 and with a computer.
2. Network (NCM), stereo sound and ADB on Windows 11, macOS and Linux, at `http://picosynth.local` without set-up.
3. Start at power-on, find the MK3 or the computer, and take the MK3 back after a loose cable.
4. A recovery copy of unsaved work, opened at the next start. After 11f.
5. USB MIDI.
6. Upload and download of the card's files in the web page. The check of `Origin` comes first.

- **MK3 buttons (Device image):** `SETTINGS` (audio card/buffer, MIDI channel, backlight `0xF8`/`0xF9`,
  `BGR565`/RLE options, clean shutdown). Saved for the device, not per project, together with the pad sensitivity.

## Milestone 7: Tracker synth engines (plan waits for the owner)

Proposed in `docs/TRACKER_ENGINES_PLAN.md` on 25 December 2026, waiting for the owner: tables for every engine first,
then the engines `WAVE` and `HYPER`, and perhaps `BRAIDS`.

## Milestone 8: Project format 2 and demo songs (in progress, one PR per task)

Planned in `docs/PROJECT_FORMAT.md`, approved on 23 December 2026.

1. **8a. Format version 2:** **Done.** Named fields, version 1 import, no silent loss of unknown fields, and saved
   test projects that catch changed ranges.
2. **8b. Samples and history:** **Done.** Paths below `SAMPLES` with size and checksum, and the last 5 saves of each
   project. Moved samples are found again, and replaced ones are reported. The lists include subfolders.
   Not yet timed on the board: `boardtest files`.
3. **8c. Bundles:** **Done.** A project and its files in one folder, made with `BUNDLE` in the `FILE` screen and
   opened from the project list. Tried by the owner.
4. **8d. Demo songs:** **To be heard by the owner.** 20 bundles in `demos/` that together use every engine, Plaits model
   and most of what a project holds (`DEMOS.md`), and `demo_test`, which checks all of them and renders three in CI.
   The first ones showed that a song chain skipped scenes 5 to 8, which is fixed. `DEMOS.md` lists what the later ones
   found and is not fixed yet. 6b-5 copies them to the card.
5. **8e. Done** (25 December 2026): saved sounds (10i), pattern files with `SAVE FILE` and `LOAD FILE` on the
   `PATTERN` page, and `EXPORT` on the `FILE` page: `BUNDLE`, `MIDI` and `STEMS` (`PROJECT_FORMAT.md`, "Export").
   Tried by the owner. **To be recorded:** how long stems take, and whether the sound drops out meanwhile.

## Milestone 9: Longer patterns and notes (in progress, one PR per task)

Planned in `docs/LONG_PATTERNS_PLAN.md`, approved on 24 December 2026.

1. **9a. Long notes:** **Done.** `NOTE`, knob 5 of the `SEQ` view, sets the length of the selected step's note from a
   sixteenth of a step to 64 steps. It took the place of `BPM`, which is on `TEMPO`. A line under the steps shows how
   long each note sounds. A note ends early when the track plays its next one, when its step is cleared or cut off,
   and with a change of pattern. Tried by the owner.
2. **9b. Pages:** **Done.** The screen and the pads show 16 steps at a time. The arrow buttons choose them, and so
   does selecting a step on another page. `FOLLOW` turns the page with the playhead until a page is chosen by hand.
   Tracks stay on the 4D encoder and the group buttons.
3. **9c. 64 steps:** **Done.** `LENGTH` goes from 1 to 64 steps for each track, in the sequencer, the views and the
   project file. New steps are empty. Scenes and `BAR` still count 16 steps. To be measured on the board: 8 tracks of
   64 steps while turning knobs with `AUTO`.
4. **9d. Comfort:** **Done.** `REC` stores how long a pad was held as the length of the note. `SHIFT` + `DUPLICATE` makes
   the pattern twice as long, with its steps repeated.

## Milestone 10: Sound presets (approved, one PR per task)

Plan, decisions, tasks 10a to 10i and mockups are in `docs/PRESETS.md`.

## Milestone 11: Subscreens for the MK3 (done)

Rules, decisions, tasks 11a to 11m and drawings are in `docs/UI_PLAN.md`.

## Backlog: saved OP-XY & LOOM-8 workflow ideas

Saved here for later evaluation once Milestones 3b to 5 are running on the MK3:

- **Extra step components / Tricks:** **Done.** Random octave, random note of the scale, loudness, and skip, jump and turn of
  the playhead, on the Step page.
- **Additional `Weave` modes:** **Done.** Step by step, bar by bar, merge and either, with `MIX BY` on the Pattern page.
- **Live `Brain` progression cues:** **Done**, as `LEAD` on the pad mode page (3b).
- **Advanced Punch-in `Throws` & FX lane:** Clouds grain freeze (**done** in 5c). Tape stop, reverse and gate, separate for
  drums and the rest on the lower and upper pad rows (**done**, second page of `PERFORM`, CPU cost to be measured on the
  board). The recordable FX lane (**done**, `REC` with `PERFORM`).

## Open questions (resolved)

1. **Plaits models:** All 24 models (`0..23`).
2. **Polyphony:** 4 voices per polyphonic track (DX7 and SoundFont).
3. **USB library:** Direct kernel `hidraw` + `usbdevfs` ioctls (no `libusb`).
4. **The test engine:** Keep `DAISY VA` alongside `PLAITS` and `DAISY DRUM`.
