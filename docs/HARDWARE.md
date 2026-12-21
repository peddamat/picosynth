# Hardware facts

Facts only, with their status and source. **Verified** means checked on real hardware, by the
source named. **Reference** means read from another project and not yet confirmed. Nothing here is
verified by this project yet: the owner has no MK3, and the Luckfox results are pending.

Encdr and maschine-fl are GPL-3. Use these facts, never their code.

## Maschine MK3

### Device and interfaces

USB ID `17cc:1600`, USB 2.0 high speed. Verified (maschine-fl, Encdr).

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

Encdr reports that some packets are 128 bytes with two 64-byte halves, and that a release can appear
only in the second half. Decode both halves in order if a 128-byte read ever arrives.

### HID output: LEDs

| Report | Size | Contents |
|---|---|---|
| `0x80` | 63 bytes | Button LEDs: brightness 0-127 per button. Some (`sampling`, groups, 4D directions) take a palette index |
| `0x81` | 42 bytes | 25 touch-strip LEDs, then 16 pad LEDs (top-left first), one byte each: `(colour << 2) | intensity`, colour 1-17, intensity 0-3 |

Status: reference. Encdr's `docs/hardware/ni_maschine_mk3.md` and `docs/ni_palette.md` have the
full offset tables and palette. **Send no other output or feature reports.** Unknown reports may
change settings or touch the firmware. The one known-safe exception is the screen backlight: read
feature report `0xF8`, check bytes 1-4 are `e0 01 10 01`, change byte 8 (0-100), write it back as
`0xF9` (verified, maschine-fl).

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

- Rockchip RV1103: one Cortex-A7 at 1.2 GHz with NEON and VFPv4, 64 MB DDR2, 128 MB SPI NAND,
  microSD slot, one USB 2.0 port (USB-C) that can be device or host.
- Stock system: Luckfox Buildroot, login `root` / `luckfox`. Over the USB cable the board is at
  `172.32.0.93` (RNDIS), with SSH and ADB.
- The SDK compiler is `arm-rockchip830-linux-uclibcgnueabihf`. This project builds with Debian's
  `arm-linux-gnueabihf` and links statically, which runs on the stock system.

### Power: read before wiring

On the Pico Mini, the USB-C power pin, header pin 1 (`VBUS`) and the board's 5 V supply (`VSYS`,
`VCC5V0_SYS`) are one wire, with no diode or switch (official schematic, "USB POWER IN"):

- 5 V on pin 1 also comes out of the USB-C port.
- Never connect two 5 V sources at once: not pin 1 while a PC is plugged in, and not pin 1 with a
  hub that feeds power back up its cable.

### Console and USB host mode

- Serial console on header pin 4 (`UART2_TX`), pin 5 (`UART2_RX`), pin 2 (GND), 3.3 V levels,
  115200 baud. In host mode this is the only way in.
- `luckfox-config`, then Advanced Options, USB, `host`, then reboot. It rewrites the device tree's
  `dr_mode`. The current mode is in `/sys/devices/platform/ff3e0000.usb2-phy/otg_mode`.

### Measured on the owner's board (stock image, 20 December 2026)

- CPU at most 1104 MHz (governor `ondemand` by default).
- Linux sees 32.8 MB. 24 MB of that is CMA for the camera, all in use. 14.2 MB available.
- HID driver present. **USB audio driver absent.** USB in peripheral mode.
- Samba (`smbd`, `nmbd`) runs at boot and uses about 12 MB.
- SSH refused connections; ADB worked.
- Thread stacks default to 8 MB. With `mlockall`, two threads alone exceed the free memory, so every
  program that locks memory must set small stacks first (see `boardtest/System.cpp`).

### SDK defaults that must change for the product (Milestone 6)

From `LuckfoxTECH/luckfox-pico`, board config `BoardConfig-SPI_NAND-Buildroot-RV1103_Luckfox_Pico_Mini-IPC.mk`:

| Setting | Stock | Needed |
|---|---|---|
| `RK_BOOTARGS_CMA_SIZE` | `24M` (camera), becomes `rk_dma_heap_cma=24M` in `sys_bootargs` | As small as possible |
| Kernel config `luckfox_rv1106_linux_defconfig` | `CONFIG_HID` off, no `PREEMPT` | HID, `HIDRAW`, `PREEMPT` |
| Device tree `rv1103g-luckfox-pico-mini.dts`, `&usbdrd_dwc3` | `dr_mode = "peripheral"` | `host` |
| Already on | `CONFIG_SND_USB_AUDIO`, `CONFIG_USB_XHCI_HCD`, `CONFIG_USB_DWC3` | |

## Sources

- maschine-fl, `docs/protocol.md`: https://github.com/arpanet420/maschine-fl (GPL-3)
- Encdr, `docs/hardware/ni_maschine_mk3.md`: https://github.com/RufusIbiza/Encdr (GPL-3)
- Luckfox Pico Mini schematic: https://files.luckfox.com/wiki/Luckfox-Pico/PDF/Luckfox-Pico-SCH/Luckfox%20Pico%20Mini.pdf
- Luckfox USB host mode: https://wiki.luckfox.com/Luckfox-Pico/Luckfox-Pico-USB
- Luckfox SDK: https://github.com/LuckfoxTECH/luckfox-pico
