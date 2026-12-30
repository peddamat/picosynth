#!/usr/bin/env bash
# For WSL on a Windows PC: runs the groovebox on the real MK3, with the sound coming out of the PC.
# Set-up, once: "The real MK3 on a Windows PC" in docs/BUILD_AND_TEST.md. Needs root for the USB device:
#
#   wsl -u root -e PATH/tools/mk3_on_pc.sh [more options of monad-pico-web]
#
# Its files are in ~/monad-data. End it with Ctrl+C before the MK3 is unplugged, or both screens may lock.
set -euo pipefail

[ "$(id -u)" = 0 ] || { echo "Run it as root: wsl -u root -e $(readlink -f "$0")"; exit 1; }
cd "$(dirname "$(readlink -f "$0")")/.."
owner=$(stat -c %U .)
home=$(getent passwd "$owner" | cut -d: -f6)
program="$home/picosynth-build/$(basename "$PWD")/desktop/monad-pico-web"
[ -x "$program" ] || { echo "Not built: $program (tools/check.sh quick)"; exit 1; }

if ! grep -qsx 17cc /sys/bus/usb/devices/*/idVendor; then
    "/mnt/c/Program Files/usbipd-win/usbipd.exe" attach --wsl --hardware-id 17cc:1600
fi
modprobe -a hid_generic usbhid

data="$home/monad-data"
mkdir -p "$data"/{SAMPLES,PROJECTS,SOUNDS,EXPORT,PATTERNS,BUNDLES,MARKS}
exec "$program" --mk3 --pipe-audio "'$PWD/tools/play_on_windows.py'" \
    --samples "$data/SAMPLES" --projects "$data/PROJECTS" --sounds "$data/SOUNDS" --export "$data/EXPORT" \
    --patterns "$data/PATTERNS" --bundles "$data/BUNDLES" --marks "$data/MARKS" --settings "$data/picosynth.conf" \
    --factory presets/samples --demos demos "$@"
