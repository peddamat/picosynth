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
- **Start:** `/etc/init.d/S99picosynth` starts `monad-pico --mk3` and restarts it if it fails. `S99picosynth stop` ends it,
  `touch /userdata/no_autostart` keeps it off. Logs: `/tmp/picosynth.log`, `.first` (first failure) and `.old`.
- **U-Boot (`monad-pico-uboot.config`, `uboot-ignore-serial.patch`):** takes no input from the serial line and has no `=>`
  prompt, so noise on `UART2` cannot stop the boot. **Not yet tried on the board.**
- **USB (`dts-usb-host.patch` & `S50usbdevice`):** `--usb-mode host` (default for device use) sets
  `&usbdrd_dwc3` to `dr_mode = "host"`. Pass `--usb-mode peripheral` to boot with **network (NCM), a 48 kHz
  stereo sound card, MIDI and ADB, all named `picosynth`,** over USB-C so you can verify Part 1
  (`boardtest`) and listen to Luckfox audio on your PC speakers with no UART adapter or external
  sound card. On Windows, open `mmsys.cpl` → **Recording** → **picosynth** →
  **Properties** → **Listen** → check **Listen to this device**, then run
  `/usr/local/bin/boardtest sound` over ADB. `--usb-mode otg` starts the same way, but the port can become a
  host while running (`echo host > /sys/devices/platform/ff3e0000.usb2-phy/otg_mode`). That works with
  the MK3 and has not been tried with a PC yet: part 4 of `boardtest/README.md` tests it. (`S98hosttest` also supports unattended Part 2 host-mode
  logging to `/userdata/host_test.txt` when armed with `/userdata/run_host_test`.)

- **`usb-mode.sh`** changes the mode of a board that runs our image already, without flashing. It is copied to the
  board and run there: `bash usb-mode.sh otg`, `peripheral` or `host`.

## Building

### Option A: GitHub Actions (recommended — clean Ubuntu 22.04 host)

Run the **image** workflow (`Actions → image → Run workflow`) and download the
`monad-pico-nand-host` artifact (`update.img` and individual partition images).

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
