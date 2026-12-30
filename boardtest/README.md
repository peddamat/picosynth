# Board test for the Luckfox Pico Mini B

Part 1 needs only the USB cable to your PC. Part 2 turns the USB port around and needs your UART
adapter. Part 3 checks the Maschine MK3. Part 4 checks whether the USB port can change sides while running. Send back
`/tmp/boardtest.txt` after each part.

## Part 1: speed, memory and timing (about 3 minutes, no wiring)

The board runs its normal Luckfox Buildroot system. Nothing is installed or changed. If yours
has no system yet, flash Luckfox's Buildroot image for the Pico Mini B first. The CPU is set
to full speed during the test and back afterwards.

1. Connect the Luckfox to your PC with USB-C.
2. Give the PC's "Remote NDIS" network adapter the fixed address `172.32.0.100`, mask `255.255.0.0`. Our own images from
   25 December 2026 on hand out the address themselves.
3. In a terminal, in the folder with `boardtest` (password `luckfox`):

```
scp -O boardtest root@172.32.0.93:/tmp/
ssh root@172.32.0.93 "chmod +x /tmp/boardtest && /tmp/boardtest"
```

If SSH refuses the connection, use ADB (Google's platform-tools): `adb push boardtest /tmp/`, then `adb shell "chmod +x /tmp/boardtest && /tmp/boardtest"`.

### What the largest patterns cost

Takes a few seconds, and needs neither a card nor the MK3.

```
/tmp/boardtest patterns
```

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

## Part 3: the Maschine MK3 (about 15 minutes)

`boardtest mk3` measures the screens, lights one button after the other for you to press, then checks knobs, touch
strip and pads, asks ten questions about colours and lights, and plays sound while the screens run. It follows what
you do, so nobody has to type. It sends the MK3 pictures and light reports only, and never touches its firmware.

### Know this first

- The power warnings of part 2 apply. Do its steps 1 and 2 (serial console, multimeter) before this part.
- The MK3 works on USB power, so on the powered hub it needs no power supply of its own. With one, its lights and
  screens may be brighter. Note which you used, because some questions are about brightness.
- **Do not unplug anything or cut the power while the screens change, and never use `kill -9`.** Half a screen
  transfer locks both screens until the MK3 is power-cycled. `Ctrl-C` is safe.
- If a screen stays frozen: stop the program, unplug the MK3 (and its power supply), wait 5 seconds, plug it in.

### 1. Copy the programs while the board is still on the PC

In host mode there is no network, so copy first. In WSL or a terminal, in the folder with the two programs:

```
scp -O boardtest monad-pico root@172.32.0.93:/root/
ssh root@172.32.0.93 "chmod +x /root/boardtest /root/monad-pico && /root/boardtest usb"
```

The `drivers` line must say `hid yes, hidraw yes, usb sound yes, usb host yes`, and `preempt` must be `yes`. If not,
the board does not run our image: stop here and send the output.

Put a microSD card in the slot before the next start if you have one. The report is then also saved on it.

### 2. Switch to host mode and connect

As in part 2, step 3, but with the MK3 on the hub instead of a USB sound device, and headphones or speakers on the MK3
turned **down**. Log in on the serial console (115200 baud) and run:

```
/root/boardtest usb
```

It must list `17cc:1600 480 Mbit/s`. If the port mode is still `peripheral`, `luckfox-config` did not take effect.

### 3. The guided test

```
/root/boardtest mk3
```

Follow the left screen. For the buttons, press the one that is **lit**, even if the screen names another one: that is
how a wrong light is found. If nothing is lit or nothing happens, wait 10 seconds and it goes on.
The report is in `/tmp/boardtest.txt`, which is gone after a restart, and on the card as `boardtest-mk3.txt`.

### 4. The groovebox itself

```
/root/monad-pico --mk3 2>&1 | tee /tmp/groovebox.txt
```

It says every 5 seconds if there were new dropouts. Play for a few minutes with several tracks and all four views, then
stop it with `Ctrl-C`.

| If | Then try |
|---|---|
| Red and blue are swapped | `--bgr565` |
| Pictures are torn or shifted, but the first full one was right | `--no-rle` |
| Sound drops out | `--periods 3`, then `4` |
| Lights behave oddly | `--no-btn-leds` |
| A control does the wrong thing | `--dump-hid`, and send the lines for that control |

Three questions only you can answer here: does short text stand above its knob, can one hand reach `SHIFT` + `LOCK`,
and does the sound feel immediate when you hit a pad?

### What to send back

`boardtest-mk3.txt` (or `/tmp/boardtest.txt`), `/tmp/groovebox.txt`, whether the MK3 had its own power supply, and
anything that looked or felt wrong. A photo of both screens helps.

To go back, choose `peripheral` in `luckfox-config`, power off, and only then reconnect the PC.

## Part 4: can the USB port change sides while running? (about 10 minutes)

picosynth is meant to find out by itself whether a PC or an MK3 is on its USB port. For that the port has to change
between host and device without a restart. The kernel has a switch for it. With the MK3 it worked 10 of 10 times
(24 December 2026, `docs/HARDWARE.md`). It also worked 10 of 10 times with a Windows PC
(25 December 2026).
`boardtest role` changes the port 10 times each way and measures how long the PC or the MK3 takes to answer.

### Know this first

- **The PC and the 5 V supply on pin 1 must never be connected at the same time.** In step 2 the PC powers the board
  and pin 1 stays empty. In step 3 it is the other way round.
- `usb-mode.sh` changes one word in the board's boot partition, as `luckfox-config` does. It checks the result and puts
  the old contents back if something is wrong. **Do not cut the power while it runs** (a few seconds). If the board does
  not start afterwards, flash the image again with `RKDevTool` and the `BOOT` button.
- Connect the serial console if you can (part 2, step 1). Its ground may stay connected to the PC, its 5 V / 3V3 pin
  stays empty.

### 1. Prepare the board, on the PC

The board has to run our image, be connected to the PC and be in `peripheral` mode. In a terminal, in the main folder of
the repository, with `boardtest` copied into it:

```
scp -O boardtest image/usb-mode.sh root@172.32.0.93:/root/
ssh root@172.32.0.93 "chmod +x /root/boardtest && touch /userdata/no_autostart && bash /root/usb-mode.sh otg"
```

(Images from 25 December 2026 on are `otg` already. For older ones, take the files of this folder from commit `d4bc090`.)

The last line must say `USB mode from the next start on: otg`. If it says `ERROR`, stop and send the output. Otherwise:

```
ssh root@172.32.0.93 reboot
```

After about 20 seconds the board must be back at the same address. If it is not, use the serial console.

### 2. With the PC

```
ssh root@172.32.0.93 "/root/boardtest role"
```

The PC loses the board and finds it again 10 times, so **the SSH connection will hang or break. The test goes on.**
Windows may play its USB sounds. Wait two minutes, then read the report. If the board does not answer, unplug it, wait 5
seconds and plug it in again: the report is still there.

```
ssh root@172.32.0.93 "cat /root/boardtest-role.txt"
```

### 3. With the MK3

1. `ssh root@172.32.0.93 poweroff`, then **unplug the PC**.
2. Connect the MK3 to the Luckfox's USB-C port with the USB-C to USB-A adapter.
3. Now turn on 5 V on pin 1 (ground on pin 2). It has to be enough for both, 2 A or more.
4. Log in on the serial console and run:

```
/root/boardtest role
cat /root/boardtest-role.txt
```

The MK3's lights and screens may change each time. No pictures are sent, so its screens cannot get stuck. At the end
the port stays a host, and `/root/monad-pico --mk3` can be started.

When you are done, let the groovebox start by itself again: `rm /userdata/no_autostart`, then `reboot`.

### What to send back

Both reports, and whether the PC or the MK3 showed anything odd. The last lines say what it means:

| `RESULT` | Meaning |
|---|---|
| `the role can be changed while running` | Good, also if it says that only `debugfs` works |
| `the role changes, but with the problems above` | It works, but not every time |
| `the role changes, but nothing answered` | Check the cable, then run it again |
| `the role can NOT be changed reliably` | The kernel needs a change first. Its messages are in the report |

### Afterwards

In this mode the board starts as a device, so everything that needs a PC works as before. For the MK3, run
`echo host > /sys/devices/platform/ff3e0000.usb2-phy/otg_mode` after each start, or go back to a fixed mode with
`bash /root/usb-mode.sh host` or `peripheral` and a restart.

## Build it yourself

```
cmake -S . -B build-board -DMONAD_DESKTOP=OFF -DMONAD_TESTS=OFF -DMONAD_BOARDTEST=ON -DCMAKE_TOOLCHAIN_FILE=cmake/arm-cortex-a7.cmake
cmake --build build-board
```

It adds Plaits and Clouds (MIT), TinySoundFont (MIT), MSFA (Apache 2.0) and TinyALSA (BSD).
