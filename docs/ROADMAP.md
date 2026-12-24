# Roadmap

Status on 24 December 2026. Update this file in the same PR whenever a task is finished or the plan changes.
What is finished gets one line in the table at the end. Reasons go to `docs/DECISIONS.md`, board measurements to
`docs/measurements`.

## Next

| Task | Needs | Status |
|---|---|---|
| 8b. Samples and save history | Desktop. Luckfox to time the checksums | **Next** |
| 8c. Bundles | 8b | Not started |
| 8d. Demo songs | 8c, and the owner's ears | Not started |
| 9. Longer patterns and notes | A plan the owner approves | Not started |
| 2b. MK3 test | A Maschine MK3 | Waiting for hardware |
| 6b. Auto-boot image | 2b | Not started |

One PR per task. Milestone number 7 is left for the tracker synth engines. Mockups of the overlays are in
`docs/design/mk3_subscreens.html`.

### Milestone 8: Project format 2 and demo songs

Planned in `docs/PROJECT_FORMAT.md`, approved on 23 December 2026. 8a, the format itself, is done.

- **8b. Samples and history:** paths below `SAMPLES` with size and checksum, and the last 5 saves of each project.
- **8c. Bundles:** a project and its files in one folder, made from the `FILE` screen.
- **8d. Demo songs:** several bundles that together use every feature, and a test that loads and renders them.
- **8e. Later:** single sound and pattern files, MIDI and WAV stem export.

### Milestone 9: Longer patterns and notes

Patterns of more than 16 steps, and notes that last longer than one step. The file syntax leaves room for both.
Needs a plan for the sequencer, the `SEQ` view and the pads before any code.

### Milestone 2b: MK3 test

Real audio format, screen speed, pads, encoders, and all lights including button report `0x80`. The drivers
(`src/hal/linux`) are written and tested only against recorded bytes. What to check is in `docs/HARDWARE.md`.

### Milestone 6b: Auto-boot image

Boots straight into `monad-pico`, with the final flash layout and the demo songs. `SETTINGS`: audio card and buffer,
MIDI channel, backlight (`0xF8`/`0xF9`), `BGR565` and RLE options, clean shutdown.

## Still to check on the Luckfox

- `MACRO` (5e), and projects in format version 2 (8a).
- `AUTO` (5d) in the complete program. Only its CPU cost was measured.
- A sample or SoundFont near the 28 MB limit, and previews of large SoundFonts.
- Losing power, or the card, during a save.

## Planned earlier, not built

These were part of milestones that are otherwise done. The owner decides which are still wanted.

- **Storing and editing scenes.** Scenes come only from the defaults or a project file.
- **`SAMPLING`:** recording from an input. The button opens the `SAMPLER` view.
- **`FOLLOW`:** the button and light work, but nothing uses them yet. Meant for patterns longer than one page (9).
- **`Brain` follow per track:** can be set and is saved, but changes no notes.
- **Arpeggiator** for `KEYBOARD` and `CHORDS`.
- **`DUPLICATE` for sounds.** It copies patterns only.
- **Deleting and renaming files** on the device.

## Ideas

From the OP-XY and LOOM-8, to be looked at once everything runs on the MK3.

- **Step components:** random octave jump, random in-scale note, velocity humanize, and steps that skip, jump or
  reverse the playhead.
- **More `Weave` modes:** interleave by step or bar, merge, and XOR.
- **Live `Brain` progressions:** chord and key changes at the next bar, for all tracks that follow.
- **More pad effects:** tape stop, reverse gate, synth and drums split across the pad rows, and recording them.

## Done

| Milestone | Result |
|---|---|
| 1. Desktop scaffold | Playable test engine and `SOUND` view on Windows and Linux |
| 2a. Board test | CPU cost per engine, free RAM, audio timing, USB host mode |
| 6a. Minimal image | Buildroot on SPI NAND with `PREEMPT`, USB audio and `hidraw`, about 39 MB RAM available |
| 3. Engines and sequencer | Engine slots, Plaits, drums, DX7, `SEQ` view, Linux backends and web controller |
| 3b. MK3 ergonomics | Pad modes, `FIXED VEL`, `SOLO`, left-column buttons, 4D encoder, button lights |
| 3c. Live transport | Transport buttons, `NOTE REPEAT`, smart strip, step conditions and ratchets |
| 3d. Pattern workflow | 4 patterns per track, 8 scenes and their chain, `DUPLICATE`, `VARIATION`, `Weave`, `LOCK`, `EVENTS` |
| 4. Sampler | WAV slicing, SoundFonts, loader thread, `BROWSER` with preview, projects, DX7 banks |
| 5. Mix and FX | Mixer, limiter, Clouds, delay, `Pump`, pad effects (`PERFORM`), `AUTO`, `MACRO` |
| 8a. Project format 2 | Named fields, version 1 import, no silent loss of unknown fields |
