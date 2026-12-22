# Roadmap

Status on 22 December 2026. Update this file in the same PR whenever a task is finished or the
plan changes.

| Milestone | Result | Needs | Status |
|---|---|---|---|
| 1. Desktop scaffold | Playable test engine and `SOUND` view on Windows and Linux | Nothing | **Done** |
| 2a. Board test | CPU cost per engine, free RAM, audio timing, USB host mode | Luckfox, UART, hub | **Done (verified on 6a image)** |
| 6a. Minimal image (SPI NAND) | Stripped Buildroot + PREEMPT/UAC2/HIDRAW kernel, ~36-39 MB free RAM | Luckfox + RKDevTool | **Done** |
| 2b. MK3 test | Real audio format, screen speed, pads, encoders, LEDs | A Maschine MK3 | Waiting for hardware |
| 3. Engines and sequencer | Engine slots, Plaits, drums, DX7, `SEQ` view | 6a verified | **Done** |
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
7. **Linux backends** (**Done**, pending Milestone 2b hardware check), under `src/hal/linux/`:
   - `AlsaBackend` with TinyALSA: fixed commit `0310596`, MK3/USB/`UAC2Gadget` discovery.
   - `WebMk3`: pure-POSIX RFC 6455 HTTP/WebSocket bridge streaming live RGB565 screens and
     interactive mockup UI until the MK3 arrives.
   - `Mk3Usb`: direct Linux kernel `hidraw` (controls + pad LEDs, interface 4) and `usbdevfs`
     bulk transfers (screens, interface 5, RLE + BGR565 switch, never touches DFU interface 6),
     no `libusb`, with byte-fixture tests in `tests/mk3_test.cpp`.
   - `main.cpp` auto-selects `Mk3Usb` when `17cc:1600` is connected, else `WebMk3` (`--auto`,
     `--mk3`, `--web`, `--bgr565`, `--no-rle`, `--dump-hid`).

Later milestones (4 to 6) are described in `docs/DECISIONS.md` and need the 2a results first.

## Open questions (resolved)

1. **Plaits models:** All 24 models (`0..23`).
2. **Polyphony:** 4 voices per polyphonic track (DX7 and SoundFont).
3. **USB library:** Direct kernel `hidraw` + `usbdevfs` ioctls (no `libusb`).
4. **The test engine:** Keep `DAISY VA` alongside `PLAITS` and `DAISY DRUM`.
