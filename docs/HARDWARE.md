# Hardware facts

Facts only, with their status and source. **Verified** means checked on real hardware, by the
source named. **Reference** means read from another project and not yet confirmed. This project has measured
the Luckfox on the owner's board. It has verified nothing about the MK3 yet, so "verified" there means by the project
named. The owner has an MK3 since 24 December 2026, and `boardtest mk3` checks these facts one by one.

Encdr and maschine-fl are GPL-3. Use these facts, never their code.

## Maschine MK3

### Device and interfaces

USB ID `17cc:1600`, USB 2.0 high speed. Verified (maschine-fl, Encdr).

It works on USB power alone. A power supply is optional and mostly makes the lights and screens brighter
([Native Instruments](https://support.native-instruments.com/support/solutions/articles/69000879997-which-ni-hardware-devices-require-a-power-supply-)).

| Interface | Class | Endpoints | Use |
|---|---|---|---|
| 0 | Audio control | | Built-in sound card |
| 1 | Audio streaming | `0x01` OUT, isochronous | Audio out |
| 2 | Audio streaming | `0x81` IN, isochronous | Audio in |
| 3 | MIDI streaming | `0x82` IN bulk, `0x02` OUT bulk | Class-compliant MIDI port |
| 4 | HID | `0x83` IN interrupt (64 B), `0x03` OUT interrupt (64 B) | Buttons, pads, knobs, LEDs |
| 5 | Vendor (subclass `0xBD`) | `0x04` OUT bulk (512 B) | Both screens |
| 6 | DFU | | **Firmware update. Never touch** |

Source: maschine-fl `docs/protocol.md` (verified with its enumerate tool). On Linux the kernel's
HID driver claims interface 4. Either read it through `/dev/hidraw*` (needs `CONFIG_HIDRAW`) or
detach the driver. The sound card's channel count and formats are not documented anywhere: find out
in Milestone 2b (`boardtest usb` prints them).

### HID input report `0x01`: controls (42 bytes)

Byte 0 is the report ID. Verified by maschine-fl on firmware 1.4.5.

- **Bytes 1-10: buttons and touches**, one bit each.

| Byte | 0x01 | 0x02 | 0x04 | 0x08 | 0x10 | 0x20 | 0x40 | 0x80 |
|---|---|---|---|---|---|---|---|---|
| 1 | nav push | pedal connected | nav up | nav right | nav down | nav left | shift | display button 8 |
| 2 | group A | B | C | D | E | F | G | H |
| 3 | notes | volume | swing | tempo | note repeat | lock | | |
| 4 | pad mode | keyboard | chords | step | fixed vel | scene | pattern | events |
| 5 | mic connected | variation | duplicate | select | solo | mute | pitch | mod |
| 6 | perform | restart | erase | tap | follow | play | rec | stop |
| 7 | macro | settings | arrow right | sampling | mixer | plugin | | |
| 8 | channel | arranger | browser | arrow left | file | auto | | |
| 9 | display button 1 | 2 | 3 | 4 | 5 | 6 | 7 | nav touch |
| 10 | knob 8 touch | knob 7 | knob 6 | knob 5 | knob 4 | knob 3 | knob 2 | knob 1 touch |

- **Byte 11, low nibble:** 4D encoder, a counter wrapping 0-15, one count per detent.
- **Bytes 12-27:** the 8 knobs, 16-bit little-endian, each a counter **0-999 that wraps**. Use the
  difference with wrap at 1000. A brisk turn moves 20-45 counts per report.
- **Bytes 30-31:** touch strip position 0-1024, 0 = no finger.
- **Bytes 36-41:** mic gain, headphone volume and master volume knobs (reference).

**Conflict:** Encdr's notes give a different button layout (byte 1 = channel, plugin, ...) and
signed 16-bit knob deltas. maschine-fl verified its layout control by control on hardware. Trust
maschine-fl, but dump real reports in Milestone 2b before relying on either.

### HID input report `0x02`: pads (64 bytes)

Byte 0 is `0x02`. Then up to 21 entries of 3 bytes: pad index (0-15, 0 = top-left, rows go down),
then a byte whose high nibble is the event type and low nibble the value's bits 11-8, then the
value's bits 7-0. Values are 12-bit.

| Type | Meaning | Value |
|---|---|---|
| 0, 1 | Hit: note on | Hit strength, computed by the device |
| 2, 3 | Release: note off | 0 |
| 4 | Pressure while held | Current pressure |

The list ends at the first all-zero entry `[0, 0, 0]`. Bytes after it are stale. `[0, 0, v]` with
`v != 0` is a real event for pad 0. Verified (maschine-fl, matching NI's own driver).

Measured on the owner's MK3 (24 December 2026, 184 hits): soft hits send 100-420, normal playing 200-1500 and only hard
hits 3000-4056. All of these are type 1. Type 0 is a very light or slow touch, with a strength of only 4-93 even if the
pressure then rises to 400. `PadVelocity` raises the low values, or all but hard hits would be almost silent. Every
release is followed by a pressure of 0. No 128-byte packets were seen in 1064 reports.

Encdr reports that some packets are 128 bytes with two 64-byte halves, and that a release can appear
only in the second half. Decode both halves in order if a 128-byte read ever arrives.

### HID output: LEDs

| Report | Size | Contents |
|---|---|---|
| `0x80` | 63 bytes | Button LEDs, one byte each, table below. Some (`sampling`, groups, 4D directions) take a palette index |
| `0x81` | 42 bytes | 25 touch-strip LEDs, then 16 pad LEDs (top-left first), one byte each: `(colour << 2) | intensity`, colour 1-17, intensity 0-3 |

Bytes of report `0x80`, after the ID in byte 0. Verified (maschine-fl lit them one by one), and Encdr
lists the same order:

| Bytes | Buttons |
|---|---|
| 1-12 | channel, plugin, arranger, mixer, browser, sampling (palette), arrow left, arrow right, file, settings, auto, macro |
| 13-20 | display buttons 1-8 |
| 21-29 | volume, swing, note repeat, tempo, lock, pitch, mod, perform, notes |
| 30-37 | groups A-H (palette) |
| 38-45 | restart, erase, tap, follow, play, rec, stop, shift |
| 46-53 | fixed vel, pad mode, keyboard, chords, step, scene, pattern, events |
| 54-58 | variation, duplicate, select, solo, mute |
| 59-62 | 4D encoder up, left, right, down (palette) |

The plain ones show three states, not a gradient: 0 is off, 16 dim, 63 and 127 bright. Values in between
do not follow a simple order (64 is dim), so use only these.

Status of the rest: reference. Encdr's `docs/hardware/ni_maschine_mk3.md` and `docs/ni_palette.md` have the
full offset tables and palette. **Send no other output or feature reports.** Unknown reports may
change settings or touch the firmware. The one known-safe exception is the screen backlight: read
feature report `0xF8`, check bytes 1-4 are `e0 01 10 01`, change byte 8 (0-100), write it back as
`0xF9` (verified, maschine-fl). `Mk3Usb::SetBacklight` does that since 25 December 2026, **not yet tried on our MK3**.

### Screens: interface 5, endpoint `0x04`

Two 480 x 272 screens. One bulk transfer per update, all fields big-endian:

| Offset | Size | Content |
|---|---|---|
| 0 | 4 | `84 00 <screen: 0 left, 1 right> 60` |
| 4 | 4 | `00 00 00 00` |
| 8 | 8 | x, y, width, height (16 bits each) |
| 16 | 4 | `00` + 24-bit count of pixel **pairs** |
| 20 | 2 x pixels | Pixels, RGB565, big-endian |
| ... | 4 | `03 00 00 00` |
| ... | 4 | `40 00 00 00` |

Instead of raw pixels, command `01` + 24-bit count + one pixel pair repeats that pair. Use it for
flat areas. Verified (maschine-fl, in daily use).

- **Never cut a transfer short.** A process killed mid-transfer left both screens blank until a
  power cycle. Verified (maschine-fl).
- **Speed:** about 34 ms per full screen (7.7 MB/s), so both screens in full reach about 15 fps.
  Small partial updates run at over 150 fps. Verified (maschine-fl).
- **Colour order conflict:** maschine-fl verified RGB565. Encdr says BGR565. Keep a one-line switch.
- **Alignment conflict:** Encdr requires x and width in multiples of 4, and y and height in multiples
  of 2. maschine-fl verified partial updates with any even pixel count. Aligning to 4 x 2 satisfies both.

## Luckfox Pico Mini B

- Rockchip RV1103: one Cortex-A7 (stock image runs up to `1104 MHz`, `ondemand` governor) with NEON
  and VFPv4, 64 MB DDR2, 128 MB SPI NAND, microSD slot, one USB 2.0 port (USB-C) that can be device
  or host.
- Stock system (verified on owner's board, kernel `5.10.110 #10 Mon Jul 29 18:43:47 CST 2024`):
  Luckfox Buildroot, login `root` / `luckfox`, `preempt no`, `MemTotal 32.8 MB` / `MemAvailable
  14.2 MB` (`CmaTotal 24.0 MB`, `CmaFree 0.0 MB`), Samba (`smbd`/`nmbd`) using ~12 MB, `hid yes`,
  `/dev/hidraw*` absent, `usb sound NO`, `usb host yes`. Over the USB cable the board is at
  `172.32.0.93` (RNDIS), with SSH and ADB. Our image will use NCM instead (6b-7, not tried yet).
- The SDK compiler is `arm-rockchip830-linux-uclibcgnueabihf`. This project builds with Debian's
  `arm-linux-gnueabihf` and links statically, which runs on the stock system.

- Our own image (Milestone 6a, measured 23 December 2026): kernel `5.10.160 PREEMPT`, `MemTotal`
  54.5 MB, about 39 MB available without `monad-pico`. FAT and exFAT are built in. A 26 MB file reads
  from the SPI NAND in 7.8 s, about 3.3 MB/s.
- microSD on our image: the slot is `/dev/mmcblk1`. A 128 GB SDXC card with exFAT works and is mounted at
  `/mnt/sd` (the SDK also mounts it at `/mnt/sdcard`). A card is only found at boot, so power-cycle after
  inserting one.

### Power: read before wiring

On the Pico Mini, the USB-C power pin, header pin 1 (`VBUS`) and the board's 5 V supply (`VSYS`,
`VCC5V0_SYS`) are one wire, with no diode or switch (official schematic, "USB POWER IN"):

- 5 V on pin 1 also comes out of the USB-C port.
- Never connect two 5 V sources at once: not pin 1 while a PC is plugged in, and not pin 1 with a
  hub that feeds power back up its cable.

### If the MK3 drops out

The kernel log has `usb 1-1: USB disconnect` for every time (`dmesg | grep "USB disconnect"`).

- **The Luckfox goes on running, and the MK3 is back after about 0.5 s:** seen twice within 4 s when the MK3 was lifted,
  with soldered 5 V leads (24 December 2026). The Luckfox did not restart, so the connection between the two is more
  likely than the supply. The cause is not found: wiggling each plug afterwards did nothing. The program takes the MK3
  back by itself.
- **Again and again, every 2 s:** seen with the supply limited to 1 A. 2.5 A is enough.

### If the MK3 is on USB but has no controls

Seen once, on 25 December 2026, after a power-up with the MK3 attached. The MK3 enumerated, but the kernel log had
`usbhid 1-1:1.4: can't add hid device: -110` (a time-out), and there was no `/dev/hidraw*`.

- Binding `usbhid` again did not help. Neither did setting the device's `authorized` to 0 and 1, which ended in
  `can't set config #1, error -110`. So the MK3 did not answer Linux any more, and probably needs its power cut.
- **The cause is not known.** One guess is that Linux starts to talk to the MK3 while it is still starting itself, as both
  get their power at the same moment.
- `monad-pico --mk3` waits, says this in its log, and resets the USB port three times (after 10, 30 and 50 s). **Nobody
  has seen yet whether a reset helps.** If not, pull the MK3's USB cable, and its own supply if it has one.
- To send back if it happens again: `dmesg | grep -iE 'usb|hid'` and `/tmp/picosynth.log`.

### Console and USB host mode

- Serial console on header pin 4 (`UART2_TX`), pin 5 (`UART2_RX`), pin 2 (GND), 3.3 V levels,
  115200 baud. In host mode this is the only way in.
- `luckfox-config`, then Advanced Options, USB, `host`, then reboot. It rewrites the device tree's
  `dr_mode`. The current mode is in `/sys/devices/platform/ff3e0000.usb2-phy/otg_mode`.
- With `dr_mode = "otg"` (`image/usb-mode.sh`), writing `host` or `peripheral` to that file changes the port while
  running. Measured with the MK3 connected (`boardtest role`, 24 December 2026): 10 of 10 changes each way, host after
  0.13 s, MK3 found after 0.7 s, device after 0.14 s, no kernel errors. `monad-pico --mk3` ran normally afterwards.
  With the owner's Windows PC (25 December 2026): 10 of 10 changes each way, no kernel errors. The PC answered after
  4.7 s in 8 rounds, 0.4 s in the first and 14.7 s in the second. Tried with the network gadget of the current image,
  not yet with sound or MIDI.
- **U-Boot can stop at its `=>` prompt at power-up** and wait there. Seen twice (25 December 2026), with the ESP-01
  wired to `UART2`. Garbage bytes were waiting at the prompt, so input on the serial line (perhaps the ESP-01's own boot
  messages) is the likely cause. Not confirmed. `boot` on the console starts the board.
  - What can stop it, from U-Boot's source at the SDK's commit: `Ctrl+C` (`0x03`) at the boot delay or while the kernel
    loads, and the first byte received, which can be a hotkey (`0x01` and `0x0c` open the prompt, `0x02`, `0x04` and
    `0x06` wait for a download).
  - `image/monad-pico-uboot.config` and `uboot-ignore-serial.patch` turn all of that off. Not tried on the board yet.
- **The letters `fiq` sent to the console switch it to the kernel's FIQ debugger** (`debug>` prompt), also in the
  middle of a line. `console` leaves it, without a restart.

### Serial console over the network

On the owner's bench an ESP-01 is wired to `UART2` and serves the console as raw TCP:

```
nc 192.168.1.112 6638
```

Its firmware is `tools/esp01-serial-bridge.yaml` (ESPHome with `oxan/esphome-stream-server`). Signals: Luckfox pin 4
(`UART2_TX`) to ESP `GPIO3` (RX), pin 5 (`UART2_RX`) to ESP `GPIO1` (TX), and pin 2 to ESP GND.

- **Log in as `root` / `luckfox`, and type `exit` when done.** The board cannot tell that a TCP client has gone, so a
  session left open stays logged in, and the next one to connect gets a root shell. The bridge asks for no password.
  `image/overlay/etc/profile.d/console-timeout.sh` logs an idle console out after 10 minutes. An image built before
  25 December 2026 does not have it.
- The letters `fiq` anywhere in the data sent switch the console to the Rockchip FIQ debugger (`debug>` prompt).
  Type `console` to leave it. A large base64 text can hold them: break its lines so that they never appear, and send it
  in parts of about 32 KB, each with a checksum.
- It is a console only. No `scp`, ADB or web controller goes through it, and `RKDevTool` still needs the USB cable.
- `tools/serial_send.py` sends a file, such as a new `monad-pico`, in about 4 minutes. After a stall it goes on where it
  was. If the board has less than 8 MB of memory available it sends nothing: look at `free` and `pidof udhcpd | wc -w`. On
  27 December 2026 there were 303 of `udhcpd`, one for each time that `usb-port` had looked for a computer in vain, and the
  kernel ended the groovebox. A restart clears that.
- What it does by hand: a 200 KB test file arrived intact (SHA-256) at about 11 KB/s (25 December 2026), sent as gzip and
  base64:
  `stty -echo; head -n LINES | base64 -d | gzip -d > FILE; stty echo; sha256sum FILE`, then the base64 text, where
  `LINES` is its number of lines. A 2.9 MB `monad-pico` would take about 3 minutes. Break the base64 lines so that
  `fiq` never appears (`base64 -d` ignores the extra breaks), or a large file will stop in the FIQ debugger. Send large
  files in parts of about 32 KB and check each one.
- To try a new build: send it to `/root/monad-pico.new` and compare the checksum, run
  `/etc/init.d/S99picosynth stop`, keep the old `/root/monad-pico` as a backup, move the new one into its place,
  `chmod +x` it and run `/etc/init.d/S99picosynth start`.

### SDK defaults that must change for the product (Milestone 6a)

From `LuckfoxTECH/luckfox-pico` (pinned commit `824b817f`), board config
`project/cfg/BoardConfig_IPC/BoardConfig-SPI_NAND-Buildroot-RV1103_Luckfox_Pico_Mini-IPC.mk`, and
verified against the owner's stock board. Our own image (`image/`) makes all of these changes:

| Setting | Stock / SDK default | Needed |
|---|---|---|
| `RK_BOOTARGS_CMA_SIZE` | `24M` (camera) | `1M` |
| Kernel `luckfox_rv1106_linux_defconfig` | No `PREEMPT`, `ondemand` governor; SDK has `HID` off, stock image lacked `SND_USB_AUDIO` and `/dev/hidraw*` | `CONFIG_PREEMPT=y`, `CONFIG_CPU_FREQ_DEFAULT_GOV_PERFORMANCE=y`, `CONFIG_SND_USB_AUDIO=y`, `CONFIG_HID=y`, `CONFIG_HIDRAW=y`, `CONFIG_USB_HID=y` |
| Buildroot `luckfox_pico_defconfig` & overlays | Samba (`12 MB` RAM), Python3, camera `rkipc`, webbee, Wi-Fi firmware | Minimal rootfs without Samba/Python/camera/Wi-Fi |
| Device tree `rv1103g-luckfox-pico-mini.dts`, `&usbdrd_dwc3` | `dr_mode = "peripheral"` | `otg` since 6b-8, `host` before (MaskROM/BOOT button still flashes SPI NAND via `RKDevTool`) |
| Already on | `CONFIG_USB_XHCI_HCD`, `CONFIG_USB_DWC3` | |

## Sources

- maschine-fl, `docs/protocol.md`: https://github.com/arpanet420/maschine-fl (GPL-3)
- Encdr, `docs/hardware/ni_maschine_mk3.md`: https://github.com/RufusIbiza/Encdr (GPL-3)
- Luckfox Pico Mini schematic: https://files.luckfox.com/wiki/Luckfox-Pico/PDF/Luckfox-Pico-SCH/Luckfox%20Pico%20Mini.pdf
- Luckfox USB host mode: https://wiki.luckfox.com/Luckfox-Pico/Luckfox-Pico-USB
- Luckfox SDK: https://github.com/LuckfoxTECH/luckfox-pico

## Line input of the MK3 (not tried yet)

`AlsaInput` opens the capture side of the card with USB ID `17cc:1600`, else of the first card that has one, at 48 kHz. Nothing
about this input was measured. To find out, in this order:

1. `cat /proc/asound/card*/stream*` with the MK3 plugged in: number of channels, formats and rates below `Capture`.
2. Does the `SAMPLING` page of `monad-pico --mk3` show the level of a signal at the line input?
3. While a take from the line input runs and the screens move: does the playback stay free of dropouts, and does the take?
   Screens, playback and capture share one USB 2.0 port.
