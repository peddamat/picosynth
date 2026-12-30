# Decisions

Why the code is the way it is. Add an entry when you make a decision that someone could reasonably
undo by accident.

## Changes to the original specification

The original specification was written before the hardware facts were checked. These details were
changed, and the owner approved the plan with them on 20 December 2026.

| Specification | What was found | Decision |
|---|---|---|
| One thread for HID and display | A full screen takes about 34 ms to send (7.7 MB/s, measured by maschine-fl). Pads would wait behind it | Separate input thread, above display and below audio priority |
| 20-30 FPS screen updates | Both screens in full reach only about 15 FPS | Small per-widget dirty rectangles, plus the MK3's run-length command for flat areas (Milestone 2b) |
| Clouds or Beads on the master bus | Beads was written for a 400 MHz chip, Clouds for 168 MHz, Plaits for 72 MHz | Clouds only |
| 28 MB sample pool | TinySoundFont expands 16-bit samples to 32-bit floats. The mockup's 16.6 MB library would fill 27.8 MB | Patch TinySoundFont to keep 16-bit samples (Milestone 4) |
| About 15 MB of headroom | The Luckfox SDK reserves 24 MB for the camera (`RK_BOOTARGS_CMA_SIZE`) | Cut that to 1-2 MB in our image (Milestone 6) |
| Audio on `hw:0,0`, stereo | The Luckfox's own codec will probably be card 0. The MK3 has line and headphone outputs, so it may expose 4 channels | Find the card by USB ID `17cc:1600` and negotiate the format |
| 128-sample buffer | Plaits is tuned for 12-sample blocks and accepts 24 at most | Keep 128, run engines in 16-frame control blocks, patch Plaits' block size to 16 |
| Kernel options already enabled | The stock SDK config has HID off and no `PREEMPT`, and USB is set to peripheral mode | Our own kernel config and device tree (Milestone 6) |
| `-mfpu=neon` | The Cortex-A7 also has fused multiply-add, and GCC won't vectorise floats for NEON without relaxed math | `-mfpu=neon-vfpv4`, relaxed math on DSP files only |

## Milestone 1 choices

- **The scope shows the real output**, from the selected track, triggered on a rising zero crossing
  of a smoothed copy so the picture stands still. Its height is compressed (`peak^0.45`), because a
  fading note drawn to scale looks flat while it is still clearly audible.
- **`DECAY` fully up means `HOLD`**: the note sustains while held. Handy for trying knobs.
- **`FX SEND` is stored but silent** until the FX bus exists (since Milestone 5 it feeds Clouds). The mockup also moved the envelope's
  sustain with it; that link was removed.
- **The filter is labelled 12 dB/oct**, because it is an SVF. The mockup said 24 dB/oct.
- **The LFO badge from the mockup is left out** until an LFO exists.
- **Muting or changing parameters while a track is silent applies at once.** Otherwise the smoothing
  let the start of the next note through.

## Milestone 2a board findings (20 December 2026)

- **Bring Milestone 6a (minimal SPI NAND image) forward ahead of Milestone 3.** On the stock
  Luckfox Pico Mini B image, `24 MB` CMA + `12 MB` Samba left only `14.2 MB` available RAM (the OOM
  killer terminated `boardtest` at `mlockall`), and the stock kernel lacked both `PREEMPT` and
  `snd-usb-audio`. Meanwhile CPU cost at `1104 MHz` is well within budget (~`34 %` audio for 8
  heaviest Plaits + Clouds Granular, `15 %` screens at 30 fps). Building the target minimal image
  now proves RAM, real-time jitter and USB audio on the real OS before building Milestones 3–5.
- **Clouds `SPECTRAL` stays off the audio thread.** Its FFT bursts peaked at `119.9 %` of the 2.67 ms
  period on the real board (`GRANULAR` peaked at `8.8 %`, `LOOPING DELAY` at `5.9 %`). Either omit
  `SPECTRAL` in Milestone 5 or run it on a lower-priority buffered thread.
- **Explicit small thread stacks before `mlockall`.** On glibc, default thread stacks are 8 MB each;
  `mlockall(MCL_CURRENT | MCL_FUTURE)` on a 64 MB board must use bounded pthread stack sizes (e.g.
  256 KB) in both `boardtest` and the device binary.

## Power and wiring for the MK3 (Milestone 2b, 24 December 2026)

- **No USB hub: 5 V goes into header pin 1 of the Luckfox, and the MK3 is connected straight to its USB-C port.** The
  owner's decision. Pin 1 and the power pin of the USB-C port are one wire (`docs/HARDWARE.md`), so the same supply
  feeds the MK3, and a hub that may feed power backwards is no longer a concern.
- **So pin 1 must never have 5 V while the USB-C port is connected to a PC.** That would join two supplies.
- **Not tried yet.** The supply has to carry both devices. What the MK3 takes has not been measured, so 2 A is a guess
  with a margin.

## What is on the USB-C port decides the mode (24 December 2026, not built yet)

The owner's decisions. They belong to Milestone 6b.

- **picosynth finds out by itself whether a computer or an MK3 is on its USB-C port.** There is no setting, no command
  and no change of the boot partition.
- **MK3: the UI starts on the MK3's screens**, with the MK3 as controller and sound card. The supply on header pin 1
  feeds both. A computer can be on `UART2` at the same time, for the serial console.
- **Mac, Windows or Linux computer: picosynth shows up as a network device and as a USB sound card.** The computer is
  plugged straight into the Luckfox's own USB-C port and powers it, with nothing on pin 1. An enclosure has to leave that
  port reachable, without the USB-A dongle that the MK3 needs.

**Unplug the supply from pin 1 before connecting a computer.** Both feed the same wire. Software can neither detect nor
prevent it, and it can do damage.

### With a computer

- **The groovebox is the web page that exists already** (`WebMk3`), at `http://picosynth.local`. For that it moves to
  port 80 on the board. `172.32.0.93` keeps working if the name does not.
- **Nothing has to be set up on the computer.** The board hands out the address. It names no gateway and no DNS server,
  so the computer keeps its own internet connection.
- **The network device becomes NCM instead of RNDIS**, because macOS has no RNDIS driver. macOS, Linux and Windows 11
  bring one for NCM. Windows 10 is open.
- **The sound card is one stereo input with the master mix at 48 kHz.** No sound goes from the computer to picosynth, and
  tracks are not separate. It is heard through a DAW or the system's own monitoring. The web page plays no sound.
- **SSH, `scp` and ADB stay. USB MIDI and access to the card's files in the web page are added.** The last two are new
  work, each a task of its own.
- **Computers see the name `picosynth`**, for the network device, the sound card and the address.

### Changing the cable

- **A swap between computer and MK3 always cuts the power**, because the 5 V source changes with it. So the song is kept
  on the card, not in RAM: a recovery copy is written a few seconds after a change, never over a saved project, and
  opened at the next start. This adds to Milestone 11f, which opens the last saved project.
- **If the MK3's cable comes loose, the song goes on silently.** Held pads are released. When the MK3 is back, screens,
  lights and sound return at the place the song has reached.

### How it tells them apart

- **It has to try, because the board cannot sense it.** The RV1103 has no USB ID pin (Rockchip's
  [USB guide](https://yvcherl.github.io/newpdf/Common/USB/Rockchip_Developer_Guide_USB_CN.pdf), section 1.1), and the
  power pin of the port always has 5 V, whoever supplies it.
- **Host first.** It looks for `17cc:1600`, which answered 0.6 s after the kernel started. If there is no MK3 after a few
  seconds, it becomes a device and waits for a computer. If none answers either, it starts over.
- **With an MK3 it stays host**, because a change of role would cut off a screen transfer and lock the screens.
- **Once a computer has answered it stays a device**, also while the computer sleeps or restarts. Unplugging it cuts the
  power anyway.

### Starting up (decided overnight, 25 December 2026, approved by the owner)

- **`--mk3` waits for the MK3 instead of ending.** The start script then restarts only what really failed, and the log
  says once what is missing.
- **An MK3 that is on USB without controls gets up to three port resets, 20 s apart, and is then left alone.** The cause of
  that state is not known (`HARDWARE.md`). A reset is the strongest thing software can do, as the 5 V cannot be switched.
- **Unsaved work is opened again without a question.** It is what was there when the power went. `NEW` or `OPEN` gives it
  up, after the usual second press. The page for projects says `Unsaved changes are back`.
- **A copy that makes the program fail is tried three times**, then put aside as `.recovery.bad` and not deleted.
- **Without a card nothing is written at all**, also not to the flash. A page says so once, and `PLAY` goes on.
- **U-Boot has no prompt.** Without it no serial noise can stop the boot. What is given up is repair from the prompt, which
  `BOOT` with `RKDevTool` does as well.

### Settings and shutdown (decided overnight, 25 December 2026, approved by the owner)

- **Pad sensitivity and `FIXED VEL` belong to the device**, not to a project or to one run of the program. So a new
  start keeps them.
- **The backlight does not go below 10 %**, because the way back is on the screen.
- **A buffer that does not open falls back to the shortest one that does.** The setting stays as it was chosen.
- **`SHUT DOWN` does not save the project.** Unsaved changes go into the recovery copy and are there at the next start.
  So a try-out never replaces a good save because the instrument was switched off.
- **The card is taken out of the system only on the board** (`--require-mount`). Elsewhere it belongs to someone else.

### The web page (decided overnight, 25 December 2026, approved by the owner)

- **The `Host` of a request is checked too, not only the `Origin`.** Otherwise a web site could point its own name at the
  board's address, and its page would then have the "right" origin.
- **Any IP address is accepted as `Host`**, because no foreign name is involved then, and the board's address may change.

### The gadget (decided overnight, 25 December 2026, approved by the owner)

- **The computer gets an address from `172.32.0.101` to `.110`, and the mask is `255.255.255.0`.** The mask was
  `255.255.0.0`. `172.32` belongs to the public internet, so the smaller the part we take the better. A computer with the
  old fixed address `172.32.0.100` still works.
- **The board is called `picosynth`**, not `monad-pico`.
- **Without room for all functions, ADB goes first, then MIDI**, and the script finds that out by trying.

### Finding out what is on the port (decided overnight, 25 December 2026, approved by the owner)

- **It goes on looking for ever**, instead of ending with a guess. An MK3 that is plugged in late is found within 15 s.
- **What was found holds until the power goes**, also when the program is restarted. Otherwise each restart would cut the
  computer's connection for some seconds.

### USB MIDI (decided overnight, 25 December 2026, approved by the owner)

- **MIDI notes have their own queue to the audio thread.** Through the input thread they would be up to 20 ms late, and
  not evenly so.
- **Only track 1 has a channel to choose**, and the others follow. Eight settings would need a page of their own.

### The card's files in the web page (decided overnight, 25 December 2026, approved by the owner)

- **Nothing can be deleted or renamed there.** Without a login, the worst that a mistake can do is a replaced file. The
  project list and `SHUT DOWN` with a card reader do the rest.
- **A bundle is uploaded as a folder, its project last.** So a cut leaves a folder without a project, which no list shows.

### To be checked or built first

- **Changing the role while running.** The way for this chip is `otg_mode` of the USB PHY, with `dr_mode = "otg"` in the
  device tree instead of `host` or `peripheral`. With the MK3 it works: 10 of 10 changes each way, and the MK3 was found
  0.7 s after the change (24 December 2026). With a Windows PC it works too: 10 of 10 changes each way (25 December 2026).
- **All USB functions at once.** Network, sound, MIDI and ADB share the controller's endpoints, and all three systems have
  to accept the combination. If it is too much, the proposal is to drop ADB, because SSH does the same.
- **Replacing controller and sound card while the program runs.** An MK3 that was unplugged comes back without a restart
  (PR #62, tried on the MK3). Still missing: `--auto` chooses between MK3 and web page once, at the start.

## Architecture

- **Three threads.** Audio at `SCHED_FIFO` 85. Input (HID, then events to audio) above the UI. UI at
  30 fps draws into RGB565 buffers and sends changed rectangles. Disk loading becomes a fourth,
  low-priority thread in Milestone 4.
- **The UI is a pure function of `UiState`.** A page is a list of widgets, each with a fixed area, a
  draw function and a key (a hash of what it shows). Only widgets whose key changed are redrawn, and
  only pixels that really changed are sent. `ui_test` proves partial updates equal full redraws.
- **The audio core works in 16-frame control blocks** and hands out samples in whatever period size
  the sound card asks for, so the sound never depends on the buffer size.
- **Fonts are baked bitmaps** (`tools/bake_font.py`), so there is no font renderer on the device.

## Build

- **Dependencies come from FetchContent, pinned to commits**, so a fresh machine needs only CMake,
  Git and a compiler, also on Windows.
- **DaisySP is patched at configure time.** It uses ARMv8-only `vmaxnm`/`vminnm` on every ARM CPU,
  which crashes on the Cortex-A7. Only its MIT part is used, so submodules are off.
- **MinGW builds link statically** so the Windows program runs without extra DLLs.
- **`audio_test` replaces `malloc` and `free`** on native Linux builds with glibc, so allocations
  from C code are caught too. Elsewhere it replaces `operator new` and `delete` only.
- **`boardtest` uses TinyALSA (BSD)** rather than alsa-lib, and stubs out TinyALSA's plugin loader,
  because `dlopen` does not work in a static program.
- **The device binary is statically linked with glibc** (`arm-linux-gnueabihf`), so it runs on the
  SDK's uClibc system without matching its libraries.

## Milestone 3 choices (22 December 2026)

- **All 24 Plaits models** are exposed on `MODEL`, with `TrackStrip`'s amp envelope bypassed via
  `VoiceEngine::HasOwnEnvelope()`. `DAISY VA` is kept alongside `PLAITS`.
- **`DAISY DRUM` selects kit voices by MIDI pitch class** (`C/C#` kick, `D/D#/E` snare, `F..G#`
  closed hat choking open hat, `A..B` open hat) to keep all four mockup knobs (`TUNE`, `DECAY`,
  `PUNCH`, `NOISE`). Idle sub-voices are skipped after ~50 ms below -80 dB to save CPU.
- **Polyphony target for DX7 and SoundFont:** 4 voices per polyphonic track.
- **MK3 USB backend:** direct Linux kernel `hidraw` + `usbdevfs` ioctls instead of `libusb`
  (avoids LGPL-2.1 static-linking relinking obligations).
- **Sequencer runs inside `AudioCore::Process` on the 16-frame control-block grid**, receiving
  patterns through a lock-free triple buffer (`Snapshot<PatternState>`). Onsets never depend on the
  sound card's period size, and zero-drift beat math keeps polymetric tracks locked.

## Milestone 4 choices (23 December 2026)

- **Tracks can be stereo.** The owner wants stereo samples, with mixing down to mono as an option
  that halves their RAM. An engine that returns true from `IsStereo()` gets a second filter in
  `TrackStrip`. Mono engines take the old path and pay nothing for it.
- **The `SAMPLER` view's right-hand knobs are the shared `CUTOFF / RESO / DECAY / FX SEND`**, not the
  mockup's `ATTACK / RELEASE / FILTER / DRIVE`. That keeps step locks, `LOCK` and the `SOUND` view
  the same for every engine.
- **Samples are immutable and reference counted.** An engine holds a reference, so a sample is freed
  after the audio thread has retired its last engine, and never on the audio thread. Loading another
  file is therefore an ordinary engine swap.
- **With 2 or more slices, notes ignore `NoteOff` and play to the end of the slice**, like a drum
  machine. Because of that `VoiceEngine` has `Panic()`, which has to silence everything.
- **Sliced notes keep the `PITCH` they started with.** Otherwise a `PITCH` lock on one step would
  bend the tail of the step before it.
- **One loader thread does all file access.** It talks to the input thread only, through two rings and
  a `Snapshot` of the file list. Only one file is read at a time, and a newer pick on a track replaces
  one that still waits. On the Luckfox the thread runs at `nice 10`.
- **If only a track's own old sample is in the way, it is unloaded first**, so a 20 MB file can replace
  another 20 MB file. The track is silent while the new one loads. Otherwise the old sample plays on.
- **The same file is in RAM once**, however many tracks use it. Its mono version counts as another file.
- **A new file keeps the knobs of a track that already plays samples**, so files can be compared in the
  same slices.
- **The original pitch is at note 48**, not 60. It is in reach at the default octave (`K` on the web page).
- **SoundFonts: TinySoundFont, patched to keep 16-bit samples.** Its output differs from the original by
  less than 1e-7. `ReadSoundFont` checks every table in the file first, because TinySoundFont uses their
  contents as indexes without checking them. It is then handed a new, tidy file with only those tables.
- **SoundFont polyphony is 4 notes on 16 internal voices**, because stereo sounds take two voices a note.
  A fifth note fades out a released note first, otherwise the oldest, in 10 ms.
- **`BANK` and `PRESET` step through the sounds the font really has.** Fixed 0-127 ranges would leave most
  of the knob's travel silent. The same step of a pattern can therefore pick another sound in another font.
- **`DECAY` works on top of a SoundFont's own envelope.** At `HOLD` the font alone decides.
- **A track holds one file**, a WAV or a SoundFont. Loading the other kind takes the first one out of RAM.
- **Compressed SoundFonts (`.sf3`) are refused**, since they would need an Ogg decoder and grow in RAM.
- **The browser's preview is a ninth voice in `AudioCore`**, not a temporary engine on the selected track, so
  trying files never touches a track that is playing. It has no filter and does not show on the scope.
- **A WAV preview reads only the first 4 seconds**, at most 0.8 MB for a 48 kHz stereo file. A SoundFont has
  to be read completely, so a track that loads the same font next takes over that copy.
- **A preview never stands in the way of a load.** It leaves RAM first, and one that is still being read is
  cancelled. If a preview does not fit, the browser says so and nothing is unloaded for it.
- **A project is a text file** with one line per item, described in `docs/PROJECT_FORMAT.md`. It can be compared and
  repaired by hand. A program loads what it knows of a newer file and never saves over it. `ReadProject` checks every value and needs the `end`
  line, so a damaged or cut-off file is refused as a whole and the current project stays.
- **Projects name their samples and do not contain them.** If a file is missing, the track stays silent, the
  `FILE` screen says so, and saving again keeps the name. Paths must stay below the sample folder.
- **A sample is checksummed while it is read**, not in a second pass, because the card is the slow part. The
  checksum covers the whole file, so any computer can confirm it.
- **A sample that does not match is still loaded**, with a warning, because a slightly edited file is better than
  silence. The project keeps asking for the original, so putting that back is enough.
- **The history is a copy, not a rename**, so there is a project under its own name whenever the power fails. If the
  copy cannot be written, the save goes ahead without it.
- **Saving writes a new file and then renames it**, with a `sync` before and after on the Luckfox, so losing
  power leaves the old project or the new one, never half of one.
- **A bundle plays without being unpacked.** Its files are found like moved ones, by path and checksum. Copying them to
  `SAMPLES` would take twice the space, and could collide with other files of the same name.
- **Only a saved project becomes a bundle**, so the two never differ under one name.
- **The audio thread switches patterns and scenes, not the input thread.** The input thread sees a step only after it
  has started, so it hands over the next patterns early, with the step they start at (`PatternSwitch`). Before that, a
  note on the first step of a new pattern came a whole bar late.
- **Loading a project stops the sequencer** and unloads all old samples before it reads new ones, because two
  projects together may not fit into 28 MB. Master volume is not saved, so that loading never gets loud.
- **A track copies the 128 bytes of its DX7 voice**, and a project contains them. The bank is not needed again.
  The voice sets `ALGO` and `FEEDBACK`. At their middle position, `RATIO` and `INDEX` leave it unchanged.
- **A wrong checksum in a `.syx` bank is ignored**, because such banks are common. Every value is limited to
  the DX7's range instead, since MSFA uses some of them as indexes.

## Milestone 5 choices (23 December 2026)

- **The master limiter is our own.** DaisySP's has no look-ahead and guarantees no ceiling. Ours is 48 samples
  (1 ms) late, never exceeds -0.3 dBFS, and passes everything below that unchanged. The soft clipper it
  replaced bent every signal above half of full scale.
- **`PAN` only makes one side quieter.** The middle is exactly the old sound, so projects from before the
  mixer keep their balance.
- **Level and pan come after the scope**, which shows the track itself. The meters come after both.
- **Meters do not count as a new scope picture** (`AudioSnapshot::sequence`). Otherwise the scope would be
  redrawn 30 times a second for nothing.
- **`SEND A` in the mixer is the `FX SEND` knob of the `SOUND` page**, not a second value.
- **Clouds runs at its own 32 kHz**, with a small resampler on both sides. Three control blocks at 48 kHz are
  exactly one Clouds block. Measured on the board against running it directly at 48 kHz: 15.4 % against 17.3 %
  (`GRANULAR`), 12.6 % against 13.8 % (`STRETCH`), 8.5 % against 7.7 % (`LOOP DLY`). It also keeps the pitch of its
  reverb and the length of its 1 s memory.
- **Clouds is patched so that `STRETCH` plays.** Upstream removed a duplicate `done_ = false` in `window.h` twice,
  which left none, and the mode silent. The 21 % the board test measured for `STRETCH` in Milestone 2a was
  therefore without its windows.
- **Clouds' correlator is patched** to avoid a shift by 32, which x86 and ARM do differently. The simulator could
  otherwise pick other `STRETCH` matches than the board.
- **Clouds knobs stay below 1.0**, because at exactly 1.0 it reads one entry past the end of its tables.
- **Both effects rest when nothing is left to hear.** Clouds waits longer than its memory lasts, so no old
  sound can come back when it wakes up.
- **`Panic` does not erase the effects' memory**, which would take too long on the audio thread. The delay skips
  its old samples. Clouds stays closed for 1.8 s and records silence over them.
- **Both sends come after level and mute**, and the tails go on when a track is muted.
- **A new delay time fades in** instead of sliding, so changing the tempo does not bend the pitch.
- **`FX SEND` starts at 0 %**, and projects from before the effects load with 0 % (the owner's decision). They
  are version 1 files without an `fx` line, that is how `ReadProject` recognises them. `FX SEND` step locks are kept.
- **`Pump` reacts to notes, not to sound.** Every note of the source track starts it in the same 16-frame block, so
  it adds no latency. It also works when the source is muted, and the source never ducks itself.
- **A repeat starts on the beat.** Until then the part that will be repeated is still playing. Pressing a pad a
  little late therefore catches the beat that has just begun. With the sequencer stopped it starts at once.
- **While repeating, the memory records the repeat itself.** The loop can run for as long as the pad is held, and
  a second pad can repeat a part of it.
- **At 70 % on the strip, where it starts, effects without a sweep are complete.** The two filters and the bitcrush
  go further above that. Octaves are always exact.
- **`DRUM BREAK` keeps the pump's source, `DRUM` tracks, and tracks on the three Plaits drum models.** A WAV
  loop is not recognised as drums, unless it is the pump's source.
- **`SOLO`, `DELAY` and `CLOUDS` on the pads are for the selected track**, the others for the whole mix. The
  browser preview stays outside all of them.
- **An effect ends with its pad, not with `PERFORM`**, so one hand is enough after the start.
- **DX7 pitch bend is given to MSFA beyond MIDI's range**, which would end at 3 semitones. This also corrected
  the strip, which bent DX7 tracks by 3 semitones instead of 2.
- **The picture on the Clouds page shows the knobs, not the real grains.** Moving grains would have to be sent
  to the MK3 all the time.
- **A lock lasts until the next note, or the next lock of the same knob**, as before. Patterns with the old single
  lock per step sound exactly the same (compared sample by sample). Without another note, a lock also ends at the
  next step once no step of the pattern locks that knob any more, so an erased lock cannot stay on a track.
- **After a stop, a note played by hand ends all locks.** The knobs on the screen are then what is heard.
- **A fifth knob does not push out another one.** It still works live, and the screen shows `STEP FULL`.
- **`AUTO` writes while a knob is held**, not only while it moves, so an old recording can be flattened. Knobs that
  do not report touch count as let go 300 ms after the last movement.
- **With `EVENTS` on, knobs edit the selected step** and `AUTO` does not record.
- **`ERASE` + a knob does not turn it.** It clears that knob in the whole pattern, or while knobs are locked to one
  step, only there. Clearing a pattern or a step with `ERASE` also clears its locks.
- **Version 1 projects keep one lock in the `step` line** and all of them in an extra `locks` line if there are more.
  The oldest ones can contain locks on steps without a note. They did nothing then, so
  they are dropped when loading.
- **`ENGINE` also sends the new engine's knob values to the audio thread**, which needs them when a lock ends. Before,
  the first four knobs went back to the values of the old engine.
- **A macro moves the real knobs**, so the screens, `AUTO` locks and saving need to know nothing about it. A knob is at
  its rest position plus macro value times depth, added up over all macros that move it. A knob that runs into its
  end comes back to where it was.
- **A knob never jumps because of a macro.** Assigning one to a macro that is up leaves it where it is, and so does
  removing it. Turned by hand, or reset by `ENGINE`, it keeps that distance to the macro from then on.
- **`SHIFT` + `MACRO` waits for knobs until `MACRO` is pressed.** Ending after the first one would let the rest of
  the same turn move something else. While it waits, knobs only assign. A new target starts at +50 %.
- **Macros move the knobs that steps can lock.** Those belong to a track. The effects and `PUMP` are left out.
- **Macros are not recorded by `AUTO`**, which writes one track at a time. A step lock wins over a macro.

## Visual design (24 December 2026)

The screens no longer follow the look of `docs/design/mk3_pico_groovebox.html`. The mockup is still right about what
each view contains. `docs/design/screens/` has pictures of the four views, written by `ui_test`.

- **Four columns of 120 pixels on each screen**, because the MK3 has four buttons above and four knobs below each one.
  A knob's name, value and bar are above the knob, and the top row names the button above it.
- **Text moves towards its knob.** The knobs are 28 mm apart and a column is 24 mm wide. So the outer columns are aligned
  to the outside and the inner ones are centred. That puts short text within 3 mm of the middle of its knob.
- **No capital is lower than 10 pixels.** That is 2 mm, the size of the words printed on the buttons of the MK3.
- **The value is the largest text of a knob.** It is read at arm's length while turning. It is 18 pixels high, or
  3.6 mm.
- **On `SOUND`, a touched knob takes over the title** of its screen: its name, its value, and how many steps and
  which macro move it. The MK3 reports the touch before the knob turns.
- **The bar under a value shows what kind of knob it is:** one line for a range, a mark in the middle for plus and minus,
  pieces for a choice, full or empty for a switch.
- **Colour means a track, or a state.** Each track has one colour, on the screens and on the pads. Red is for
  recording and errors, green for play and amber for a notice. Everything else is grey. Track 2 was red, and is
  orange now for that reason.
- **The track number, tempo and beat stay in the same place on every page**, and so do `REC`, `AUTO` and `EVENTS`.
- **Barlow Semi Condensed instead of JetBrains Mono.** Names fit without abbreviations. Its figures all have the same
  width, so a value does not move while it changes. The sizes are chosen so capitals are a whole number of pixels high.
- **Black background without frames.** Filled panels separate things, so there are fewer lines to look at. The
  amount of data for the MK3 stays about the same.

## Lights (Milestone 11a, 24 December 2026)

What each light means is in the table in `docs/UI_PLAN.md`. `src/hal/Lights.cpp` applies it.

- **One light per function, not per button.** `CHANNEL` and the first key above the screens both open `SOUND`, so they
  look the same. The MK3 code only has a list that says which light belongs to which function. In a lesson both blink
  too, and the card says why: `ARRANGER blinks as well. It does the same.` The owner had marked the two blinking buttons
  as a fault, and then preferred the explanation to a light of its own for each (29 December 2026).
- **Three levels.** The MK3 has four, but off and dim are already hard to tell apart in daylight.
- **Off is sent as 0.** `(colour << 2) | 0` is dim in two open drivers for NI devices.
- **An empty step is off, although a hit sets it.** Otherwise the pattern would not stand out.
- **Scenes look like patterns**: white plays, coloured is stored, dim is empty. Dim for stored and off for empty would
  have been white like the playing one, but nothing may depend on the difference between off and dim.
- **The group of a track that cannot be heard is off**, whether through its own `MUTE` or the `SOLO` of another track.
- **One light says which page is open.** A view under another page is dim, because pressing it goes back there.
- **While a button is held, what works with it is bright, not dim.** The difference to off has to be seen at once.
- **The strip lights up from the middle** for `PITCH`, `MOD` and `PERFORM`, because all three do nothing there. For
  `NOTES` it shows one field per note.
- **A pad that lights up does what the page shows.** With `PATTERN` open and step pads, pads 5 to 16 changed steps that
  were not on the screen. With `DUPLICATE` held, they copied to the pattern of the pad below. Now they do nothing.
- **`SHIFT` + `<` or `>` is made an octave in `App`**, not in the MK3 decoder, so the web page does the same.

## Action keys (Milestone 11b, 24 December 2026)

- **One table says what the four keys above the right screen do** (`src/ui/Actions.cpp`). The screens, the lights, the
  simulator, the web page and `App` all ask it, so a key never does something else than its name.
- **A page with actions of its own loses `PLAY`, `ENGINE` and `MUTE`** on these keys. All three have a button of their
  own, and a mixed row would change its meaning from page to page.
- **The names change while `SHIFT` is held.** Only pages with a second row do that. On the others `SHIFT` changes nothing.
- **Only what cannot be undone asks.** `OPEN` asks if something is not saved, `MIX` if it would replace a pattern with
  steps. The key blinks, and the same key again means yes. Any other button, pad or knob means no. Notes from a MIDI
  keyboard and `SHIFT` do not count, and there is no time limit, because a blinking key cannot be overlooked.
- **`MIX` left `SHIFT` + `DUPLICATE`**, which becomes `DOUBLE` in 11d. That one replaced a pattern without asking, and
  did nothing if the target was the current pattern. Now that works, and `SHIFT` + pad 1 undoes it.
- **`DUPLICATE` no longer makes a bundle.** On the `FILE` page it now does the same as everywhere else.

## Step page (Milestone 11c, 24 December 2026)

- **A hit on an empty step adds it at once**, so that it is heard in time. Only a hit on an existing step has to wait for
  the release, because until then it could be the start of holding it.
- **Short means less than 250 ms with no knob touched or turned.** Then the step is removed. Holding longer opens the page and
  keeps the step, also if nothing was turned, because looking at a step must not delete it. Without this delay the
  page would flash at every hit.
- **The first turn is already about the step.** A turn or touch opens the page without waiting.
- **In `SOUND`, `SAMPLER` and `MIX / FX` the page stays closed.** Their knobs are the ones to lock, and they show the
  value of the held step. In `SEQ` or on top of another page, the Step page opens and goes away with the pad.
- **With several pads down, the page is about the last one.** After its release it is about the one before. Another
  track, pattern or project ends the hold, and nothing is removed.
- **`EVENTS` has two parts, the page and the locking.** Another page covers the first but not the second, because locking
  a filter means going to `SOUND`. `EVENTS` then brings the page back, and pressed on the page or with `DONE` it ends both.
  `STEP` also ends it, because the pads are for the steps again.
- **On the page that stays open, step pads turn into note pads**, in the mode used before `STEP`. The pad with the step's
  note is bright. Its lights follow, so `STEP` is not lit then. Since steps hold several notes, see "Several notes on the
  Step page".
- **`PASTE` and `CLEAR` do not ask**, because `SHIFT` + pad 1 undoes them.
- **Repeats are drawn inside one step**, unlike in the drawing. That is how they sound: the note length can only make
  them shorter.
- **A click on a step on the screen still switches it at once.** A mouse has no second hand to turn a knob with.

## Several notes on the Step page (30 December 2026)

- **With `EVENTS` on, the pads are the notes of the step.** Bright: it has this note. A hit on a dark pad adds its note, a
  short hit on a bright one takes it out, a longer one keeps it, as with step pads. So another note takes two hits, or the
  `NOTE` knob. Before, a hit replaced the note, which cannot make a chord. In `CHORDS` a pad adds or removes its whole chord.
- **No pad is bright on an empty step**, because it has no notes. The screen still shows the one that a push would add.
- **An added note is as loud, as long and as late as the first one of the step**, so that it belongs to a played chord.
- **The knobs change all notes of the step by the same amount**, and stop when the first is at its limit. So a chord keeps
  its shape, its touch and its timing. The knob shows the largest value, with `mixed` if they differ.
- **One note is picked** by holding its pad while turning, or with the 4D encoder while a step pad is held. It goes from low
  to high, and all of them come before the lowest. Letting go ends it.
- **`NOTE` jumps over the other notes of the step** for a picked note, because a step cannot have the same one twice.
- **`TIMING` moves in 64ths of a step.** Finer than this, `ON GRID` would be hard to find. It shows the timing as it was
  played, also if `TIGHT` moves the notes to the grid.
- **The lines in `SEQ` begin where the notes play**, with `TIGHT`, and end where they are cut off.
- **The keys of a computer still replace the note**, because they have no lights to show what is there.

## Printed words (Milestone 11d, 24 December 2026)

- **`SHIFT` + a button or pad does what is printed on it, or nothing.** So `SHIFT` + `VARIATION` (printed: Navigate) no
  longer undoes, and `SHIFT` + `ERASE` (Replace) no longer clears the pattern. Pads 1 and 9 do that. It works in every
  pad mode, and is about what the page shows (see "`SHIFT` + pad on every page"). `PERFORM`, `ERASE` and `DUPLICATE` come first if they are held too.
- **One table has the words and functions of the pads** (`src/ui/ShiftPads.cpp`). `App` and the lights use it, and
  `web_test` compares it with the words on the web page. A pad is lit if it would change something now. To find that out,
  the edit is tried on a copy, so light and function cannot disagree.
- **Undo covers every change to a pattern.** A single step that was hit by mistake is the most common one. With only the
  large edits, undo would also have thrown away the steps entered since then.
- **Nothing that edits a pattern has to know about undo.** `App::KeepHistory` compares the patterns after each event, and
  so also finds what a later feature changes. It only compares after `PublishPattern`.
- **A knob turn is one change**, until it rests for a second. So is everything recorded with `REC` or `AUTO` until that
  is turned off or the sequencer stops. 16 changes are kept for each track, about 18 KB. Projects do not store them.
- **The `UNDO` knob on the `PATTERN` page goes through the history**, left to undo and right to redo. Before, any turn
  undid.
- **`Clear` leaves the locks, `Clear Auto` leaves the notes.** They are two words on the MK3. A lock on a step without a note
  still moves its knob.
- **Transposing moves all notes or none.** At the end of the MIDI range, some notes would otherwise stop and change the
  melody. Steps that are off keep their note. On a drum track it changes the drums, because their notes are the drums.
- **`Nudge` moves whole steps**, with their locks and lengths. The first and last step join. A Euclidean pattern keeps
  its knobs, because `ROTATE` moves along.
- **`Copy` takes a pattern to any track or slot.** On the Step page it takes the step, like the key there.

## Song page (Milestone 11e, 24 December 2026)

- **The number of a scene is its place in the song.** Pads, knobs, screen and project file agree without a second list,
  and older versions play the file in the same order. The price: after `MOVE TO`, some pads have another scene.
- **Moving a scene changes nothing that is heard.** The scene that plays, the one that waits and the chosen one keep
  their contents and get their new number, and the song goes on after the new place.
- **`COPY` puts the copy right after the original**, because the next part of a song is often a variation of the last
  one. It needs an unused scene, so nothing is replaced and there is no question. The copy becomes the chosen one.
- **`STORE NOW` and `CLEAR` ask for a second press if the scene is in use**, because scenes have no undo. `DUPLICATE` and
  `ERASE` + pad do not ask: two hands are not an accident. When the song moves on, the question is over, because the
  chosen scene can be another one now.
- **The width of a card grows with its bars, but not in proportion.** Otherwise a scene of one bar next to one of 64
  could not be read. The green line shows how far the scene is, not the time in seconds.
- **The 4D encoder chooses a scene without playing it, and a push plays it.** Before, it changed the view underneath.
- **A song also moves on with `CHANGE AT` = `OFF`**, at a bar line. Before, it stayed in its scene for ever. `OFF` is about
  what one changes by hand.
- **`SELECT` opens the Song page**, and closes it. Until 25 December 2026 it was also the switch `SONG` there, see "Traps".

## Mute and solo, held (Milestone 11i, 24 December 2026)

- **A short press is under 250 ms**, as for a step pad, and changes the selected track when the button is let go. A
  longer one, or one during which a pad or another button was pressed, changes nothing.
- **The page shows after 250 ms or with the first pad**, so that it does not flash at a short press. The pads and keys
  work from the start, and the lights change at once.
- **The page is not an overlay that is opened.** It lies over whatever is shown, and nothing has to be restored when the
  button is let go. `ButtonHold` (`src/app/ButtonHold.h`) keeps which buttons are down.
- **`NOW` is the start**, because `MUTE` always worked at once. A short press is always at once. So are the `MUTE` key
  above the right screen, which stays a simple press, and the 4D push in `MIX / FX`.
- **The bar is fixed when the first change starts to wait.** Later ones join it. A second hit on a waiting track takes
  it back, and so does a short press that changes it at once. A scene that sets the same takes it back too.
- **The audio thread mutes at the bar**, before the notes of that step. The mutes are a part of the `PatternSwitch` with
  their own step and number, so that patterns or a scene can switch earlier and neither replaces the other. A scene at
  the same bar sets its mutes first, and the waiting changes come on top.
- **The other buttons still work while `MUTE` is held**, without light, as with `ERASE`. Knobs and pads 9 to 16 do
  nothing, because the page does not show what they would change.
- **Bright pads are tracks that are not muted**, on the `SOLO` page the soloed ones. `MUTE` or `SOLO` blinks while such a
  change waits.

## Copy and erase, held (Milestone 11j, 24 December 2026)

- **The pages work like that of `MUTE`**: they show after 250 ms or with the first pad or key, `DUPLICATE` and `ERASE`
  work from the moment they are down, and nothing has to be restored. `ERASE` goes first if both are held.
- **Pads are always the patterns of this track**, also with `SOUND` chosen, so that `DUPLICATE` + pad does what it did.
- **A group button is another track.** `PATTERN` writes the pattern of the same number there. A track that plays
  another pattern goes on with it. `BOTH` is the sound and that pattern.
- **A sound is the engine, its knobs, cutoff, resonance, decay, trim and the sample, SoundFont or DX7 voice.** `LEVEL`,
  `PAN`, both sends and `PUMP` are how the track sits in the mix and stay, as in the factory sounds. Samples are shared,
  not copied. Macros stay with the knobs they move.
- **Replacing a sound that was worked on wants the same group button twice**, because sounds have no undo. An engine
  with its default knobs and no file is replaced at once. The button blinks and its tile says `AGAIN`. Any other key or
  pad, or letting go, means no. If the engine changes, `ENGINE` on the target brings the old knobs back, not the file.
- **A copy over a pattern can be undone** once that slot plays, also with the pads, which could not be undone before.
  There is one history for each track, so it replaces the history of the pattern that was edited last, and the next edit
  of another pattern of that track drops it.
- **Step locks are copied as they are.** On a track with another engine, the first four knobs mean something else.
  `BOTH` brings the engine along.
- **`ERASE` does what it did.** Its page shows the 16 steps of the page as the pads are lit, and on `SOUND`, `SAMPLER`
  and `MIX / FX` the knobs that have a recording, which a touch clears as before. Knobs that would not clear anything do
  nothing while the page shows, touched or turned, because what they change is hidden. A group button clears nothing and
  still selects its track.
- **The pages stay away where the buttons are about something else**: the Song page (scenes), the Name page and while
  `PERFORM` is on. `ERASE` also on the Step, Macro and Automation pages, while a macro waits for a knob and while knobs are locked to a
  step. `DUPLICATE` shows its page over the Automation and Snapshot pages, because its pads are patterns there too.

## Last song and older versions (Milestone 11f, 24 December 2026)

- **`.last` in the project folder holds the name of the project** that was last opened or saved. It is with the projects,
  so another card continues with its own song. It is only written when the name changes.
- **If the last project cannot be opened, the `FILE` page opens and says why.** An empty groovebox without a word would
  look like a lost song. The project is then the chosen one in the list, so `VERSIONS` leads to its older saves.
- **`--new` and `--wav` do not continue.** Tests of the UI need a known start, and a given file must not be replaced.
- **`NEW` is silent**: no notes and no scenes, and every track has the first engine. The pattern after a start without a last
  project stays, because it shows at once that the sound works.
- **`NEW` does not forget the last project.** The next start opens it again, unless the new one was saved.
- **`OPEN COPY` gives a project without a file.** `SAVE` then makes a new one, so neither the project nor its history
  changes. It asks for a second press if something is not saved, because that is in no file.
- **All saves are read when the page opens**, about 40 KB each, and freed when it closes. Turning the knob then compares at
  once, and what opens is what was shown, even if a save has moved the files since.
- **Now is compared as text that was read again**, because a project file rounds its numbers. Otherwise, a knob could be
  different from itself. The comparison repeats twice a second, because one can go on playing on this page.
- **A line for the song below the tracks**, which is not in the drawing. Without it, a save with other scenes or another
  tempo would say `same` eight times.

## Snapshot page (Milestone 11l, 24 December 2026)

- **The second press of `LOCK` shows instead of restoring** (decision 5 of `UI_PLAN.md`). A third press closes the page.
  `SHIFT` + `LOCK` restores at once. Without a snapshot it does nothing.
- **`RESTORE` takes one press.** The page shows what it changes, it is used while playing, and `SHIFT` + `LOCK` does the
  same without asking. Its key is amber, as in the drawing. It restores every knob and ends `LOCK`.
- **`TRACK ONLY` leaves the effects and macros alone**, because they belong to no track. The page and the snapshot stay.
- **`NEW` and `KEEP` take one press too.** They drop the old snapshot but change nothing that is heard.
- **Effects and macros have a card under the tracks**, and their rows follow those of the selected track. The drawing does
  not have them, and `RESTORE` would change them without saying so.
- **Three rows fit.** The `LIST` knob and the 4D encoder reach the others.
- **Moved means elsewhere and reading differently**, by at least 0.002 of the way. A knob turned back is the same again.
- **The first four knobs of a track with another engine than at `LOCK` are not compared.** Their old values mean something
  else. They go back to their own engine, as before. The title says `new engine`.

## Automation page (Milestone 11k, 24 December 2026)

- **The pads are steps here, whatever the pad mode.** They only choose a step and never add or remove its note, because
  a knob can be recorded in a step without one, and holding a pad to set it must not change what plays. Bright pads
  are the steps where the shown knob is recorded.
- **The strip sets the value where the finger is**, from left to right, while a step pad is held. One touch is one `UNDO`
  step, also if the finger rests. The finger does not go back to bending the pitch when the pad is let go first.
- **`VALUE` does the same without the strip**, for the selected step. A step without a value starts from where the knob is.
- **`ERASE` + a touch clears a knob**, not only a turn, on this page and on the pages with the track's knobs. Here it is
  `KNOB` or `VALUE`, which are about the shown knob.
- **`ERASE` + pad removes the value of the shown knob at that step**, because a pad does what the page shows.
- **4D up and down move in the list, `<` and `>` turn the pages**, as on the other pages. Left and right stay the track.
- **Under the `MUTE` or `SOLO` page nothing is set.** A held step is let go as usual, but the strip does not change it.
- **No key asks**, because `UNDO` brings back what `CLEAR KNOB` and `CLEAR ALL` remove.
- **`FOLLOW` waits while a step pad is held**, so that the held step stays in sight.
- **The label of the dashed line moves out of the way of bars**, to the left or above them.
- **The list has five rows** and scrolls with the chosen knob. The right screen has no knobs, so it uses their room.

## Long notes (Milestone 9a)

- **A long note belongs to its step.** It ends when that step is cleared, falls beyond the pattern's length or is
  replaced by another pattern. Otherwise a drone could go on for several bars with nothing on the screen to stop it.
  A step that does not play, because of its probability or condition, does not end the note before it.
- **`PatternState::source` tells an edit from another pattern.** Both arrive as a new `PatternState`, and only the
  second one ends notes. A planned switch carries the value that the pattern will have after it.
- **The rest of a note is counted in steps, not frames**, so it keeps its place when the tempo changes.
- **`NOTE` took the knob of `BPM`** on the `SEQ` view. The tempo has its own button, and note length had no control.

## Pages of steps (Milestone 9b)

- **The selected step is on the page that was chosen last.** Turning the page moves the selection along, and selecting
  a step turns the page, so the knobs change something that can be seen. Another track shows the same page, and its
  selection comes to it. Only `FOLLOW` shows another page than the one with the selected step.
- **Choosing a page turns `FOLLOW` off** while the sequencer plays. Otherwise it would turn back with the next step.
- **Only pages that the pattern reaches can be chosen.** A 16-step pattern works as if there were no pages, and
  `STEP` keeps its fine range there.
- **The arrows turn pages wherever steps can be seen**: in `SEQ`, on the Step page, and with step pads in any view.
  Elsewhere they are the octave, see "First notes from UI testing".

## 64 steps (Milestone 9c)

- **Every pattern has room for 64 steps**, whatever its length. Fixed arrays need no allocation, and the whole
  pattern goes to the audio thread as before. One edit copies about 28 KB instead of 6 KB, on the input thread.
- **Position 1 of a pattern is not where it was switched on.** `step = global step % length`, so tracks of different
  lengths keep their places. A 64-step pattern that starts in bar 2 starts at step 17.
- **The version 1 reader keeps its own limit of 16 steps.** Files of that version can hold no more, so more is damage.
- **Knobs with steps remember small turns** (`TurnStepped`), unless the value changed elsewhere. `LENGTH` would
  otherwise jump after a change of pattern, and `EUCLID K` would never move with slow turns.

## Recording lengths and doubling (Milestone 9d)

- **`REC` measures a held pad in steps**, so the length is right at any tempo and buffer size. It leaves the length alone while
  stopped, after a restart and with `NOTE REPEAT`. How: "`REC` as played".
- **Doubling a Euclidean pattern doubles `K` too.** That gives exactly the same steps, so the knobs go on from there.
- **Undo belongs to a pattern slot.** It is offered while that slot plays, and again after coming back to it, unless
  another pattern of the track was changed meanwhile. Copying another pattern into the slot drops it.

## Storing scenes (Milestone 3d)

- **Storing takes what plays: the patterns and `MUTE`.** `SOLO` is for listening for a moment, so it stays out, and so
  does a pattern that still waits for its bar line. The bars stay as they were. An empty scene joins the song.
- **`DUPLICATE` and `ERASE` with a pad, not `SHIFT`.** They already mean copy and remove there, and `SHIFT` + pad will do
  what the MK3 has printed on the pads.
- **The knobs change a chosen scene, not always the one that plays**, so that the next scene can be prepared. If the
  chosen one plays, its changes are heard, and the choice goes along when the song moves on.
- **Storing during a song does not move the song.** Otherwise the stored scene would become the current one, and the
  song would go on from there.
- **Emptying the scene that plays changes nothing that is heard.**

## Sounds and their level trim (Milestone 10a)

- **The trim is not the mixer's level.** It is a second gain on the track, so loading a sound does not move a fader,
  and a mix survives trying sounds. It comes before both sends and the meter. `ENGINE`, a new DX7 voice and a sample
  file put it back to 0 dB, because the sound it belonged to is gone.
- **The factory sounds are one text file, built into the program as bytes** (`cmake/embed_text.cmake`). Nothing has
  to be installed on the card, and MSVC limits the length of a string literal.

## Louder STRINGS and STRING (25 December 2026)

*Decided overnight from the owner's note about quiet pads. Approved by the owner on 25 December 2026, not yet heard.*

- **Two Plaits models get 8 dB, in `PlaitsVoice`.** Measured with each model's default knobs at notes 36 to 72, `STRINGS`
  was at -23 to -27 dB and `STRING` at -32 to -36 dB (RMS), most others at -14 to -23 dB. A gain in the engine works for
  the browser, factory sounds and new tracks alike, and needs no trim.
- **The other models keep their level**, though they are uneven too: `6-OP A` and `CHIPTUNE` are at -6 dB, `HI-HAT` and
  `SNARE` between -22 and -32 dB. Songs were balanced with these levels.
- **Songs made before sound different on these two models.** The five demo songs that use them have 8 dB less trim now, so
  they sound as before. A song of your own needs `TRIM` or `LEVEL` turned down by 8 dB on such a track.

## 808 kick and hi-hat (24 December 2026)

- **The kick of `DAISY DRUM` is Plaits' `AnalogBassDrum`, not DaisySP's port of it.** DaisySP's `SetDecay` maps the
  knob to a negative number, where the original takes 0 to 1, and it multiplies both FM amounts by 50. The kick was a
  click that fell 40 dB in 0.08 s. Now `DECAY` runs from 0.17 s to 1.9 s, and the default is 0.49 s. Existing
  projects and demo songs have a longer and louder kick. Because it rings, the engine now has a `Panic`.
- **The hi-hat is Plaits' too**, the same one as its `HI-HAT` model's main output. DaisySP's `SetDecay` gives it -1.2
  to 0.5 instead of 0 to 1, and it passes a filter resonance of 3 to 9 where its `Svf` takes 0 to 1. A closed hat fell
  40 dB in 5 ms. Now it takes 40 to 180 ms, and an open hat 0.3 to 1.6 s.

## Names, rename and delete (Milestone 11g, 24 December 2026)

- **`RENAME` and `DELETE` are about the chosen entry of the list, like `OPEN`**, not about what is open. They are
  `SHIFT` + keys 3 and 4, as in `file.png`.
- **The pads type as on an old phone.** A second hit on the same pad within one second gives its next letter. A pad with
  one character adds it again. While the page is open, the pads do nothing else, also with a button held.
- **The sides of the 4D encoder move the cursor**, as they move in lists. Before, they changed the track or the octave unseen.
- **The cursor stands behind the chosen letter**, so `DELETE` removes what is highlighted, and `PLACE` 0 is before the
  first letter. `CASE` changes the chosen letter and those to come.
- **A name is at most 32 characters and has to work on Windows**, so that the card can go to a PC. A name that a project
  or a bundle has is refused, without regard to case.
- **A project and the bundle of the same name are two entries.** Renaming or deleting one leaves the other.
- **A rename has one step that decides it**: renaming the project file, or the folder of a bundle. What goes with it (the
  older saves, the project in a bundle) is copied before and removed after. A failure or a power cut leaves a whole
  project under one of the names. A change of case alone takes two steps, through a name with `.renaming`.
- **Older saves that another project left under the new name are not written over.** The name is refused.
- **`DELETE` of a bundle takes its samples**, and hides the folder first, so that the list never shows half of one. A
  project that was saved from the bundle and plays samples from it loses them.
- **Deleting the open project leaves it in memory.** It counts as not saved, so `OPEN` and `NEW` ask, and `SAVE` makes a
  new file.

## First notes from UI testing (24 December 2026)

- **A new tempo counts from where the music is.** The sequencer counted samples since the first step and compared them
  with the step number at the new tempo. Slowing down from 124 to 100 BPM after 30 s was silent for 7 s, and speeding up
  played all missed steps at once. Now the count is converted when the tempo changes.
- **`<` and `>` are the octave where there is no page to turn.** With patterns of 16 steps they did nothing, and the
  octave was only on `SHIFT` and the sides of the 4D encoder. `SHIFT` still makes them the octave everywhere.
- **The title bar shows the engine and the octave**, the engine next to the track number on every page. The project
  list and `VERSIONS` have neither: they are not about a track.
- **In a list, the sides of the 4D encoder move in it.** Up and down go through the browser, the projects, their
  versions and the files of `SAMPLER`. Left and right change the type of file in the browser, and jump by a screen in the projects. Before, they
  changed the track or the octave unseen.
- **`MOD` adds vibrato in its upper half.** It only opened the filter, which is open already in most sounds, so nothing
  was heard. The lower half now closes it completely. `DAISY DRUM` has no pitch bend, so no vibrato either.
- **`LOCK` covers every knob**, also those of `MIX / FX` and the macros, and the screen shows that it is on. A track with
  another engine than before keeps it, and the locked knobs of the old one wait there.
- **A tap on knob 1 opens the project it has chosen**, like `OPEN`, and also asks about unsaved changes. A tap is a touch of
  less than 0.3 s that hardly turns the knob. A mouse that only passes over a knob sends another value than a touch.

## Tracks that follow the key (BRAIN, Milestone 3b)

Decided overnight on 25 December 2026, approved by the owner the same day.

- **`BRAIN` is one switch, and it is off** in new projects and in those that exist. `FOLLOW` was on for all tracks in many of
  them without doing anything, so it could not start to change notes by itself. It chooses the tracks once `BRAIN` is on.
- **The patterns keep their notes.** What is heard is worked out when a step plays: the nearest note of the scale, then
  moved to the chord that leads. Turned off, everything is as it was written.
- **Notes move by steps of the scale, and at most half an octave.** The lower chords go up and the upper ones down, so a
  bass line does not jump away from its register.
- **Drums and sliced samples never follow**, because their notes choose a sound. The `FOLLOW` knob says `DRUMS` there.
- **Chords, `ROOT` and `SCALE` change where `CHANGE AT` says**, like patterns and scenes, and exactly on the step. A note
  that already sounds keeps its pitch.
- **`LEAD` is a key on the pad mode page**, and only there the pads choose chords instead of playing. The page names them
  and shows which one waits, which no other page does.
- **The chord is not saved.** It is played, like a mute that is not stored in a scene. A project opens on the first one.
- **What is played by hand, and `NOTE REPEAT`, does not follow.** `KEYBOARD` and `CHORDS` are in the key already.

## Arpeggio and strum (Milestone 3b)

Decided overnight on 25 December 2026, approved by the owner the same day.

- **The arpeggio is part of `NOTE REPEAT`**, with its rate and note length. One clock and one place to look, and the
  pads work in any mode: single notes, `KEYBOARD` and `CHORDS`.
- **`NOTE REPEAT` repeats every held pad**, up to 8 notes. Before, a second pad silenced the first one.
- **While the sequencer plays, the arpeggio stands on its grid**, so the first note can be a moment later than the pad.
  Stopped, it starts with the pad.
- **`SHIFT` + `NOTE REPEAT` switches it**, and its page opens with it.
- **`HOLD` and the octaves are saved, being switched on is not**, like `NOTE REPEAT` itself. A project never opens playing.
- **Strum only for chords by hand**, 0 to 80 ms between two notes. The first note is not delayed. Steps hold one note.
- **`REC` records the pads that start an arpeggio, not its notes.** Writing those into steps is an idea for later.

## Recording samples (Milestone 4)

Decided overnight on 25 December 2026, approved by the owner the same day.

- **Three sources: line input, output, one track.** The last two need no hardware and turn eight tracks into one. The output is
  recorded after the limiter, as it is heard, the track after its filter and before the mixer.
- **30 seconds of stereo at most, held in the sample pool** (11.5 MB). It is taken when the page opens and given back when it
  closes, so there may be less room. The page shows how much there is.
- **Recording goes on under other pages**, so pads and patterns can be played meanwhile. The light of `SAMPLING` is red then.
- **`REC` on the page is the take**, not the recording of notes. Only there.
- **A take with a length starts on a bar if asked to, and always ends on the exact sample**, so it loops.
- **Files are `TAKES/take_001.wav` and up, 16 bit, never overwriting one.** The loader thread writes them, and the track then
  reads the file like any other. So a project with a take is saved and bundled like all others.
- **The input is open only while the page is, or during a take.** It costs USB bandwidth, next to the screens.
- **What comes in is not heard through the groovebox.** Listening would add at least 5 ms, and the MK3 may have its own way.
- **`KEEP`, `DISCARD` and `DONE` are above the right screen**, and the first two are dark without a take.

## Tricks of steps, and more ways to mix patterns

Decided overnight on 25 December 2026, approved by the owner the same day.

- **One trick per step, on knob 7 of the Step page.** `OCTAVE`, `ANY NOTE` and `LOUDNESS` change the note each time it plays.
  `SKIP NEXT`, `TO START` and `TURN BACK` change where the track goes on.
- **A track that skipped is back in time when its pattern starts again.** Otherwise it would drift away from the others for
  good, and nothing on the panel could bring it back.
- **A trick only happens when the step plays**, so chance and `PLAYS` apply to it. `ANY NOTE` uses `ROOT` and `SCALE`.
- **`REC` and `AUTO` write to the step that the clock is at**, not the one a moved track plays. Recording into a track with
  moving tricks would otherwise jump about.
- **Knob 8 of the Pattern page is `MIX BY`** and replaces the display of cutoff locks there. `NOTES` is what `MIX` did before.
  `STEPS` and `BARS` take turns, `MERGE` fills the gaps, `EITHER` keeps what only one of the two has. It is not saved.

## The second page of pad effects

Decided overnight on 25 December 2026, approved by the owner the same day.

- **`<` and `>` change the page while `PERFORM` is active.** The first page is as it was, because hands know it by now. A pad
  ends what it started, also after a change of page.
- **Lower two rows for the drums, upper two for the rest, with the same eight effects in the same places.** What counts as
  drums is found out as for `DRUM BREAK`, when the pad is hit.
- **Tape stop and reverse are only on this page.** Both rows together do it to everything.
- **They work on the dry sound**, before Clouds and the delay. Their tails ring on through a cut, which is wanted.
- **The strip:** tape stop takes 0.15 to 1.5 s. Reverse, gate and repeat get shorter or shallower with less.
- **Cost:** the tracks are mixed in two groups now, each with its own memory of one second (384 KB). At rest that is two copies
  per block. The effects themselves cost about what those of the first page do. To be measured on the board: the 69 %
  of 5c with seven pads held, now with pads of both pages.

## The effect lane

Decided overnight on 25 December 2026, approved by the owner the same day.

- **One lane for the whole project**, not per pattern or scene: these effects are about the mix. It repeats after its own
  length, which is that of the longest pattern that plays when the first effect is recorded, up to 64 steps.
- **`REC` records it**, together with `PERFORM`. `AUTO` stays about knobs.
- **Whole steps.** The start goes to the nearest step, and a step counts as held if the pad is still down in its middle.
- **Recording only adds.** `ERASE` + pad, while `PERFORM` is active, removes one effect from the whole lane. `UNDO` does not
  reach it, because its history is per track.
- **The pads come first:** while one is held, the strip sets the amount, and else the recorded one counts.
- **`SOLO`, `DELAY`, `CLOUDS` and the drum half keep the tracks they were recorded with.**
- **An older program does not know the lane.** It loads the project without it and will not save over it.

## Missing files (Milestone 11h, 24 December 2026)

- **The page is for every file of a project that is not loaded, or is not the same one.** A file that is there but
  damaged or too big for the RAM counts too, and says `cannot be loaded`. DX7 banks cannot be
  missing, because a project keeps the bytes of its voices.
- **It opens by itself once, when all files have been read**, and only over what was there when the project arrived. If
  another view or page was opened in the meantime, only the groups blink. The last song at the start is no different.
- **A tap on the second knob of the `FILE` page leads back**, and the knob says `TAP: MISSING` while there is something.
  All keys of that page are taken. It brings back skipped files too, and their groups blink again, because they are
  still missing: a skip changes nothing.
- **One row for each file, not for each track.** Tracks that asked for the same file (path, size and checksum) are
  settled by one choice. Each keeps its knobs, slices and `MONO`, and can be given another file later.
- **The choice is stored like a file loaded by hand**, with its path, size and checksum, so the project counts as
  changed. Taking the file that is already loaded in place of the old one is how to accept a replaced file.
- **`SKIP` changes nothing in the project.** `sources_` in `App` holds what a project asks for, loaded or not, and a
  save writes that.
- **Similar names are words in common** (`src/app/SimilarNames.cpp`). Folders, extension, case, separators and word order
  do not count, and numbers only sort. More than half of the letters of the wanted words must be found, or the other name
  must have nothing but wanted words. At most 5 are offered, of the same type: first
  those of exactly the old size, then the more similar name, then the nearer size. The list is the one the loader
  already has, so bundles are not searched.
- **`HEAR IT` is the same switch as `PREVIEW` in the browser**, with the same level. The sound starts when the choice is
  changed, not when the page opens, and stops when the page closes.
- **The selected track follows the file**, so that the pads play it and the title shows its number.
- **A copied sound takes its missing file along**, and whether it was skipped. `DUPLICATE`, `ERASE`, `MUTE` and `SOLO`
  held lie over the page as over any other.

## Shift page (Milestone 11m, 25 December 2026)

- **It is only a picture.** Every `SHIFT` function works at once, and `SHIFT` still combines with every button.
- **The first use puts it away until `SHIFT` is pressed again**, before or after it has shown. So it never comes over
  what was just opened or changed, and the result of an undo or a nudge is seen. A hand that only touches a knob is no
  use. `SHIFT` pressed while another button or a pad is down does not bring it.
- **One table says what `SHIFT` + button does** (`src/ui/ShiftButtons.cpp`), as `ShiftPads` does for the pads. The page
  and the lights both ask it, so `TestLights` checks the page as well. The four keys above the right screen keep their
  own table and show their `SHIFT` actions as before.
- **The page covers the pictures only.** The knobs stay, because they can be turned. In `SEQ`, the third and fourth are
  `PLAYS` and `REPEATS` while `SHIFT` is held, which they were before without saying so.
- **Only buttons and pads with a function of their own are listed**, not the printed words that are not made yet, such
  as the click or the count-in. The 4D push has no light and does something else on each page, so only what it does on
  the open one is listed.
- **With the pad effects on the pads there is no page**, because the right screen shows the effects. On the Name page
  all pads are dim, as their lights are off.

## Sound page (Milestone 10b and 10c): decided overnight, approved by the owner

25 December 2026. `docs/PRESETS.md` has the page. What it left open:

- (Replaced by L4 at the end of this file.) **`PLUG-IN` opens the sound page** and no longer steps through the engines. `ENGINE` above the screen and a push of the
  4D encoder on `SOUND` still do.
- **The `TRACK` knob of the old browser is gone.** The track buttons choose the track, and choosing one brings back what
  was only tried out.
- **The DX7 list shows one bank at a time** below the factory voices, because only the bank of the highlighted voice is
  in RAM. Scrolling past its last voice loads the next one.
- **A sound that is only tried out is not saved.** The project gets the sound that was kept.

## Saved sounds (Milestone 10i): decided overnight, approved by the owner

25 December 2026.

- **All saved sounds are in one file, `SOUNDS/mine.sounds`,** in the format of the factory sounds. One write keeps it
  whole, and it can be copied to another card or edited on a PC.
- **A saved sound may not have the name of a factory sound of its engine.** A name that is already saved is replaced
  after a second `OK`.
- **`FAVOURITE` is only for factory sounds.** Saved sounds are on `MINE` anyway, and a voice of a `.syx` bank has to be
  saved to be kept.
- **A `mine.sounds` with something this version does not know is not written over.**

## Pattern files and export (Milestone 8e): decided overnight, approved by the owner

25 December 2026.

- **`BUNDLE` moved one step down,** into a new `EXPORT` page with `MIDI` and `STEMS`, because the keys of the `FILE` page
  were all taken.
- **No list to load patterns from:** `LOAD FILE` steps through them, which needed no new page.
- **Stems are rendered on the device,** by a second `AudioCore` on a thread of its own with the loader's low priority.
  It is written to the card while it renders, so a long song needs no more RAM than a short one.

## Sound library (Milestone 12)

26 December 2026. The owner asked for world-class sounds for every engine, found by kind and by engine, for drum kits that
are not five sounds in many copies, and allowed GPL code. The rest was decided while building and waits for him.

- **The program becomes GPL-3.0-only, its own files stay MIT.** The 808 is derived from Melodee, the 909 from 9W9, and both
  are GPL-3.0-only. All of that is in `src/engine/gpl`, so the step can be taken back by leaving out one folder and `KIT`.
- **The hats and cymbals of the 909 are computed.** ER-99, 9W9 and LOOM-8 play recordings of a real machine there. Nobody
  could say who owns them.
- **No banks of Yamaha, Casio or Sequential,** although Melodee ships some: there is no licence for them.
- **`KIT` replaces `DAISY DRUM`,** which one kick, one snare and one hat could not make forty kits of. The old engine stays
  for songs that use it.
- **A patch instead of more knobs.** Eight knobs and a second page are what a hand can use while playing. The other 128 bytes
  are the business of whoever designs a sound.
- **`DAISY VA` and `PLAITS` without a patch sound exactly as before,** so no song changes.
- **The kits are balanced by ear-weighted loudness** (ITU-R BS.1770, loudest 100 ms). Set by peak level, some hats were 30 dB
  behind the kick.
- **A sound can bring a file,** which is how `SF2` and `SAMPLER` get theirs. The card is asked first (`SAMPLES/FACTORY`), then
  the flash, so the box plays without a card, and better versions can go on the card under the same name (the owner's
  question, 26 December 2026).
- **One small SoundFont for each instrument,** mono, 70 KB to 1 MB. A track keeps its whole file in RAM, and all tracks
  share 28 MB. The two sides of a wide one are the same recording, detuned.
- **The recordings are VSCO 2 CE (CC0) and FluidR3 (MIT).** The loops are played by this project's engines, so nobody else
  has a claim on them.
- **Kinds first, engine second.** Sixteen kinds, as the controller has sixteen pads. The tabs scroll, because 21 names do
  not fit.
- **The 24 bare models of `PLAITS` are no longer in the list.** The `MODEL` knob has them, and `START` has a plain sound.
- **Together with the workflow plan:** the page of the engines, the bar in `SOUND` and knob 8 of the pad page have the same
  order, `KIT`, `POLY`, `ANALOG`, `PLAITS`, `DX7`, `SF2`, `SAMPLER` (`kEngineOrder`). `DRUM` shows only on a track that has
  it. A new step of a kit is its kick until a pad was hit.
- **What is highlighted is what one hears** (the owner, 27 December 2026). Changing `KIND` or `ENGINE` used to change nothing
  on the track, so the first sound of a list was heard only after turning away and back. Now everything that moves the
  highlight tries out the new sound. A sound that the track has already keeps the knobs that were turned. Only opening
  the page still changes nothing, or a sound made by hand would be gone before `SAVE MINE` could save it.
- **All tracks share a limit for notes** (`AudioCore::LimitNotes`, the owner's yes on 26 December 2026). One track may play
  eight notes of `POLY`, but chords with a long release pile up on several tracks, and then the sound card runs dry. Each
  engine says what its notes cost. Above 45 % of the audio time the quietest `POLY` notes that fade out already end within
  20 ms, on whatever track they are. Held notes never end, so very many of them can still be too much. The cost is an
  estimate from the board test and not a clock, so a song always sounds the same. Corner Suite would take 57 % on average
  and takes 42 % with it. Its loudness changes by 0.01 dB, and 95 % of all tenths of a second stay within 2.5 dB.

## Traps (L1 of the workflow plan, 25 December 2026)

The presses in `WORKFLOWS.md` that left one somewhere else than expected. The owner approved the list with the plan.

- **Each engine keeps its own cutoff, resonance and decay**, like its other knobs (`GoesWithEngine`). A track that goes to
  `DRUM` starts at 10.2 kHz and not with the filter of the bass before it. Level, pan, sends and macros stay with the
  track. So `RESTORE` of `LOCK` no longer moves the filter of another engine: the locked one waits for its own engine.
- **`SHIFT` + `FILE` saves and stays.** The title of the left screen says `Saving` and then the name, in green, for 2.5
  seconds. The File page opens only if saving failed, because it says why. A sound that is only being tried stays on the
  track, and is not saved.
- **`Notice` in `UiState` is for such short messages**: something was done, and no page of its own says so. It takes the
  place of the detail in the left title, and of the chips. There is one at a time, and the pages about projects do not show it.
- **A button closes the page that it opened.** `NOTE REPEAT` off closes `TEMPO & LEVEL`, but not if `TEMPO`, `SWING` or
  `VOLUME` opened it. `SELECT` closes the Song page and no longer switches the song.
- **A chip `SONG` in the title** says that the scenes follow each other. Before, only the light of `SELECT` did.
- **A push of the 4D encoder does nothing in `MIX / FX`**, also with `SHIFT`. Turning it only looks through the effect
  pages. `MUTE` and `SOLO` have buttons of their own.
- **`DONE` on the Sampling page goes to the last take** that was kept since the page was opened: its track, the view
  `SAMPLER`, and the slices on the pads if there are any. `SAMPLING` closes the page and changes nothing.
- **Keys write a step only where one was chosen on purpose**: with `EVENTS` or a held step, in any view. These are the piano keys of the simulator and a MIDI keyboard on the web page. Playing along in `SEQ` changed the
  chosen step before. They are still not recorded while the pattern plays. Notes over the USB MIDI port of the board never
  wrote steps, and still do not.
- **`COPY` of a scene says `shares its patterns with scene 1`** for 6 seconds. L6 will give a scene its own patterns.
- **`NEW` chooses track 1.** It still leaves the File page open, until L7 has a page for it.

## New steps take the last note (L2 of the workflow plan, 25 December 2026)

Every new step was a kick, or `C3`. The owner approved that it takes the note that was played last, on all tracks.

- **Each track has its own**, from its pads and the keys of the simulator and the web page. Of a chord it is the first
  note, as with `REC`. Before anything was played, a new step keeps what it held, as before. A new or another project
  starts afresh, and nothing of this is saved. Notes over the USB MIDI port of the board do not count: they go straight
  to the audio thread.
- **The title of `SEQ` says it**: `new steps: SNARE` on an empty step. On a step that is on, its own note comes first,
  and the new one only if it is another.
- **A step that was removed is a new step too.** `Undo` brings its old note back.
- **On the Step page an empty step shows the note it would get.** Turning `NOTE` there chooses it, also for the next ones.
  On a step that is on, `NOTE` corrects this step and nothing else.
- **`EUCLID`, `ROTATE` and `VARIATION` do the same for the steps they add.** What was there keeps its notes. Turning
  `EUCLID` up and back gives the old pattern again, as long as nothing else was played or changed in between.
- **A drum is no note, and a note is no drum.** After changing between `KIT` or `DRUM` and another engine, the last note
  does not count until something is played, or the engine comes back.

## Keys per view, and undo for sounds (L3 of the workflow plan, 26 December 2026)

- **Each view has keys of its own**, in `Actions.cpp`. `PLAY` and `MUTE` have larger buttons nearer to the hand. Only pages
  without actions (tempo, macros, arpeggio) still have `PLAY`, `ENGINE` and `MUTE`.
- **`UNDO` is about what the view shows**: the sound in `SOUND` and `SAMPLER`, the pattern in `SEQ`. One history for both
  would take back notes that cannot be seen. `SHIFT` + pad 1 is the pattern everywhere, as before.
- **`REDO` is `SHIFT` + `UNDO`** where there is no key left for it.
- **A step is** an engine, a sound that was taken, a file, a copied sound, `RESTORE` of `LOCK`, or the turn of one knob.
  Each track keeps its last 16. `App::KeepSounds` compares after each event, like `KeepHistory`, so nothing that changes a
  sound has to know about it. A sound that is only tried is no step, and neither is what a macro moves.
- **Files are kept by name and loaded again.** Holding them would fill the 28 MB of sample RAM. The track is silent until
  the file is there, and a file that was deleted meanwhile is missing.
- **`FX SEND` is undone too**, since its knob is on the page. Level, pan and send B are not: `MIX / FX` has no `UNDO`.
- **Copying a sound still asks**, because its `UNDO` is on the other track.
- **`CHANNEL` changes nothing**, however often it is pressed. The key `MORE KNOBS` shows the other
  knobs of `KIT`, `POLY`, `ANALOG` and `PLAITS`.
- **The keys of `MIX / FX` replace the row of page names.** `CLOUDS` again shows its other four knobs. The 4D encoder still
  turns through the pages.

## The engine popup (L4 of the workflow plan, 26 December 2026)

- **Holding the 4D encoder for 0.35 s borrows the page of the engines**, over the four views and the pad page. Letting go
  takes the engine. `ENGINE` and `PLUG-IN` open the same page to stay, and a push takes. On other pages the encoder has a
  job of its own, and a push there still works at once.
- **Over a view, a short push works when the encoder comes up.** Going down, nobody knows yet whether it will be held. A
  turn during those 0.35 s is dropped, because a push slips easily and would then change the engine.
- **The marked engine is on the track at once**, with the knobs it had before or its own. The whole visit is one step for
  `UNDO`, and a project saved meanwhile has the old engine.
- **Any other button puts the old engine back and then does its own job.** `PLAY`, `STOP`, `RESTART`, `TAP`, **<** and
  **>** do not, so that an engine can be heard in the pattern and in another octave. That differs from the plan, which
  said any button.
- **The pads always play there**, also while they are steps.
- **`SAMPLER` and `SF2` without a file** keep the old sound while marked, and taking them opens their sounds, which bring
  a file. (It opened the list of files until the sound library came.)
- **A short push on `SOUND` opens the sounds.** Nothing steps through the engines blindly any more, except knob 8 of the
  pad page, which shows the name while it turns.
- **The controllers report when the encoder is let go**: the MK3, the web page and `Enter` in the simulator.
- **Open until somebody tries it on the MK3:** whether 0.35 s is right, and whether the encoder turns well while pushed.

## Listening to projects (26 December 2026)

Asked for by the owner, so that a hand on the 4D encoder is enough to go through the songs.

- **A push that is held for 0.35 s opens the highlighted project and plays it from the top**, once its samples are there.
  The time is the one of the engine popup. A short push opens it as before and does not start anything.
- **While something plays, turning to another project opens and plays that one**, after 0.4 s of rest. Turning past ten
  projects does not read ten projects.
- **Turning never drops work that is not saved.** The open song then plays on, and the title says `Yours is not saved, so
  it plays on.` A held push asks first, as opening always did.
- **What was opened by listening stays open** when the page is closed. Going back to the song from before would need a
  second song in RAM, and the sound page, where leaving without `USE IT` goes back, only has to keep one sound.
- **The page for missing files does not come up by itself while listening.** It would end the tour. The number of missing
  files is shown as before.
- The code is in `src/app/ProjectAudition.cpp`.

## Settings with the 4D encoder (26 December 2026)

- **A push takes the first setting of the page, turning changes it, and the next push goes to the next setting.** After the
  last one, turning chooses pages again. The chosen setting is highlighted and the title says what to do.
- **One click is 5, or 1 with `SHIFT`**, and one entry in a list. The knobs work as before.

## The sample on the `SOUND` view, and `FULL` (26 December 2026)

- **With `SAMPLER` on the track, the left picture of `SOUND` is the sample with its slices**, not the output of the
  groovebox. `START`, `END` and `SLICES` are right below it, and one sees what they do.
- **`START` and `END` are about all slices.** They mark a range, and `SLICES` divides it evenly. The titles say so while
  one of the knobs is touched, and the slice of a pad that is held is brighter. Moving the ends of one slice is not
  possible. Projects would have to store positions for that.
- **`DECAY` fully up says `FULL` where nothing can be held.** At `HOLD`, only the envelope of the track holds. A sample, a
  drum, many DX7 voices and many instruments of a SoundFont end by themselves, which looked like a fault. `EndsByItself` in
  `Params.cpp` decides it for each engine. In `PLAITS`, 8 of the 42 factory sounds are struck or plucked and end too, but
  still say `HOLD`, because the others hold.

## `SHIFT` + pad on every page (27 December 2026)

- **The pads are about what the screens show**: the step on the Step page, the scene on the Song page (copy and clear),
  the pattern elsewhere. The Shift page says which of them. Before, `Clear` on the Step page emptied the whole pattern.
- **They are off where no music is shown**: sounds, projects, versions, export, settings and sampling. An edit would not be
  seen there. Letters stay letters on the Name page.
- **While `SHIFT` is held, a bright pad does something now, and a dim one has nothing to do here now**, such as `Paste`
  before a copy. A dark one has no function on this page.
- **Pads 3 and 4 (Step Undo, Step Redo) take back one recorded note at a time.** Pad 1 takes back the whole recording. Any
  other change to the pattern ends the list of notes, because its places would no longer fit.
- **On the Step page, a step that is nudged changes places with the one beside it**, and the page goes along. Not while its
  pad is held, because that pad is its place.
- **Pads 5 and 6 (Quantize)** set `TIGHT`, see "Notes off the grid". They are dark while all notes of the pattern are on their steps.

## The log and the marks (27 December 2026)

- **For matching a remark of the owner with what was on the screens.** `docs/USE_LOG.md` says how to use and read them.
- **`SHIFT` + `SETTINGS` marks a moment.** The button has no printed word for `SHIFT`, it is far from everything that is
  played, and both hands are free enough for it. It changes nothing else, not even a question that waits for an answer.
- **The log is in RAM, the marks are on the card.** A log on the card would wear it, and a mark that is gone after switching
  off would be of no use the next morning.
- **A mark has the pictures as pixels**, not the state. A state would need the same version of the program to show it.

## LEARN (L10 of the workflow plan, 27 December 2026)

- **A step is a result, not a script.** It looks at the state of the program, so it does not matter how one got there and
  what else was pressed. If something is missing first (the track, the page, a mode that gives the knobs another meaning),
  that is what blinks. If the song of the lesson cannot be used any more, `START OVER` blinks. `app_test "lessons in a mess"`
  presses all kinds of things between the steps and then does only what blinks. Every dead end that it found is a rule now.
- **The lessons are about what people do, not about the pages**: play a song, make a beat, choose a sound, play in key, fix a
  mistake, shape the sound, make it move, a second pattern, from loop to song, mix and save. Two to five minutes each, in
  any order. Each begins with its own song that has just what it needs, such as two wrong notes in lesson 5.
- **The texts are in C++ (`src/app/Lessons.cpp`), not taken from `tools/manual_lessons.py`** as the plan said. The lessons of
  the manual are longer, name pictures, and check the program from outside with Python. Here every step needs a condition
  on the state, and a text of two lines. `ui_test` checks that every word fits, `app_test` that every lesson can be done.
- **The song of the user waits in RAM.** It comes back with the page closed, with its view, track and knobs. The copy of
  unsaved work and "continue with the last project" are about that song all the time, so a power cut during a lesson loses
  nothing. Its undo history is lost, because a lesson uses the same one.
- **A lesson cannot touch the files of the user.** New, rename, delete, versions and (but for lesson 1) open do nothing
  there. `SAVE` always makes a new file.
- **`SELECT` shows the keys of the lesson** (`SHOW ME`, `SKIP`, `START OVER`, `END LESSON`), over those of the page. Fixed keys
  would hide `UNDO`, `CLEAR`, `STORE NOW` and others that the lessons teach. `SHIFT` + `SELECT` opens the page, and ends a lesson.
- **The card lies over the lower part of the picture**, on the right screen, so knobs, keys and title stay as they are without a
  lesson. It is on the left screen while the right one says what the pads are (copy, erase, `PERFORM`, pad mode), and in a
  step about knobs 5 to 8, whose picture is the one to watch.
- **What comes next blinks in white, faster than the beat.** Everything that has a light uses its light. A knob has none, so its
  name blinks above it, and the small controller on the card shows where it is.
- **The movement of `AUTO` has to be heard, so the lesson looks at how far it goes** (29 December 2026). It counted only the
  steps, and passed when the owner had turned `CUTOFF` up slowly for 12 seconds. But each bar writes over the one before, so
  every step ended up at 16 kHz. Now `CUTOFF` has to be at 0.3 or lower and at 0.6 or higher within the bar, also when
  `AUTO` goes off, because a finger that rests on the knob goes on writing. Measured on the bass of the lesson: from 0.8 up
  the part above 1 kHz changes by less than 0.5 dB, and from 0.2 to 0.9 by 15 dB.
- **It opens by itself once**, at the first start without a project of one's own. `lessons_done` and `learn_shown` are in the
  settings file. `DEFAULTS` keeps them.

## The 4D encoder on `SOUND` (F1 of the feedback plan, 29 December 2026)

The owner played the version of that day and marked two things on `SOUND`.

- **Turning opens the sounds, with the next one marked and heard.** It was a second knob 1 before. A push takes the sound,
  and closing the page brings the old one back, so nothing is lost by turning. If the track has no sound with a name, the
  first click marks and plays the first one of the list.
- **Left and right stay the track, and the right screen shows it.** The row of engines looks as if it were what they move
  through. So for 2 seconds (`kTracksShown`) the right screen has the picture of `SEQ`: all tracks, with the chosen one marked,
  and its circle. The title and the picture are those of `SEQ`, the four knobs are still those of the sound.
- The filter comes back at once when knobs 5 to 8 are touched or a key above that screen is pressed: both are about it.
- On a page that has nothing to turn, such as `PATTERN`, the 4D encoder does nothing. It used to change the view under it,
  unseen, and here it would have replaced the page by the sounds.
- Only on `SOUND` with no page open. `SEQ` shows the tracks anyway, and **A** to **H** say themselves which track they are.

## Locks hold for all `REPEATS` of a step (task 1 of the FEEL plan, 30 December 2026)

A lock held only for the first hit of a step: the next one was sent without the locks, and a note without locks puts every
knob back. With `LEVEL` locked to 0 and two repeats, the second hit played at full level.

- **The hits of a step are one note.** A repeat is marked as such (`Trigger::again`) and leaves the locks alone. It does not
  set them again either, so a knob that is turned between two hits counts for the next one.
- The owner agreed that this changes songs: 229 steps in 14 of the 20 demo songs have both, and so may songs of his own.

## A choice closes its page (F2 of the feedback plan, L8 of the workflow plan, 29 December 2026)

The owner took a sound, the page stayed, and he had to look for the way out. **A page that is there for one choice closes
when it is made. A page with knobs to set stays.**

- **Sounds:** the push and `USE IT` take and close. On `FILES` the page waits until the file is on the track. If it cannot be
  read, the page stays and says why. While the bank of a voice is still being read, nothing has been taken, so it stays.
- **Files:** `OPEN`, `NEW` and a short push close. **A held push listens and stays**, so the page waits for the encoder to be
  let go, also when the project was there before. Turning on while it is read means still looking, and stays. So does an
  error, and a project of a newer version, because the page says what was left out.
- **Versions** closes together with `FILE`: the old save is the song that is open now.
- The page for missing files still opens after that, over the view.
- `DONE` on the page of the sounds stays, for leaving without a choice.
- **Pattern** also has one choice. It closes after a pad, unless `PATTERN` is held (next section): otherwise one could no
  longer go back and forth between patterns while playing.

## Tap and hold (F3 of the feedback plan, L5 of the workflow plan, 30 December 2026)

The owner had to press `PAD MODE` and `STEP` too often for one beat. What was tapped stays. What was held is only borrowed.

- **`PAD MODE`, `KEYBOARD`, `CHORDS`** change the pads at once, and the title says so for 2 seconds. Their page comes when the
  button stays down for 0.25 s or a knob is turned, or when the button is pressed while it is bright.
- **`STEP`** again brings the notes back. Held, the pads are steps until it is let go. Then the view and the page from before
  come back too: hit the snare, hold `STEP`, hit 5 and 13.
- **`PATTERN`, `SCENE`, `TEMPO`, `SWING`, `VOLUME`** open their page at once. Used or held for longer than a tap, it is gone when
  the button is let go, and the page from before comes back if it has no question open.
- **A slow press counts as a hold.** So a lesson asks for the hold itself, or says `only briefly`.
- **The last button counts.** If a second one goes down, the first is let go.
- The controller, the web page and the simulator now report that these buttons are let go. `PageHold.cpp` has all of it.

## `DRUM` on the right screen of `SEQ` (F3 of the feedback plan, 30 December 2026)

The owner's idea: use the other screen to choose the drum, so that the pads can stay steps.

- **While the pads are the steps of a kit**, the right screen shows its 16 drums as they lie on the pads, and knob 5 is `DRUM`:
  the drum that new steps get. Each one is heard once. It changes no step, so there is nothing to undo.
- It takes the place of all tracks, the circle and `NOTE LENGTH`. That knob stays on the page of a held step, and all of it
  comes back when the pads are drums again.
- It is the same choice as hitting the drum (`newNote`), so both ways agree and the title says it.

## The song says what it does, and CLEAR can empty everything (30 December 2026)

The owner heard patterns change that he had not touched, four times. Each time the song was on. `docs/MK3_FEEDBACK_PLAN.md`
has the marks.

- **The title says it one bar before, and at the change.** A light alone was there already, and was not enough.
- **`ALL TRACKS` switches the song off.** Otherwise it goes round through empty patterns, and the first new beat disappears
  after four bars.
- **`CLEAR` acts when it is let go.** Holding it opens the question, and a pattern should not be gone before that. On an
  empty pattern a tap asks at once.
- **Steps after `LENGTH` cannot be reached.** They were never heard, but one could write into them without noticing.

## The 4D encoder on `SEQ` (G3 of the feedback plan, 30 December 2026)

- **Up and down choose the track**, because the rows of the right screen are the tracks. Everywhere else they are still
  the octave. Here it stays on `<` and `>`, with `SHIFT` when these turn the pages of a longer pattern.
- **Held, it opens the sounds** instead of the row of engines. The owner asked for the browser there, because the engines
  alone say little about how a track will sound.
- **One hears the step one turns to**, while the song is stopped, with the values that are locked on it. While it plays,
  that would only disturb.
- **The ring shows the note that new steps get.** On drums it still counts the steps that play:
  which drum it is stands at the pads.

## Things one did not see (G4 of the feedback plan, 30 December 2026)

- **`LOAD KNOBS` is called `KNOBS`, with `FROM THE SOUND` or `KEEP MINE`.** `YES` and `NO` did not say what happens to the
  knobs of the track.
- **`NOTE LENGTH` on an empty step says `no note on this step`.** It changed something nobody can hear, and seemed broken.

## `EVENTS` ends with its view (H1 of the feedback plan, 30 December 2026)

- **A button of a view ends `EVENTS`.** It used to stay on, so that one could lock a filter in `SOUND`. The owner changed
  knobs there later and did not know that they were for one step only. This replaces what "`EVENTS` has two parts" says.
- **To lock a knob of another view, hold the pad of the step and turn it there.** If the pads are not steps, hold
  **STEP** first. The held step brings that view back, so its knobs are the ones that are locked.
- **Two things that change the view by themselves end it too**: `MACRO`, when it assigns from `SEQ`, and a recording that is
  kept. Its page is not seen there either.

## Knobs of lists wait for a movement (H2 of the feedback plan, 30 December 2026)

- **A knob that goes through a short list adds up what it is turned**, and goes one entry at a time. The MK3 reports even
  the smallest movement, and `RATE`, `STRIP`, `ROOT`, `SCALE`, `CHORD`, `OCTAVE`, `ENGINE` and the two knobs of `SEQ` with
  `SHIFT` moved with every report. Turning back answers from the start. Switches with two values still act at once.
- **In `MIX / FX` the 4D encoder goes along the tracks**, which lie there side by side. Its left and right are the effect
  pages. That was the other way round, and the owner turned it to reach a track. The keys above the screen choose the
  effect too, so the pages do not need the better place.

## Only the pad that sounds is lit (H4 of the feedback plan, 30 December 2026)

- **An engine with one voice lights the pad of its last note.** With several pads down all of them were lit, although one
  was heard. When that pad is let go, the note still held comes back, and so does its light.
- **With `NOTE REPEAT` all held pads stay lit**, because it plays them in turns.
- **Whether an engine has one voice comes from the engine itself**, through the audio snapshot: `POLY` can be either.

## A tap on `PERFORM` opens the effects of the touch strip (H5 of the feedback plan, 30 December 2026)

- **`PITCH` and `MOD` stay as they are.** The owner wanted to choose an effect for the strip, and `PERFORM` was the free place:
  a tap only switched the strip to the filters of all tracks, which is the first entry of the list now.
- **The strip holds an effect like one more pad.** So `REC` records it in the same lane, and a pad and the strip can hold
  the same effect at once.
- **What is chosen can be tried at once, with the page open.** The place of the finger is the amount.
- **Held, `PERFORM` is as before**: the pads are effects, and the strip is their amount.

## Four notes in a step, and `OVERLAP` (task 2 of the FEEL plan, 30 December 2026)

A step held one note, so a chord was recorded as its last note, and a long note ended with the next step.

- **Up to four notes, each with its own loudness and length.** `SeqStep` still is its first note, because nearly all steps
  have only that one, and up to three more come after it (`NoteAt`). A step has 40 bytes instead of 20, and the
  patterns that go to the audio thread are twice as large. What that costs has to be measured on the board.
- **A chord is edited as one.** `NOTE` moves all its notes, `VELOCITY` and `NOTE LENGTH` change all by the same amount, and
  all of them stop when one is at its limit. So turning back brings the chord back as it was.
- **The tricks roll the dice once for a chord**, which keeps its shape. If one of its notes would leave the range, `OCTAVE`
  moves none.
- **Turning to a step lets one hear all its notes**, until the longest one ends.
- **`OVERLAP` belongs to the pattern.** With it a new note ends only the same note. Without it, it ends all, as before. Empty
  patterns have it, patterns with notes from an older file do not, so no song changes. It has no button yet.
- **An engine with one voice always ends the note before, and plays the last note of a chord**, as it does for held pads.
  `DRUMS` of older songs has one voice per drum and plays them all. It no longer strikes a drum again when another pad is let go.
- **A track holds 16 sounding notes.** After that the oldest one ends.
- **MIDI export** writes all notes of a chord, also for an engine that plays one: the file is for other instruments.
- **The demo songs guard this.** `demo_test` compares a checksum of all notes and locks that the sequencer sends for the 20
  songs, block by block, with those from before the change.

## Notes off the grid, and `TIGHT` (task 3 of the FEEL plan, 30 December 2026)

A note plays at `step + swing + offset x (1 - TIGHT)`. Nothing records an offset yet, that is the next task.

- **A step is decided when its first note is due:** chance, `PLAYS` and `TRICK`. A step without early notes is decided on its
  own moment, as before, so songs without offsets send exactly the same notes (`demo_test`).
- **The notes of a decided step wait in a list per track** and start when the clock reaches them. Their repeats are in the
  same list. Repeats still end when a later step plays.
- **Early notes at the start.** After `PLAY` there is nothing before step 1, so they start on the grid. When the pattern comes
  round, or a switch to another pattern is known in time, they are early. After a switch at the last moment, step 1 of
  the new pattern plays on the grid, and what the old one had started early ends.
- **The locks come with the first note of a step.** A late note of the step before keeps what is set then.
- **An engine with one voice plays the note of a chord that starts last**, whatever `TIGHT` is.
- **`TIGHT` changes only how a pattern plays**, never what is stored. It belongs to the pattern, so undo covers it. Pads 5 and
  6 with `SHIFT` set 100 % and 50 %. The same pad again goes back to 0 %, or only undo would.
- **MIDI export** has the timing that is heard, with `TIGHT`.

## `REC` as played (task 4 of the FEEL plan, 30 December 2026)

The owner pressed `REC`, played, and thought that nothing was saved. All hits had gone to one step.

- **While stopped, `REC` waits for the first pad.** The title says so and the button blinks. The pad starts everything from the
  top, and its note is on step 1, on the grid. `REC` and `PLAY` starts without a note, until the count-in of task 6.
- **A hit belongs to the nearest step**, and the distance is kept. It is counted from what one heard at that moment: the audio
  thread writes its position with the time once per period (`SeqTime`), the input thread notes when the hit came, and the
  buffer and the delay of the limiter are subtracted. The delay of the pads themselves is not known yet and not corrected.
- **A note that was just played by hand does not play again at once.** An early hit is written into a step that is still to come.
  `PatternState::played` names these notes. It travels with the pattern, so there is never one without the other.
- **A fifth note in a step is heard, not recorded**, and the title says `STEP FULL`.
- **The song waits while `REC` is on** (`SONG WAITS`), or the rest of a line would land in the next pattern. Afterwards the scene
  counts its bars from the next bar line. Scenes and patterns chosen by hand still change at their bar. An early hit for
  their first step goes into the new pattern. `UNDO` does not take that one note back, because it belongs to the pattern that
  was not playing yet.
- **`REC` and `EVENTS` switch each other off.** With `EVENTS` the pads choose the note of a step.
- **`REPLACE` empties the steps for one round**, from the first hit on, just before they would play. After that it adds.
  It has no button until task 6.
- **The keys of a computer are not recorded**, also not while stopped, where they used to change the chosen step.

## Count-in, click and the Recording page (30 December 2026)

Task 6 of `docs/FEEL_PLAN.md`.

- **The count is negative time.** The sequencer starts up to 32 steps before the first one. Nothing is due there, so no
  other code has to know about it. `Position()` is negative, `Playing()` is false, and `Running()` is true.
- **When it counts.** Only with `REC` on, while stopped, after `PLAY`. A first pad starts at once, because the pad is the
  start. `RESTART` does not count either: whoever presses it wants the first step now.
- **A hit in the last half step of the count belongs to step 1**, with its offset. An earlier one is heard, and that is all.
  `AUTO` records nothing during the count.
- **The click is added after the limiter and the recorder**, so that no take and no export has it, and the limiter does not
  duck the music for it. It is delayed as much as the limiter delays the music. It follows the master volume. The line
  output has it too, because there is only one.
- **`REC ONLY` is the default.** The count-in is heard also with `CLICK` off: it would be a silent wait.
- **Click, count-in, note length and `ADD`/`REPLACE` belong to the device**, `TIGHT` and `OVERLAP` to the pattern. The
  former are about how somebody works, the latter about how the pattern sounds. `DEFAULTS` on `SETTINGS` leaves them alone.
- **`OVERLAP` shows `1 VOICE`** on engines that have only one. They always cut.
- The Shift page has up to 15 buttons now, and moves its lines closer together if it has to.
