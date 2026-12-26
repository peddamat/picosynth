# Board test with the sound library: 26 December 2026

Luckfox Pico Mini B with the project's own image, built from `board-try-1` at 7efc00a (sound library and workflow branch
together). No MK3 was connected. The line with the boot options is left out. This was before the limit for notes and before
the line `FULL SONG`.

```
MONAD-PICO board test. Takes about two minutes.

== SYSTEM
board     Luckfox Pico Mini
kernel    5.10.160 #1 PREEMPT Sat Dec 26 10:53:24 UTC 2026
preempt   yes
cpu       1 core(s), now 1104 MHz, max 1104 MHz, governor was performance
drivers   hid yes, hidraw yes, usb sound yes, usb host yes
usb drivers hub snd-usb-audio usb usb-storage usb_ch343 usbfs usbhid uvcvideo
modules   none
load      0.35 0.09 0.03 1/58 400
programs  none above 1.5 MB

== MEMORY
total 54.5 MB, available now 37.7 MB
reserved for the camera (CMA) 1.0 MB, of which free 0.0 MB
free 23.6 MB, cached 6.8 MB, kernel slab 10.6 MB, page tables 0.1 MB
the groovebox wants about 34 MB: 28 samples, 4 engines and effects, 2 screens and program

== USB
port mode peripheral
no USB devices connected
sound cards:
 0 [rvacodec       ]: rv-acodec - rv-acodec
                      rv-acodec
 1 [UAC2Gadget     ]: UAC2_Gadget - UAC2_Gadget
                      UAC2_Gadget 0
 2 [picosynth      ]: MIDI Gadget - f_midi
                      MIDI Gadget
formats of card 1:


== CPU COST, one voice or effect, percent of the audio time
  DAISY VA + FILTER               2.7 %   peak    3.2 %
  DAISY 808 BASS DRUM             3.0 %   peak    3.3 %
  DAISY 808 SNARE                11.6 %   peak   12.1 %
  DAISY HI-HAT                    4.5 %   peak    4.9 %
  MSFA DX7, 1 NOTE                0.6 %   peak    0.9 %
  SOUNDFONT, 1 NOTE               2.2 %   peak    3.3 %
  SOUNDFONT, 4 NOTES              5.3 %   peak    9.9 %
  SAMPLER, 4 STEREO VOICES        4.1 %   peak    6.2 %
  KIT 808 Classic, 6 DRUMS        4.0 %   peak    5.0 %
  KIT 909 Warehouse, 6 DRUMS      6.7 %   peak    7.6 %
  KIT FM Laboratory, 6 DRUMS      6.7 %   peak    7.6 %
  POLY Long 808, 1 NOTE           3.6 %   peak    4.7 %
  POLY Seven Saws, 1 NOTE         5.9 %   peak    6.6 %
  POLY Seven Saws, 8 NOTES       21.5 %   peak   23.0 %
  POLY Velvet Rope, 4 NOTES      11.4 %   peak   12.5 %
  POLY Velvet Rope, 8 NOTES      21.9 %   peak   23.3 %
  POLY Midnight Bells, 8 NOTES   15.3 %   peak   16.8 %
  DAISY VA Rubber Line, 1 NOTE    3.9 %   peak    4.6 %
  PLAITS Swarm Pad, 1 NOTE        4.0 %   peak    4.6 %
  MSFA DX7 Six Sines, 4 NOTES     2.3 %   peak    3.2 %
  MSFA DX7 Six Sines, 8 NOTES     4.6 %   peak    5.5 %
  PLAITS VA+VCF                   2.8 %   peak    3.2 %
  PLAITS PHASE DIST               3.5 %   peak    3.9 %
  PLAITS 6-OP FM A                3.1 %   peak    3.7 %
  PLAITS 6-OP FM B                3.1 %   peak    3.8 %
  PLAITS 6-OP FM C                3.1 %   peak    3.6 %
  PLAITS WAVE TERRAIN             2.9 %   peak    3.8 %
  PLAITS STRING MACHINE           2.9 %   peak    3.4 %
  PLAITS CHIPTUNE                 0.9 %   peak    1.3 %
  PLAITS VA                       2.6 %   peak    3.1 %
  PLAITS WAVESHAPER               2.1 %   peak    2.5 %
  PLAITS 2-OP FM                  3.0 %   peak    3.5 %
  PLAITS FORMANT                  3.0 %   peak    3.5 %
  PLAITS HARMONIC                 3.6 %   peak    4.0 %
  PLAITS WAVETABLE                3.0 %   peak    3.5 %
  PLAITS CHORD                    2.6 %   peak    3.4 %
  PLAITS SPEECH                   1.7 %   peak    3.0 %
  PLAITS SWARM                    2.7 %   peak    3.2 %
  PLAITS NOISE                    2.3 %   peak    2.7 %
  PLAITS PARTICLE                 3.8 %   peak    4.3 %
  PLAITS STRING                   3.5 %   peak    4.2 %
  PLAITS MODAL                    3.3 %   peak    3.8 %
  PLAITS BASS DRUM                2.5 %   peak    3.0 %
  PLAITS SNARE DRUM               2.3 %   peak    2.6 %
  PLAITS HI-HAT                   2.5 %   peak    3.0 %
  CLOUDS GRANULAR                 6.8 %   peak   10.1 %
  CLOUDS STRETCH                  7.8 %   peak   23.6 %
  CLOUDS LOOPING DELAY            4.6 %   peak    7.3 %
  CLOUDS SPECTRAL                13.6 %   peak  134.7 %
  Plaits average 2.8 %, heaviest is PARTICLE. Clouds excludes 32/48 kHz conversion.
  screens: 6.6 ms to draw a frame, 20 % of the CPU at 30 frames per second, 105 KB each

== REAL-TIME, 128 frames at 48 kHz, audio priority 85
idle
  wakes up late   average 8 us, worst 73 us
  missed          0 of 5625 periods
drawing the screens
  wakes up late   average 19 us, worst 83 us
  missed          0 of 5625 periods
  screens         30.3 frames per second
4 Plaits tracks + Clouds + screens
  wakes up late   average 25 us, worst 97 us
  audio work      average 22 %, worst 32 %
  missed          0 of 5625 periods
  screens         30.3 frames per second
8 different Plaits tracks + Clouds + screens
  wakes up late   average 29 us, worst 97 us
  audio work      average 37 %, worst 48 %
  missed          0 of 5625 periods
  screens         30.3 frames per second
worst case: 8 x PARTICLE + Clouds + screens
  wakes up late   average 31 us, worst 152 us
  audio work      average 46 %, worst 55 %
  missed          0 of 5625 periods
  screens         30.3 frames per second

Report saved in /tmp/boardtest.txt
```
