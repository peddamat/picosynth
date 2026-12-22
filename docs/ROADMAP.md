# Roadmap

Status on 20 December 2026. Update this file in the same PR whenever a task is finished or the
plan changes.

| Milestone | Result | Needs | Status |
|---|---|---|---|
| 1. Desktop scaffold | Playable test engine and `SOUND` view on Windows and Linux | Nothing | **Done** |
| 2a. Board test | CPU cost per engine, free RAM, audio timing, USB host mode | Luckfox, UART, hub | **Part 1 CPU done; real-time & Part 2 need 6a** |
| 6a. Minimal image (SPI NAND) | Stripped Buildroot + PREEMPT/UAC2/HIDRAW kernel, ~50 MB free RAM | Luckfox + RKDevTool | **Next (brought forward)** |
| 2b. MK3 test | Real audio format, screen speed, pads, encoders, LEDs | A Maschine MK3 | Waiting for hardware |
| 3. Engines and sequencer | Engine slots, Plaits, drums, DX7, `SEQ` view | 6a verified | Not started |
| 4. Sampler | WAV slicing, SoundFonts, loader thread, `SAMPLER` view | Milestone 3 | Not started |
| 5. Mix and FX | Clouds, delay, limiter, `MIX / FX` view | 6a verified | Not started |
| 6b. Auto-boot groovebox image | Boots straight into `monad-pico`, final flash layout | 2b + Milestones 3-5 | Not started |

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

## Milestone 2a: results on the stock Luckfox Pico Mini B

Measured on the owner's Luckfox Pico Mini B (`1104 MHz`, stock kernel `5.10.110`, `preempt no`):

- **CPU fits comfortably:**
  - `DAISY VA + FILTER`: `2.4 %` avg (`2.8 %` peak)
  - `DAISY 808 BASS DRUM`: `2.9 %` (`3.2 %`), `HI-HAT`: `4.4 %` (`4.6 %`), `808 SNARE`: `11.0 %` (`11.3 %`)
  - `MSFA DX7, 1 NOTE`: `0.6 %` (`0.8 %`), `TINYSOUNDFONT, 1 VOICE`: `0.4 %` (`0.9 %`)
  - `PLAITS` (all 24 models): `2.6 %` average; heaviest are `HARMONIC` and `PARTICLE` (`3.5 %` avg, `3.9 %` peak); `MODAL` is `3.2 %` (`3.6 %`)
  - `CLOUDS`: `GRANULAR` `6.2 %` (`8.8 %`), `LOOPING DELAY` `4.0 %` (`5.9 %`), `STRETCH` `21.2 %` (`29.5 %`), **`SPECTRAL` `12.2 %` avg / `119.9 %` peak**
  - `screens`: `4.9 ms`/frame (`15 %` CPU at 30 fps, `106 KB` each)
  - Worst-case 8 heaviest Plaits + Clouds Granular + 30 fps screens is ~`34 %` audio + `15 %` UI ≈ `49 %` CPU. Clouds `SPECTRAL` misses the 2.67 ms deadline on its FFT bursts and will be omitted or offloaded to a buffered thread.
- **Why Milestone 6a is brought forward now:**
  - Stock memory is `32.8 MB` total / `14.2 MB` available (`24.0 MB` pinned to camera CMA, `0.0 MB` free, plus `12 MB` used by Samba `smbd`/`nmbd`). The real-time test was OOM-killed at `mlockall` (`anon-rss: 12992 kB`).
  - Stock kernel has `preempt no` and `usb sound NO` (`snd-usb-audio` missing), so neither the real-time check nor Part 2 (`boardtest sound`) can run on stock.
  - Building the minimal SPI NAND image (Milestone 6a) now frees ~35+ MB RAM, enables `PREEMPT` / `snd-usb-audio` / `hidraw` / `performance` governor, and lets us finish full `boardtest` Part 1 + Part 2 before writing Milestones 3–5.

## Tasks that need no hardware

In recommended order. Each one should keep all tests passing and add tests of its own.

1. **Align dirty rectangles to 4 x 2 pixels.** **Done.** `ChangedArea` in `src/ui/DirtyRects.cpp`
   aligns x and width to multiples of 4 and y and height to multiples of 2, clipped to 480x272,
   and `ui_test` enforces it.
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
