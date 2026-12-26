# Milestone 6b: the auto-boot groovebox image

Status: being built since the night of 25 December 2026, with the recommendations of section 9. The owner has not reviewed
those yet. What is done is marked in section 8, and nothing in it has been tried on the board. Sections 1 to 7 are the
plan as written against `dea9258`.

**Proposal:** an image that boots into `monad-pico` on whatever is on the USB-C port, keeps unsaved work through a
power cut, and has a `SETTINGS` page with a clean shutdown. The MK3 half comes first, because it needs nothing that is
still untried. The test that the computer half waited for (step 0) passed on 25 December.

The owner's decisions on the USB-C port are in "What is on the USB-C port decides the mode" in `DECISIONS.md`. This plan
builds them and does not reopen them.

## 1. What there is now

| Item | State | Source |
|---|---|---|
| Image | Boots Linux only. It contains `boardtest`, not `monad-pico` | `image/build_image.sh`, `.github/workflows/image.yml` |
| Start script | `image/overlay/etc/init.d/S99picosynth`, at first MK3 only (see below) | |
| USB mode in the image | `host` by default, `otg` or `peripheral` by option. The owner's board ran `host` on 25 December | `build_image.sh` |
| `--auto` | Chooses MK3 or web page once, at the start | `src/hal/linux/main.cpp` |
| MK3 unplugged | Screens, lights and sound come back by themselves | `Mk3Usb::Reconnect`, `AudioFallback`, PR #62 |
| Unsaved work | Lost when the program stops. `App::Stop` writes only a save that was already asked for | `SampleLoader::Stop` |
| No microSD card | `S45sdcard` makes `/mnt/sd` anyway, and nothing checks for a mount. So a save would go to the NAND | Read from the code, not tried |
| `SETTINGS` button | Not decoded. There is no `Button` value for it | `Mk3Protocol.cpp`, `Events.h` |
| MIDI | None on the device. Only the web page passes a keyboard on, and browsers allow that on `localhost` and HTTPS only | `README.md` |
| `Origin` check | None. The web server listens on every interface, and the program runs as root | `WebMk3.cpp` |
| Version number | None in the program | |
| Kernel | NCM, UAC2, MIDI and FunctionFS gadgets and exFAT are already on in the SDK's defconfig | `luckfox_rv1106_linux_defconfig` at `824b817f` |
| USB gadget | The SDK's `S50usbdevice`: RNDIS and ADB, product name `rk3xxx`. `S55uac2` adds the sound card | SDK, `image/overlay` |

Partitions, and what `df` showed on the board (25 December):

| Partition | Size | Usable and used |
|---|---|---|
| `boot` and below | 5 MB | |
| `oem` | 30 MB | Empty |
| `userdata` | 6 MB | Under 1 MB usable (UBIFS overhead) |
| `rootfs` | 85 MB | 71.6 MB, 25.8 MB used, 9.8 MB of that is test files in `/root` |

`monad-pico` is 2.9 MB, `demos/` is 11 MB, `presets/samples` is 24 MB.

### The start script

An earlier session wrote `S99picosynth` on 24 December and installed it on the owner's board. What is known about it:

- It was run on a PC under BusyBox `sh` with a stand-in program: it restarted a failing one, `stop` waited for it to
  close, and the off switch worked.
- On the board, `start` with the program already running did not start a second one. The file in this PR has the same
  checksum as the one installed then.
- On 25 December the board, 3 minutes after a boot, ran it as PID 256 with `/root/monad-pico --mk3` as PID 258. That
  looks like a start by `init`. **Nobody watched a power cycle, and it has not been tested over one.** A restart after a
  crash has not been tried on the board either.

## 2. Boot, restart and working on the board

`S99picosynth` stays the one place that starts the program.

- It runs `/root/monad-pico` if there is one, else `/usr/local/bin/monad-pico` from the image.
- Exit status 0 means stop and anything else restarts after 2 s. 6b-4 adds status 3 for power off (section 4).
- **`boardtest`:** `/etc/init.d/S99picosynth stop`, or `touch /userdata/no_autostart` to stay off over restarts. It
  sends `SIGTERM` only and waits, so no screen transfer is cut short. `boardtest mk3` and `role` need it stopped.
- **A new binary:** `stop`, copy to `/root/monad-pico`, `start`. By `scp` once the port can be a device, over the serial
  bridge until then (`HARDWARE.md`, about 3 minutes).
- **A crash in a screen transfer locks the MK3's screens.** A restart cannot help. Only a power cycle can.
- To fix in 6b-1: the script keeps one old log, so after two failed restarts the log of the first failure is gone. Keep
  the first failure instead. `/tmp` does not survive a power cycle.
- A program that hangs is not restarted. A watchdog is left out until a hang is seen.
- **U-Boot can stop at its prompt at power-up** (`HARDWARE.md`, seen once). The script never runs then. 6b-1 builds
  U-Boot so that serial input cannot stop the boot. `BOOT` with `RKDevTool` still recovers the board.

## 3. What is on the USB-C port

The script decides the role **before** it starts the program. So `App` never has to change its controller while running,
and `--auto` does not have to change either.

1. `echo host > /sys/devices/platform/ff3e0000.usb2-phy/otg_mode`. If `17cc:1600` appears within 5 s: start with
   `--mk3`, and stay host until power off.
2. Else `peripheral`, bind the gadget, and wait 10 s for `/sys/class/udc/*/state` to say `configured`. If it does:
   start with `--web --port 80`, and stay a device until power off.
3. Else start over.

Both waits are guesses, to be measured. The image is built with `--usb-mode otg`.

Our own gadget script replaces `S50usbdevice`: NCM, UAC2, MIDI and ADB, named `picosynth`. `udhcpd` hands out an
address on `usb0` without gateway or DNS server. `dropbear` stays. `172.32.0.93` stays.

Not verified, and each can change the design:

- Whether NCM, UAC2, MIDI and ADB fit the controller's endpoints, and whether Windows 11, macOS and Linux accept the mix.
  Windows 11 may need extra descriptors for NCM.
- **What the sound card does while the computer records nothing.** The audio callback is the sequencer's clock. If the
  writes to the gadget stall, the song would stop. 6b-7 has an answer to that, to be tried on the board.

## 4. `SETTINGS` and shutdown

`settings.png` and `system.png` in `docs/design/subscreens/` are the drawings. Rules as in `UI_PLAN.md`.

`App` stays portable: a new interface in `src/hal` (say `System`) gives it status and takes commands. Linux implements
it, the simulator and the tests use a stand-in.

| Page | Shows | Changes |
|---|---|---|
| Audio | Load, dropouts, delay, free memory, `TEST TONE` | Buffer: 2, 3 or 4 periods of 128 frames. The card is reopened from the main thread |
| MIDI | Which port is there | Channel of track 1. Tracks 2 to 8 follow (6b-9) |
| Screens and lights | | Screen backlight, feature reports `0xF8` and `0xF9` |
| Pads and knobs | The curve | Pad sensitivity, fixed velocity |
| Card and memory | Card space, sample pool | |
| About | Version, commit, image or `/root` copy | |

- **No `OUTPUT` and `PHONES` knobs** from the drawing: there is one sound card per mode, and the headphones get the mix.
- **No `BGR565` and `RLE` options on the page.** RGB565 with RLE was right on the owner's MK3 (colours match their
  names, 0 of 592 transfers failed). `--bgr565` and `--no-rle` stay.
- **Backlight:** the report is from maschine-fl and has not been sent by us. Check bytes 1 to 4 as `HARDWARE.md` says,
  and write nothing if they differ. Send no other report.
- **Device settings** are a small text file, `/userdata/picosynth.conf`, written by the loader thread like a project.
  `--settings FILE` for tests. A damaged file means defaults. A full flash of `update.img` erases it.
- `SETTINGS` needs a `Button` value, the MK3 decoder, `LightsFor`, the Shift page, the web page, the simulator, and
  `TestLights`.

**`SHUT DOWN`** asks for a second press. Then: write the recovery copy if something is unsaved, finish waiting saves,
`sync`, unmount `/mnt/sd` and `/mnt/sdcard` (the SDK mounts the card twice), draw `Safe to unplug`, exit with 3. The
script runs `poweroff`. The RV1103 cannot switch the supply off, so the MK3 stays powered. Not verified: that the
message stays on its screens after `poweroff`.

## 5. Power loss and saves

| What | If the power fails |
|---|---|
| Program and settings (UBIFS) | Made for power loss |
| Project save | `.tmp`, `sync`, rename, `sync`. The 5 older saves are in `.history` |
| Project save on exFAT or FAT | **The rename over the old file is not guaranteed to be atomic**: these have no journal. Not tested |
| Unsaved changes | Lost today |
| Card after a cut | Stays marked dirty. The image has no `fsck` for it |

**Recovery copy** (decided, not built): `PROJECTS/.recovery`, never over a saved project.

- Written 3 s after the last change, and at most every 30 s while changes go on.
- The input thread only copies `ProjectData`. The loader thread turns it into text, compares and writes. A full project
  is estimated at 0.3 MB of text (`LONG_PATTERNS_PLAN.md`), too much for the input thread.
- A header line names the project it came from. At the start it is opened instead of that project, as unsaved changes
  of it, so `SAVE` goes where it would have gone.
- Deleted by `SAVE`, and when the changes are given up (`OPEN` or `NEW`, confirmed).
- If it cannot be read, the last saved project opens as today.

**No card:** the program checks that the folder is on a mounted card (`--require-mount`, set by the script), shows the
`No card` page, and refuses to save. A card is only found at boot.

## 6. Demo songs and presets

- **Presets need nothing.** The factory sounds are built into the program (`cmake/embed_text.cmake`).
- **Demos** (20 bundles, 11 MB) go to `/usr/share/picosynth/demos` in the image, and the files of the factory sounds
  (`presets/samples`) to `/usr/share/picosynth/samples`. Those are not copied: `SAMPLES/FACTORY` on the card is asked first.
- At the start, bundles that are missing are copied to `BUNDLES` on the card, into a hidden folder that is renamed when
  complete. A marker file on the card lists what was copied once, so a deleted demo stays deleted and a new image adds
  only new ones. A folder that exists is never touched.
- It runs in the background. Not measured: how long it takes. The NAND reads about 3.3 MB/s.
- The card still has to be formatted and put in by hand.

## 7. Flash layout and updates

**Keep the SDK's partitions** and call them final. Program, demos and the files of the factory sounds go into `rootfs`: 38 of
the 45 MB that are free there.
`userdata` holds settings only. `oem` stays empty.

| Update | How | Keeps | Needs |
|---|---|---|---|
| Whole image | `update.img` with `RKDevTool`, `BOOT` held (`image/README.md`) | The card. Not `userdata`, not `/root` | USB to a Windows PC, **no 5 V on pin 1** |
| Program only | `scp` to `/root/monad-pico`, or the serial bridge | Everything | Port as a device, or the serial console |

The image workflow has to cross-build `monad-pico`, check it for ARMv8 instructions as for `boardtest`, and pass it to
`build_image.sh`. A copy in `/root` hides the program of the image until it is deleted, so `About` says which one runs.

## 8. Tasks, one PR each

**Step 0: passed** on 25 December 2026. `boardtest role` with the owner's Windows PC changed the port 10 of 10 times
each way, without kernel errors (`HARDWARE.md`). 6b-7 and 6b-8 are no longer gated by it.

| Task | Result | Needs | Tested by |
|---|---|---|---|
| 6b-1 (written) | The image starts the groovebox on the MK3. Start script, program in the image and the workflow, kept log, U-Boot that serial input cannot stop | Luckfox, MK3, one flash | A new shell test of the script with a stand-in program, in `ctest`. Owner: 10 power cycles, `kill -SEGV`, `stop`, `no_autostart`, start without the MK3 and plug it in |
| 6b-2 (written) | Recovery copy, and `No card` | Desktop, then the board | `app_test`: stop without saving and start again; damaged copy; no mount. `ui_test`. Owner: pull the power while playing and while saving, 20 times |
| 6b-3 (written) | Device settings and the `SETTINGS` page | Desktop, then MK3 | `app_test` with a stand-in `System`, `TestLights`, `ui_test`, `mk3_test` for the backlight bytes. Owner: buffer and backlight |
| 6b-4 (written) | `SHUT DOWN` | Desktop, then board and MK3 | `app_test`: order of save, unmount, draw, exit status. Owner: the screens after `poweroff`, and the card on a PC (not dirty) |
| 6b-5 (written) | Demos in the image, copied to the card | Desktop, then the board | Shell or `sample_test`: missing, present, deleted, cut off. Owner: first start with an empty card |
| 6b-6 (written) | `Origin` and `Host` checked, port 80 | Desktop | `web_test`: allowed and refused handshakes |
| 6b-7 (written) | Network and sound card to a computer | Board; Windows 11, macOS, Linux | Owner: a table per system of network, name, web page, sound, SSH, ADB, and the song with no recording |
| 6b-8 (written) | The port finds out by itself | 6b-1, 6b-6, 6b-7; board, MK3, PC | Shell test with stand-in `/sys` files. Owner: MK3, computer, nothing, computer asleep, loose cable |
| 6b-9 (written) | USB MIDI in, and the channel setting | 6b-3, 6b-7; computer | `app_test`: channel to track. Owner: a DAW |
| 6b-10 (written) | The card's files in the web page | 6b-6, 6b-7 | `web_test`: list, up, down, paths outside the folders, a full card, a cut connection. Upload goes to `.tmp` and is renamed |
| 6b-11 (prepared) | Release image: version, update instructions, whole check | All | Owner flashes the workflow's image onto the board and walks through this file |

6b-1 and 6b-2 give an instrument that can be switched off without loss. `SIGTERM` handling and the reconnect of the MK3
are done and are not repeated.

### What is written

**6b-1.** For the owner to try: the workflow's image, 10 power cycles with the MK3, `kill -SEGV`, `stop`,
`no_autostart`, a start without the MK3.

- The image and its workflow contain `monad-pico`.
- `S99picosynth` keeps the log of the first failure (`/tmp/picosynth.log.first`, with the end of the kernel log) and of
  the last one (`.old`). `start_script_test` runs it with `sh` and with BusyBox.
- `monad-pico --mk3` waits for the MK3 instead of ending. If the MK3 is there without controls (`HARDWARE.md`), it says
  so and resets the USB port up to three times.
- U-Boot takes no serial input any more and has no prompt. If it cannot load the kernel it restarts. `BOOT` with
  `RKDevTool` recovers the board as before.

**6b-2.** For the owner to try: pull the power while playing and while saving, 20 times, and a start without a card.

- `PROJECTS/.recovery`, as in section 5. How it works is under "Unsaved work" in `STORAGE.md`. The simulator does it too.
- `No card`, with `--require-mount`, which `S99picosynth` passes. **A `monad-pico` from before this in `/root` does not know
  that option and will not start with the new script**, so replace both.

**6b-3.** For the owner to try: the buffer with a full song, the backlight, and `TEST TONE`.

- `SETTINGS` opens the page. Knob 1 chooses its page, knobs 5 and 6 change what is on it. `F9` in the simulator.
- **Different from the plan:** there is no `System` interface. The main thread already has the sound card and the
  controller, so it asks `App` what is wanted and says how things are (`SetDevice`). The page for MIDI comes with 6b-9.
- The settings are in `/userdata/picosynth.conf`, or `--settings FILE`. They are written 2 s after the last turn.
- **The backlight report has never been sent to a real MK3 by us.** It is only touched while the page is open or once a
  value was set, and not at all if bytes 1 to 4 are not the known ones.

**6b-4.** For the owner to try: `SHUT DOWN` with unsaved changes, whether the message stays on the MK3's screens after
`poweroff`, and whether a PC finds the card clean.

- `SHUT DOWN` is on the `SETTINGS` page and wants a second press. It stops the song, writes the recovery copy, takes the
  card out of the system, says so on the screens and ends with status 3. `S99picosynth` then runs `poweroff`.
- The left screen says what became of the work: everything is saved, the changes are kept for the next start, or they
  could not be written.

**6b-5.** For the owner to try: the first start with an empty card, and how long the copying takes.

- The image has the demos in `/usr/share/picosynth/demos`. The loader thread copies the missing ones to `BUNDLES` while it
  has nothing else to do, one file at a time.
- `.demos` in that folder names those that were there once. Deleting a demo is final, deleting `.demos` brings all back.

**6b-6.** Nothing to try by itself, it shows with 6b-8.

- The page answers only to its own names: `picosynth.local`, `picosynth`, `localhost`, the name of the computer it runs
  on, and any IP address. A connection for control must come from a page of the same address. Everything else gets 403.
- Programs that are no browser send no `Origin` and are let in, for `tools/ui.py` and the like.
- Port 80 is an option as before (`--port 80`). The start script gives it with 6b-8.

**6b-7.** Written without the board. **Nothing of it has run on it**, and the kernel may refuse the mix.

- `S50usbdevice` replaces the SDK's script, `S55uac2` and `S90usb0`: network (NCM), sound, MIDI and ADB, named
  `picosynth`. If the controller refuses all four, it leaves out ADB, then MIDI, then the sound, and says which are on.
- `udhcpd` gives the computer an address, and `avahi-daemon` answers `picosynth.local`. Both are new in the image.
- **A computer that records nothing no longer stops the song.** From the kernel's source: the gadget then takes no sound,
  and a write waits 10 s. `GadgetPace` notices after about 11 ms, drops the sound and keeps the time with the clock until the
  computer listens again. Tested with a model of the sound card only.
- For the owner to try: a table per system of network, name, web page, sound, MIDI, SSH and ADB, and a song while nothing
  is recorded and while recording starts and stops.

**6b-8.** The image is now built for both sides of the port (`--usb-mode otg`). **Not tried on the board.**

- `usb-port find` tries host for 5 s and device for 10 s in turn, until there is an MK3 or a computer. `S99picosynth` then
  starts `--mk3` or `--web --port 80`. The answer holds until the power goes, also over a restart of the program.
- With `no_autostart` the port is decided all the same, so SSH and `boardtest` find it as they need it. `usb-port host` and
  `usb-port device` set it by hand.
- What it does meanwhile is in `/tmp/picosynth.log`.
- For the owner to try: the MK3, a computer, nothing at first, a computer that is asleep, and a loose cable. The two times
  are guesses.

**6b-9.** For the owner to try: a DAW that plays all eight tracks, and how tight it is.

- Track 1 listens on the `CHANNEL` of the MIDI page in `SETTINGS` (1 to 9, at first 1), tracks 2 to 8 on the next ones.
  Notes, the sustain pedal and the pitch wheel. Other messages, among them clock, are ignored.
- The notes go straight to the audio thread, so they are not recorded with `REC` and choose no note of a step.
- The MIDI input of the MK3 is not used, only the port to a computer (decision 11).

**6b-10.** For the owner to try on the board: how fast it is, and whether the sound stays clean during an upload.

- `FILES` in the web page opens `/files`: the three folders of the card, download, and upload by choosing or dropping files.
- An upload goes to a hidden `.tmp` file and gets its name when it is whole and flushed. An existing file is replaced only
  after a question. 2 MB stay free on the card.
- Only WAV, SF2, SYX and project files, no hidden ones, no links, nothing outside the three folders. Nothing can be
  deleted.
- It has a thread of its own with a low priority, one connection at a time, and stops before `SHUT DOWN` lets go of the
  card.

**6b-11.** Prepared, not done. The check list is "Before a release" in `image/README.md`, and flashing is the owner's.
The version is 0.9.0 (`project` in `CMakeLists.txt`) and becomes 1.0.0 when the list has been gone through.

## 9. Decisions

| # | Question | Recommendation |
|---|---|---|
| 1 | Partitions | Keep the SDK's. A second `rootfs` for rollback needs boot loader work, and `BOOT` + `RKDevTool` always recovers |
| 2 | Does `SHUT DOWN` save into the project? The drawing says `Night Bus is saved` | No. Recovery copy only, as "never over a saved project". The text becomes `Your changes are kept` if unsaved |
| 3 | Updates without a PC, from a file on the card | Not in 6b. `scp` and the serial bridge are enough for one owner |
| 4 | `BGR565` and `RLE` on the page | No. Command line only |
| 5 | Demos | Copy each once, never over a folder, deleted stays deleted |
| 6 | If all four USB functions do not fit | Drop ADB, as `DECISIONS.md` proposes. If still too much, MIDI next |
| 7 | `picosynth.local` | `avahi-daemon` without D-Bus, as a package of the image. It is LGPL and a separate program. Else a small responder of our own |
| 8 | `fsck` of the card at boot | No. Add it only if the power pulls of 6b-2 damage the card. A 128 GB check costs boot time |
| 9 | Card format | Keep exFAT. `.history` and the recovery copy cover one bad save. FAT32 is no safer |
| 10 | Root password | Keep `luckfox`. SSH is on the USB cable only |
| 11 | `MIDI` channel: the MK3's DIN input too? | USB from the computer first. The DIN input of the MK3 later, as its own task |
| 12 | Order | MK3 first (6b-1 to 6b-5), then the computer |
