# Roadmap

Status on 20 December 2026. Update this file in the same PR whenever a task is finished or the
plan changes.

| Milestone | Result | Needs | Status |
|---|---|---|---|
| 1. Desktop scaffold | Playable test engine and `SOUND` view on Windows and Linux | Nothing | **Done** |
| 2a. Board test | CPU cost per engine, free RAM, audio timing, USB host mode | Luckfox, UART, hub | **Program done, waiting for the owner's results** |
| 2b. MK3 test | Real audio format, screen speed, pads, encoders, LEDs | A Maschine MK3 | Waiting for hardware |
| 3. Engines and sequencer | Engine slots, Plaits, drums, DX7, `SEQ` view | 2a results | Not started |
| 4. Sampler | WAV slicing, SoundFonts, loader thread, `SAMPLER` view | Milestone 3 | Not started |
| 5. Mix and FX | Clouds, delay, limiter, `MIX / FX` view | 2a results | Not started |
| 6. Device image | Minimal Buildroot image that boots straight into the groovebox | 2b | Not started |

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

## Milestone 2a: waiting for the owner

`boardtest` measures every Plaits engine, the four Clouds modes, DX7, SoundFont and the Daisy drums,
then runs 4 and 8 tracks against the real 2.67 ms deadline with the screens drawing. The owner runs
part 1 (USB cable only) and part 2 (USB host mode with a sound card). See `boardtest/README.md`.

When the results arrive, decide using the `8 different Plaits tracks + Clouds + screens` run:

- **No missed periods and audio work under about 70 % average:** go ahead as planned.
- **Missed periods:** look at which loads have a high peak. Options, cheapest first: run Clouds in
  its low-fidelity or mono mode, keep the heaviest Plaits models (such as `MODAL`) to fewer tracks,
  raise the period to 256 frames (5.3 ms latency), or lower the track count.
- **Clouds `SPECTRAL` is bursty** (its FFT work comes in lumps). If its peak misses deadlines while
  its average is fine, run it in its own lower-priority thread with a buffer, or leave that mode out.

Also record free memory after boot. The plan needs about 34 MB for samples, engines and screens.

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
