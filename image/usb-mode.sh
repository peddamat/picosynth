#!/bin/bash
# Runs on the board and sets what its USB port can be from the next start on, without flashing:
#   bash usb-mode.sh otg          host or device, changed while running
#   bash usb-mode.sh peripheral   device only, for a PC
#   bash usb-mode.sh host         host only, for the MK3
# luckfox-config does the work. Its menu has no "otg", and it writes the boot partition without checking the result.
set -u

mode="${1:-}"
case "$mode" in
host|peripheral|otg) ;;
*) echo "Usage: bash $0 otg|peripheral|host" >&2; exit 1 ;;
esac

boot=/dev/mtdblock3
before=/tmp/boot-before.img
functions=/tmp/luckfox-functions.sh
fail() { echo "ERROR: $*. Nothing was changed." >&2; exit 1; }

grep -q '^mtd3:.*"boot"' /proc/mtd || fail "/dev/mtdblock3 is not the boot partition of our image"
# luckfox-config would write to a card with four partitions instead.
[ ! -e /dev/mmcblk0p4 ] && [ ! -e /dev/mmcblk1p4 ] || fail "take the memory card out first"

# Everything before "Run" only defines functions.
sed '/^# -* Run -*$/,$d' /usr/bin/luckfox-config > "$functions" || fail "luckfox-config not found"
. "$functions"
[ "$(type -t luckfox_usb_app)" = "function" ] || fail "this luckfox-config is not the one of our image"

position() { fdtget -t i "$1" "/images/$2" data-position; }
# Prints the mode in the boot partition, or nothing if the partition is damaged.
check() {
    local head=/tmp/boot-head.dtb tree=/tmp/boot-tree.dtb size want
    dd if="$boot" of="$head" bs=2048 count=1 2>/dev/null
    size=$(fdtget -t i "$head" /images/fdt data-size) || return
    dd if="$boot" bs=2048 skip=1 count=$((size / 2048 + 1)) 2>/dev/null | head -c "$size" > "$tree"
    want=$(fdtget -t x "$head" /images/fdt/hash value | awk '{for (i = 1; i <= NF; i++) printf "%8s", $i}' | tr ' ' 0)
    [ "$(sha256sum < "$tree" | cut -d ' ' -f 1)" = "$want" ] || return
    fdtget -t s "$tree" /usbdrd/usb@ffb00000 dr_mode
}
kernel_sum() { tail -c "+$((kernel + 1))" "$1" | sha256sum; }

old=$(check)
[ -n "$old" ] || fail "cannot read the USB mode in the boot partition"
cat "$boot" > "$before" || fail "no room for a copy of the boot partition in /tmp"
kernel=$(position /tmp/boot-head.dtb kernel) || fail "no kernel in the boot partition"
echo "USB mode now: $old"

# luckfox-config refuses to start without this tool. Only its pin menu uses it, and our image does not have it.
command -v iomux > /dev/null || iomux() { :; }

# In a subshell, because luckfox-config exits on errors.
(luckfox_config_init && luckfox_usb_app "$mode") > /tmp/luckfox.log 2>&1
sync
echo 3 > /proc/sys/vm/drop_caches  # check the flash, not the copy in RAM

if [ "$(check)" != "$mode" ] || [ "$(kernel_sum "$boot")" != "$(kernel_sum "$before")" ]; then
    cat "$before" > "$boot"
    sync
    echo 3 > /proc/sys/vm/drop_caches
    grep -v -e '^\*' -e '^$' /tmp/luckfox.log >&2  # without the greeting of fdtdump
    if cmp -s "$before" "$boot"; then
        echo "ERROR: the change failed. The boot partition is as it was before." >&2
    else
        echo "ERROR: the change failed, and the old contents could not be restored." >&2
        echo "Do NOT restart or cut the power. The old contents are in $before" >&2
    fi
    exit 1
fi
rm -f "$before" "$functions"

# A board with an older image does not have these two yet.
if [ "$mode" = "otg" ]; then
    for script in S49usbrole S50usbdevice; do
        [ -f "$(dirname "$0")/$script" ] || continue
        cp "$(dirname "$0")/$script" /etc/init.d/ && chmod 755 "/etc/init.d/$script" && echo "Installed $script"
    done
    # S50usbdevice does what these two did.
    [ ! -f "$(dirname "$0")/S50usbdevice" ] || rm -f /etc/init.d/S55uac2 /etc/init.d/S90usb0
    [ -x /etc/init.d/S49usbrole ] || echo "WARNING: /etc/init.d/S49usbrole is missing. Copy it next to this script."
fi
sync
echo "USB mode from the next start on: $mode"
