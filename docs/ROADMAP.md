# Roadmap

Status on 20 December 2026, after the first board test. Update this file in the same PR whenever a task is finished or the
plan changes.

| Milestone | Result | Needs | Status |
|---|---|---|---|
| 1. Desktop scaffold | Playable test engine and `SOUND` view on Windows and Linux | Nothing | **Done** |
| 2a. Board test | CPU cost per engine, free RAM, audio timing, USB host mode | Luckfox, UART, hub | **Part 1 done except real-time; part 2 needs a custom image** |
| 2b. MK3 test | Real audio format, screen speed, pads, encoders, LEDs | A Maschine MK3 | Waiting for hardware |
| 3. Engines and sequencer | Engine slots, Plaits, drums, DX7, `SEQ` view | 2a results | Not started |
| 4. Sampler | WAV slicing, SoundFonts, loader thread, `SAMPLER` view | Milestone 3 | Not started |
| 5. Mix and FX | Clouds, delay, limiter, `MIX / FX` view | 2a results | Not started |
| 6. Device image | Minimal Buildroot image that boots straight into the groovebox, without camera support | 2a memory results | **Brought forward**: the camera memory must go |

## Milestone 1: what exists

- Three threads (input, UI, audio) joined by a lock-free queue, a triple buffer and atomics.
- `VoiceEngine` interface, and one engine: `DaisyVoice` (two detuned DaisySP oscillators, wavefolder,
  sub oscillator) with knobs `SHAPE`, `DETUNE`, `FOLD`, `SUB`.
- `TrackStrip` after every engine: SVF low-pass, decay envelope (`HOLD` when fully up), mute, FX send
  (stored only, silent until Milestone 5).
- `SOUND` view on both screens with per-widget dirty rectangles. The other three views are placeholders.
- Desktop simulator: knobs by mouse, notes from the keyboard, views and tracks by keys.
- Tests: queue and snapshot under ThreadSanitizer, no heap use on the audio thread, pitch, every knob,
  clipping, clicks, mute, partial screen updates against full redraws, and the whole app with
  a scripted controller.

## Milestone 2a: results so far

Part 1 ran on 20 December 2026 on the stock image. Full numbers in
`docs/measurements/2026-12-20-boardtest-part1.md`. The real-time part still has to be run again.

**CPU is not the problem.** The CPU runs at 1104 MHz. As a share of one 2.67 ms period:

- Plaits: 2.6 % per voice on average, at most 3.5 % (HARMONIC, PARTICLE). Eight tracks: about 28 %.
- DX7: 0.6 % per note. TinySoundFont: 0.4 % per voice. Polyphony is affordable for both.
- Daisy drums: bass drum 2.9 %, hi-hat 4.4 %, **808 snare 11 %**. Plaits' own drum models cost about
  2.2 %, so the drum engine should prefer them, or use the 808 snare sparingly.
- Clouds: granular 6.2 % (peak 8.8), looping delay 4.0 %, stretch 21 % (peak 30),
  **spectral 12 % on average but 120 % at its peak**. Spectral mode cannot run inside the audio
  callback. Run it in its own lower-priority thread with a buffer, or leave it out.
- Drawing the screens: 4.9 ms per frame, 15 % of the CPU at 30 fps, in a deliberately busy test.

Rough peak budget for 8 Plaits + Clouds granular + screens: 28 + 9 + 15 = 52 %, before the 32/48 kHz
conversion for Clouds and USB overhead. To be confirmed by the real-time run.

**Memory is the problem.** Linux sees 32.8 MB, 14.2 MB is available, and 24 MB is reserved for the
camera (CMA) with none of it free. The groovebox needs about 34 MB. The camera memory has to go
(see "Removing the camera memory" below).

**The stock image has no USB audio driver** (`usb sound NO`). Part 2's sound test cannot work on it.
HID is present.

## Removing the camera memory

The owner decided on 20 December 2026 to remove the camera support. Facts so far:

- The 24 MB comes from the boot option `rk_dma_heap_cma=24M`. The SDK writes it into
  `sys_bootargs` in the U-Boot environment partition (`project/build.sh`, from
  `RK_BOOTARGS_CMA_SIZE` in the board config).
- `luckfox-config`'s CSI switch does not free it. It only disables the camera's I2C bus. Its RGB
  switch toggles a different reserved region (`/reserved-memory/linux,cma`).
- The stock image has no `fw_printenv` or `fw_setenv`.
- 64 MB minus 32.8 MB leaves about 31 MB that Linux does not see at all. Where it goes is not yet
  known. Read-only diagnostics were requested from the owner (`/proc/cmdline`, `/proc/iomem`,
  `/proc/mtd`, boot messages).

The likely route is our own image (Milestone 6, brought forward): `RK_BOOTARGS_CMA_SIZE` set to a
minimum, camera drivers and the camera app left out, plus the kernel changes listed in
`docs/HARDWARE.md` (USB audio, HIDRAW, PREEMPT, USB host mode).

## Tasks that need no hardware

In recommended order. Each one should keep all tests passing and add tests of its own.

1. **Align dirty rectangles to 4 x 2 pixels.** One MK3 reference requires x and width in multiples
   of 4, and y and height in multiples of 2. The other was verified with any even pixel count. 4 x 2
   satisfies both. Change `ChangedArea` in `src/ui/DirtyRects.cpp` and the check in `ui_test`.
2. **Engine slots.** `AudioCore::Track` holds a fixed `DaisyVoice`. Replace it with storage that can
   hold any `VoiceEngine`, with no allocation on the audio thread. Suggested design: each track owns
   a fixed, aligned buffer large enough for the biggest engine, plus a spare. The input thread
   builds the new engine in the spare buffer and sends a swap event. The audio thread fades the old
   engine out over one control block and switches pointers. The input thread destroys the old one
   once the audio thread confirms (a second `SpscRing` going back). Add an engine-select control and
   make the engine strip in `SoundView` live.
3. **Plaits engine.** Move the eurorack dependency from `boardtest/CMakeLists.txt` into
   `cmake/deps.cmake`. Keep the `kBlockSize = 16` patch, and also patch `kCorrectedSampleRate`
   (47872.34) to 48000, or Plaits plays about 4.6 cents flat. Knobs per the mockup: `MODEL`,
   `HARMONICS`, `TIMBRE`, `MORPH`. `boardtest/LoadPlaits.cpp` shows how to drive `plaits::Voice`.
   Plaits has its own decay and low-pass gate. Decide with the owner whether `TrackStrip`'s envelope
   is bypassed for it.
4. **Daisy drum engine.** Knobs per the mockup: `TUNE`, `DECAY`, `PUNCH`, `NOISE`. Analog bass drum,
   analog snare and hi-hat from DaisySP (all MIT), selected by note or by a knob.
5. **Sequencer and `SEQ` view.** The clock runs on the audio thread and triggers notes on exact
   sample positions inside a period, not at period boundaries. Patterns live in memory owned by the
   input thread and reach the audio thread through events or a double-buffered pattern. Follow the
   mockup's `SEQ` screens.
6. **DX7 engine (MSFA).** Knobs per the mockup: `ALGO`, `RATIO`, `INDEX`, `FEEDBACK`. Loading `.syx`
   banks belongs to the loader thread (Milestone 4). Until then use MSFA's built-in bank.
   `boardtest/LoadMsfa.cpp` shows the set-up and the two patches MSFA needs on new compilers.
7. **Linux backends**, built only on Linux, under `src/hal/linux/`:
   - `AlsaBackend` with TinyALSA, already used by `boardtest/AudioOut.cpp`. Find the card by USB ID
     `17cc:1600`, not `hw:0`. Negotiate rate, channels and sample format as `AudioOut.cpp` does. Run
     the audio thread at `SCHED_FIFO` 85 with `mlockall`.
   - `Mk3Usb` from `docs/HARDWARE.md`: HID input and LEDs on interface 4, screens on interface 5.
     Unit-test the report decoding and the screen packet encoding with byte fixtures. Real hardware
     is needed only for the final check (Milestone 2b).
   - A `main` for the device that wires these into `App`.

Later milestones (4 to 6) are described in `docs/DECISIONS.md` and need the 2a results first.

## Open questions for the owner

Ask before building the parts these affect:

1. **Plaits models.** The mockup lists the 16 original Plaits models. The current code has 24. Which
   should the `MODEL` knob offer?
2. **Polyphony.** Tracks are monophonic now. DX7 and SoundFont tracks usually want chords. How many
   voices per track, and in total?
3. **USB library.** The plan says libusb, which is LGPL-2.1. Linking it statically into an MIT binary
   brings relinking obligations. Talking to the kernel directly (`usbdevfs` ioctls for the screens,
   `hidraw` for controls and LEDs) needs no library. Recommended, pending the owner's choice.
4. **The test engine.** The mockup's engine list has no `DAISY VA`. Keep it as a fifth engine, or
   remove it once Plaits works?
