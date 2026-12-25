# MONAD-PICO Minimal SPI NAND Image (Luckfox Pico Mini B)

Reproducible Buildroot + Linux 5.10 image for the **Luckfox Pico Mini B** (RV1103, 64 MB DDR2,
128 MB SPI NAND), based on pinned `LuckfoxTECH/luckfox-pico` commit `824b817f`.

## What changes from the stock Luckfox image

- **`RK_BOOTARGS_CMA_SIZE="1M"`** (reclaims 23 MB from the stock 24 MB camera CMA pool).
- **Kernel (`monad-pico.config`):** `CONFIG_PREEMPT=y`, `CONFIG_CPU_FREQ_DEFAULT_GOV_PERFORMANCE=y`
  (1104 MHz), `CONFIG_SND_USB_AUDIO=y`, `CONFIG_HID=y`, `CONFIG_HIDRAW=y`, `CONFIG_USB_HID=y`,
  `CONFIG_IKCONFIG_PROC=y`.
- **Rootfs (`monad_pico_defconfig`):** drops Samba (12 MB RAM), Python3, webbee, camera/rkipc,
  and Wi-Fi firmware; keeps BusyBox, `luckfox-config` (`bash`, `dialog`, `dtc`/`fdtput`),
  `dropbear`, `evtest`, and adds `udhcpd` (an address for the computer), `avahi-daemon` (`picosynth.local`), `monad-pico` and `boardtest` in `/usr/local/bin`.
- **Start:** `/etc/init.d/S99picosynth` starts `monad-pico` for the MK3 or for a computer and restarts it if it fails. `S99picosynth stop` ends it,
  `touch /userdata/no_autostart` keeps it off. Logs: `/tmp/picosynth.log`, `.first` (first failure) and `.old`.
- **U-Boot (`monad-pico-uboot.config`, `uboot-ignore-serial.patch`):** takes no input from the serial line and has no `=>`
  prompt, so noise on `UART2` cannot stop the boot. **Not yet tried on the board.**
- **USB (`usb-port`, `S50usbdevice`):** the image finds out by itself what is on the USB-C port. It looks for an MK3 for
  5 s, then for a computer for 10 s, and so on. A computer gets a network device, a 48 kHz stereo sound card, MIDI and ADB,
  all named `picosynth`, and finds the groovebox at `http://picosynth.local` or `http://172.32.0.93`. **Not yet tried on
  the board.** `--usb-mode host` and `--usb-mode peripheral` build an image for one side only.
- To hear the sound card on Windows, open `mmsys.cpl` → **Recording** → **picosynth** → **Properties** → **Listen** → check
  **Listen to this device**. (`S98hosttest` supports unattended Part 2 host-mode logging to `/userdata/host_test.txt` when
  armed with `/userdata/run_host_test`.)

- **`usb-mode.sh`** changes the mode of a board that runs our image already, without flashing. It is copied to the
  board and run there: `bash usb-mode.sh otg`, `peripheral` or `host`.

## Building

### Option A: GitHub Actions (recommended — clean Ubuntu 22.04 host)

Run the **image** workflow (`Actions → image → Run workflow`) and download the
`monad-pico-nand-otg` artifact (`update.img` and individual partition images).

### Option B: Locally on Linux / WSL2

First build `monad-pico` and `boardtest` for the Cortex-A7 (`arm` preset, or `build-arm`), then run:

```bash
./image/build_image.sh
```

Output images are placed in `build-image/` (including `update.img`).

## Power safety warning (read before wiring)

On the Luckfox Pico Mini B, USB-C `VBUS`, header pin 1 (`5V`), and `VSYS` are one wire with no
protection diode (see `docs/HARDWARE.md`):

- **Never connect two 5 V sources at once.** Never power header pin 1 while USB-C is plugged into a
  PC or into a USB hub that back-powers its upstream cable.
- When wiring your 3.3 V UART adapter to header pins 4 (`UART2_TX` → RX), 5 (`UART2_RX` → TX), and
  2 (`GND` → GND), leave the adapter's 5 V / 3V3 / VCC pin **disconnected**.

## Flashing SPI NAND on Windows (`RKDevTool`)

1. Unplug any external 5 V supply on header pin 1.
2. Hold the **BOOT** button on the Luckfox Pico Mini B while plugging USB-C into your PC, then
   release **BOOT**. (`RKDevTool` works in SoC MaskROM/Loader mode regardless of Linux `dr_mode`.)
3. Open **RKDevTool** → confirm it shows `Found One MASKROM Device` (or `LOADER Device`).
4. In the **Upgrade Firmware** tab, click **Firmware**, select `update.img`, and click **Upgrade**.
   (Alternatively, load `download.bin` + the partition images from `build-image/` in the Download
   Image tab.)
5. Wait for reset/completion, then unplug USB-C from the PC.

## Verifying on hardware

Connect your 3.3 V UART adapter (115200 baud, pins 4/5/2), power the board (via powered USB hub if
it back-powers, or 5 V on pin 1 if your hub does not — check with a multimeter first, see
`boardtest/README.md`), log in as `root` / `luckfox`, and run:

```sh
/usr/local/bin/boardtest
/usr/local/bin/boardtest usb
/usr/local/bin/boardtest sound
```

Expected pass criteria:
- `MemAvailable` ≥ 45 MB (target ~48–54 MB)
- `preempt yes`, governor `performance`, `drivers: hid yes, hidraw yes, usb sound yes, usb host yes`
- `0` missed periods on `8 different Plaits tracks + Clouds + screens`
- USB sound device enumerates in `boardtest usb` and plays with `0` dropouts in `boardtest sound`

## Updating

| What | How | Keeps |
|---|---|---|
| Only the program | Stop it, copy it to `/root/monad-pico`, start it (below) | Everything |
| Whole image | `RKDevTool`, as above | The card. **Not** the settings (`/userdata`) and not what is in `/root` |

With a computer on the USB port:

```sh
ssh root@172.32.0.93 /etc/init.d/S99picosynth stop
scp -O monad-pico root@172.32.0.93:/root/
ssh root@172.32.0.93 "chmod +x /root/monad-pico && /etc/init.d/S99picosynth start"
```

A copy in `/root` hides the one in the image. `SETTINGS`, page About, shows which one runs. Delete it to go back, and
always after flashing a newer image. After a new image the board also has a new SSH key, so `ssh-keygen -R 172.32.0.93`.

## Before a release

Nothing here has been done yet. Set the version in `CMakeLists.txt`, build the image with the workflow, flash it, and go
through this list. A line that fails goes into `docs/ROADMAP.md`.

**With the MK3, 5 V on pin 1, nothing else on the USB port**

1. 10 power cycles: the groovebox comes up each time. Note the seconds until the screens show something.
2. `SETTINGS`: test tone left and right, buffer 2 to 4, backlight, About shows the version and `/usr/local/bin`.
3. Settings are the same after a power cycle.
4. The first start with an empty card copies the demo songs. A deleted one stays deleted.
5. Play and change something, wait 5 s, pull the power. The changes are back. Then 20 times, also during `SAVE`.
6. `SHUT DOWN` with and without changes: the message stays, and a PC finds no errors on the card.
7. Without a card: `No card`, and playing works.
8. Start without the MK3 and plug it in after a minute. Pull its cable while a song plays and put it back.
9. On the serial console: `kill -SEGV` of `monad-pico` while **no** screen changes, and it comes back. The logs are there.
10. Type on the serial console during a start. It must start all the same.

**With a computer, nothing on pin 1.** For Windows 11, macOS and Linux:

11. The page is at `http://picosynth.local` and at `http://172.32.0.93`, without setting anything up, and the computer keeps
    its internet connection.
12. The sound card is there. Recording is clean for 10 minutes. A song keeps its tempo while nobody records.
13. The MIDI port plays all tracks.
14. `SSH`, `scp` and `adb shell`. What did not fit is in the output of `/etc/init.d/S50usbdevice restart`.
15. Files: upload 100 MB of samples while a song plays, download one, compare.
16. The computer sleeps and wakes up, and restarts.
