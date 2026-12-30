#!/bin/sh
# Runs image/overlay/usr/local/bin/usb-port on ordinary folders. Usage: usb_port_test.sh SCRIPT [SHELL]
set -u
script="$1"
shell="${2:-sh}"
dir="$(mktemp -d)"
watch=
trap '[ -z "$watch" ] || kill "$watch" 2>/dev/null; rm -rf "$dir"' EXIT
fail() { echo "FAILED ($shell): $*"; cat "$dir/gadget.log" "$dir/err" 2>/dev/null; exit 1; }

export PICOSYNTH_SYS="$dir/sys" PICOSYNTH_DR_MODE="$dir/dr_mode" PICOSYNTH_GADGET="$dir/gadget"
export PICOSYNTH_FOUND="$dir/found" PICOSYNTH_MK3_SECONDS=1 PICOSYNTH_COMPUTER_SECONDS=1
otg="$dir/sys/devices/platform/ff3e0000.usb2-phy/otg_mode"
udc="$dir/sys/class/udc/ffb00000.usb"
bus="$dir/sys/bus/usb/devices"
# Writes down in which mode the port was when it was called.
printf '#!/bin/sh\necho "$1 $(cat "%s")" >> "%s"\n' "$otg" "$dir/gadget.log" > "$dir/gadget"
chmod +x "$dir/gadget"

# As the kernel does: what is plugged in shows up only on the right side. "plugged" says what it is.
# It stands still meanwhile, or it could put back what was just taken away.
reset() {
    if [ -n "$watch" ]; then
        touch "$dir/stop"
        wait "$watch"
        rm "$dir/stop"
    fi
    rm -rf "$dir/sys" "$dir/found" "$dir/gadget.log"
    mkdir -p "$(dirname "$otg")" "$dir/sys/class/udc" "$bus/usb1"
    echo 1d6b > "$bus/usb1/idVendor"
    echo 0002 > "$bus/usb1/idProduct"
    echo peripheral > "$otg"
    echo "$1" > "$dir/plugged"
    printf 'otg\0' > "$dir/dr_mode"
    port &
    watch=$!
}
port() {
    while [ -d "$dir" ] && [ ! -e "$dir/stop" ]; do
        if [ "$(cat "$otg" 2>/dev/null)" = host ]; then
            rm -rf "$udc"
            if [ "$(cat "$dir/plugged")" = mk3 ]; then
                mkdir -p "$bus/1-1"
                echo 17cc > "$bus/1-1/idVendor"
                echo 1600 > "$bus/1-1/idProduct"
            fi
        elif [ -e "$otg" ]; then
            rm -rf "$bus/1-1"
            mkdir -p "$udc"
            [ "$(cat "$dir/plugged")" = computer ] && echo configured > "$udc/state" || echo "not attached" > "$udc/state"
        fi
        sleep 0.05
    done 2>/dev/null
}
run() { $shell "$script" "$@" 2> "$dir/err"; }

reset mk3
[ "$(run find)" = mk3 ] || fail "it did not find the MK3"
[ "$(cat "$otg")" = host ] || fail "the port is not a host with the MK3"
[ "$(cat "$dir/gadget.log")" = "stop peripheral" ] || fail "the gadget has to go before the port changes"

reset computer
[ "$(run find)" = computer ] || fail "it did not find the computer"
[ "$(cat "$otg")" = peripheral ] || fail "the port is not a device with the computer"
[ "$(tail -n 1 "$dir/gadget.log")" = "start peripheral" ] || fail "the gadget has to come after the port changed"

# Asked again, for example after a restart of the program: no change, or the computer would lose its connection.
calls="$(wc -l < "$dir/gadget.log")"
[ "$(run find)" = computer ] && [ "$(wc -l < "$dir/gadget.log")" -eq "$calls" ] || fail "it tried again after it had found it"

# Nothing there at first.
reset nothing
run find > "$dir/answer" &
sleep 3
[ ! -s "$dir/answer" ] || fail "it found something without anything there"
echo mk3 > "$dir/plugged"
wait $!
[ "$(cat "$dir/answer")" = mk3 ] || fail "it did not find an MK3 that was plugged in later"
[ "$(grep -c start "$dir/gadget.log")" -ge 1 ] || fail "it did not look for a computer"
[ -z "$(cut -d ' ' -f 1 "$dir/gadget.log" | uniq -d)" ] || fail "a start without a stop before the next one"

reset computer
run host || fail "host failed"
[ "$(cat "$otg")" = host ] || fail "host did not change the port"
run device || fail "device failed"
[ "$(cat "$otg")" = peripheral ] || fail "device did not change the port"

# An image for one side only.
printf 'host\0' > "$dir/dr_mode"
rm "$dir/gadget.log"
[ "$(run find)" = mk3 ] || fail "wrong answer with a port that is always a host"
! run device || fail "it says it changed a port that cannot change"
printf 'peripheral\0' > "$dir/dr_mode"
[ "$(run find)" = computer ] || fail "wrong answer with a port that is always a device"
[ ! -e "$dir/gadget.log" ] || fail "it touched the gadget although there is nothing to decide"

echo "usb_port_test ok ($shell)"
