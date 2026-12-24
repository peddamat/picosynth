# Board test for the Luckfox Pico Mini B

Part 1 needs only the USB cable to your PC. Part 2 turns the USB port around and needs your UART
adapter. Send back `/tmp/boardtest.txt` after each part.

## Part 1: speed, memory and timing (about 3 minutes, no wiring)

The board runs its normal Luckfox Buildroot system. Nothing is installed or changed. If yours
has no system yet, flash Luckfox's Buildroot image for the Pico Mini B first. The CPU is set
to full speed during the test and back afterwards.

1. Connect the Luckfox to your PC with USB-C.
2. Give the PC's "Remote NDIS" network adapter the fixed address `172.32.0.100`, mask `255.255.0.0`.
3. In a terminal, in the folder with `boardtest` (password `luckfox`):

```
scp -O boardtest root@172.32.0.93:/tmp/
ssh root@172.32.0.93 "chmod +x /tmp/boardtest && /tmp/boardtest"
```

If SSH refuses the connection, use ADB (Google's platform-tools): `adb push boardtest /tmp/`, then `adb shell "chmod +x /tmp/boardtest && /tmp/boardtest"`.

### How long samples take to load

With the card in the board, this loads every WAV and SoundFont file twice, with and without its checksum. It changes
nothing on the card. Another folder can follow the command.

```
/tmp/boardtest files
```

## Part 2: the Luckfox as USB host

### Know this first

On the Pico Mini, the USB-C power pin, header pin 1 (`VBUS`) and the board's 5 V supply are the same
wire. There is no diode or switch between them (Luckfox schematic, "USB POWER IN"). So:

- 5 V on pin 1 also comes out of the USB-C port.
- **Never have two 5 V sources connected at once.** That means: never power pin 1 while the USB-C port
  is connected to a PC, or to a hub that feeds power backwards.

### 1. Check the serial console while the board is still on the PC's USB

In host mode this is the only way in, so make sure it works before switching.

| Luckfox header | UART adapter |
|---|---|
| Pin 4, `UART2_TX` | RX |
| Pin 5, `UART2_RX` | TX |
| Pin 2, `GND` | GND |
| nothing | 5V / 3V3 / VCC: leave it off |

The adapter must use 3.3 V signals. Open the port at 115200 baud, press Enter, and log in as `root`
with password `luckfox`. Do not go on until this works.

### 2. Check the hub with a multimeter

Plug the hub into its own power supply, and into nothing else. Measure the hub's cable that normally
goes to a PC, between its two outer contacts (5 V and GND).

- **Close to 0 V:** the hub is safe. Power the Luckfox from a separate 5 V supply, 1 A or more: +5 V to
  pin 1, ground to pin 2.
- **About 5 V:** the hub feeds power backwards. It will power the Luckfox by itself, so connect
  **nothing** to pin 1.

### 3. Switch to host mode

1. Files in `/tmp` disappear on restart, so first run `cp /tmp/boardtest /root/`.
2. On the serial console run `luckfox-config`, choose Advanced Options, USB, `host`, then exit.
3. Run `poweroff`, and unplug the USB-C cable from the PC.
4. Connect: Luckfox USB-C, USB-C to USB-A adapter (the "OTG" kind), hub cable, hub.
5. Plug a USB sound device into the hub. Then turn on the power as decided in step 2.
6. Log in on the serial console.

### 4. Run

```
/root/boardtest usb
/root/boardtest sound
```

`sound` plays quiet notes three times with different buffer sizes and counts dropouts. Keep the volume
low the first time. A sound device that only runs at 44.1 kHz plays slightly flat. That is expected.

To go back, choose `peripheral` in the same `luckfox-config` menu, power off, and only then reconnect
the PC.

## Build it yourself

```
cmake -S . -B build-board -DMONAD_DESKTOP=OFF -DMONAD_TESTS=OFF -DMONAD_BOARDTEST=ON -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-a7.cmake
cmake --build build-board
```

It adds Plaits and Clouds (MIT), TinySoundFont (MIT), MSFA (Apache 2.0) and TinyALSA (BSD).
