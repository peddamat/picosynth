# Board test, part 1: 20 December 2026

Luckfox Pico Mini B, stock Luckfox Buildroot image as delivered, run over ADB. Copied from the
owner's screen. The top of the report (board, kernel, preempt) was not captured. The real-time
section did not run (see "Real-time" below).

## System

```
cpu       1 core(s), now 1104 MHz, max 1104 MHz, governor was ondemand
drivers   hid yes, usb sound NO, usb host yes
load      6.20 5.21 2.77 1/68 650
programs  smbd(6MB) smbd-notifyd(2MB) smbd-cleanupd(2MB) nmbd(2MB)
```

## Memory

```
total 32.8 MB, available now 14.2 MB
reserved for the camera (CMA) 24.0 MB, of which free 0.0 MB
```

## USB

```
port mode peripheral
no USB devices connected
sound cards: (none)
```

## CPU cost: one voice or effect, percent of one 2.67 ms audio period

| Load | Average | Peak (99.5 %) |
|---|---|---|
| DAISY VA + FILTER | 2.4 | 2.8 |
| DAISY 808 BASS DRUM | 2.9 | 3.2 |
| DAISY 808 SNARE | 11.0 | 11.3 |
| DAISY HI-HAT | 4.4 | 4.6 |
| MSFA DX7, 1 NOTE | 0.6 | 0.8 |
| TINYSOUNDFONT, 1 VOICE | 0.4 | 0.9 |
| PLAITS VA+VCF | 2.7 | 3.1 |
| PLAITS PHASE DIST | 3.2 | 3.6 |
| PLAITS 6-OP FM A | 2.8 | 3.2 |
| PLAITS 6-OP FM B | 2.9 | 3.3 |
| PLAITS 6-OP FM C | 2.9 | 3.3 |
| PLAITS WAVE TERRAIN | 2.7 | 3.3 |
| PLAITS STRING MACHINE | 2.8 | 3.1 |
| PLAITS CHIPTUNE | 0.8 | 1.0 |
| PLAITS VA | 2.5 | 2.8 |
| PLAITS WAVESHAPER | 1.9 | 2.3 |
| PLAITS 2-OP FM | 2.6 | 2.9 |
| PLAITS FORMANT | 2.9 | 3.4 |
| PLAITS HARMONIC | 3.5 | 3.9 |
| PLAITS WAVETABLE | 2.7 | 3.1 |
| PLAITS CHORD | 2.6 | 3.1 |
| PLAITS SPEECH | 1.5 | 2.8 |
| PLAITS SWARM | 2.6 | 2.9 |
| PLAITS NOISE | 2.2 | 2.5 |
| PLAITS PARTICLE | 3.5 | 3.9 |
| PLAITS STRING | 3.3 | 3.7 |
| PLAITS MODAL | 3.2 | 3.6 |
| PLAITS BASS DRUM | 2.2 | 2.6 |
| PLAITS SNARE DRUM | 2.1 | 2.5 |
| PLAITS HI-HAT | 2.3 | 2.7 |
| CLOUDS GRANULAR | 6.2 | 8.8 |
| CLOUDS STRETCH | 21.2 | 29.5 |
| CLOUDS LOOPING DELAY | 4.0 | 5.9 |
| CLOUDS SPECTRAL | 12.2 | **119.9** |

Plaits average 2.6 %, heaviest HARMONIC. Clouds figures exclude the 32/48 kHz conversion.
Screens: 4.9 ms to draw a frame (15 % of the CPU at 30 frames per second), 106 KB sent per frame
in this deliberately busy test.

## Real-time

Not measured. The program stopped as the real-time test began. Cause: every thread had glibc's
default 8 MB stack, and `mlockall` loads all of it into RAM, which was more than the 14 MB free.
`boardtest` now starts its threads with 256 KB stacks. Later results, from our own image, are in
`2026-12-23-milestones-4-5.md` and `docs/HARDWARE.md`.
