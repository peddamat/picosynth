#!/bin/sh
# Runs image/overlay/etc/init.d/S50usbdevice on ordinary folders. Usage: usb_script_test.sh SCRIPT [SHELL]
# Only the script is tested: whether the kernel and the computers accept the result needs the board.
set -u
script="$1"
shell="${2:-sh}"
dir="$(mktemp -d)"
trap 'rm -rf "$dir"' EXIT
fail() { echo "FAILED ($shell): $*"; find "$dir" | sort; cat "$dir/log"; exit 1; }

export PICOSYNTH_CONFIGFS="$dir/cfg" PICOSYNTH_SYS="$dir/sys" PICOSYNTH_FFS="$dir/ffs"
export PICOSYNTH_DR_MODE="$dir/dr_mode" PICOSYNTH_CPUINFO="$dir/cpuinfo" PICOSYNTH_ADBD="$dir/adbd" PICOSYNTH_DHCP_CONF="$dir/udhcpd.conf"
G="$dir/cfg/usb_gadget/rockchip"

# Stand-ins for everything that would touch this computer. They only write down what they were asked.
mkdir -p "$dir/bin" "$dir/servers" "$dir/ffs/adb" "$dir/sys/class/udc" "$G/os_desc"
for tool in ifconfig mount udhcpd start-stop-daemon; do
    printf '#!/bin/sh\necho "%s $*" >> "%s"\n' "$tool" "$dir/log" > "$dir/bin/$tool"
done
printf '#!/bin/sh\nexit 0\n' > "$dir/bin/mountpoint"
# udhcpd stays, as on the board, and leaves no pid file. Each one is a file with its process id as the name.
cat >> "$dir/bin/udhcpd" <<END
echo x >> "$dir/started"
touch "$dir/servers/\$((1000 + \$(wc -l < "$dir/started")))"
END
cat > "$dir/bin/pidof" <<END
#!/bin/sh
[ "\$1" = udhcpd ] && [ -n "\$(ls "$dir/servers")" ] && ls "$dir/servers" | tr '\n' ' '
END
printf '#!/bin/sh\nfor pid; do rm "%s/$pid" || exit 1; done\n' "$dir/servers" > "$dir/bin/kill"
printf '#!/bin/sh\n' > "$dir/bin/sleep"
chmod +x "$dir"/bin/*
# "busybox sh" would use its own tools before those in PATH, so they become functions there.
{
    for tool in ifconfig mount udhcpd start-stop-daemon mountpoint pidof kill sleep; do
        name="$(echo "$tool" | tr - _)"
        [ "$name" = "$tool" ] && echo "$tool() { \"$dir/bin/$tool\" \"\$@\"; }"
    done
    sed "s|start-stop-daemon|\"$dir/bin/start-stop-daemon\"|" "$script"
} > "$dir/S50"
echo "Serial		: 1234abcd" > "$dir/cpuinfo"
: > "$dir/log"
run() { $shell "$dir/S50" "$@" >> "$dir/log" 2>&1; }
servers() { ls "$dir/servers" | wc -l; }
linked() { for f in "$G"/configs/b.1/f[0-9]; do [ -L "$f" ] && basename "$(readlink "$f")"; done | tr '\n' ' '; }

run start || fail "a host is an error"
[ ! -e "$G/configs" ] || fail "a host gets a gadget"

touch "$dir/sys/class/udc/ffb00000.usb"
printf 'otg\0' > "$dir/dr_mode"
run start || fail "the start with a port that can be both is an error"
[ ! -e "$G/configs" ] || fail "it did not leave the port to usb-port"
export PICOSYNTH_PORT=device
run start || fail "start failed"
[ "$(linked)" = "ncm.usb0 uac2.gs0 midi.gs0 " ] || fail "without adbd: $(linked)"
[ "$(cat "$G/UDC")" = ffb00000.usb ] || fail "it is not on the port"
grep -q '^ifconfig usb0 172.32.0.93 ' "$dir/log" || fail "no address"
grep -q '^udhcpd ' "$dir/log" || fail "no address for the computer"
[ "$(cat "$G/strings/0x409/product")" = picosynth ] || fail "wrong name"
cat "$G/functions/ncm.usb0/host_addr" "$G/functions/ncm.usb0/dev_addr" > "$dir/mac"
[ "$(grep -cxE '0[26](:[0-9a-f]{2}){5}' "$dir/mac")" -eq 2 ] || fail "bad network addresses"
[ "$(sort -u "$dir/mac" | wc -l)" -eq 2 ] || fail "both ends have the same network address"

lines="$(wc -l < "$dir/log")"
run start || fail "a second start failed"
[ "$(tail -n +$((lines + 1)) "$dir/log" | grep -c udhcpd)" -eq 0 ] || fail "a second start did it all again"

run stop || fail "stop failed"
[ "$(cat "$G/UDC")" = none ] || fail "stop left it on the port"
[ "$(servers)" -eq 0 ] || fail "stop left udhcpd running"
run stop || fail "a second stop failed"

# What usb-port does until it finds something. One udhcpd that stayed in every round once used up the board's memory.
for round in 1 2 3; do
    : > "$G/UDC"
    run start || fail "start failed in round $round"
    [ "$(servers)" -eq 1 ] || fail "$(servers) times udhcpd after the start in round $round"
    [ "$round" -eq 2 ] || run stop || fail "stop failed in round $round"  # and once without a stop
done
[ "$(servers)" -eq 0 ] || fail "udhcpd is still running after all rounds"

# With adbd. A real UDC reads back empty after "none".
: > "$G/UDC"
printf '#!/bin/sh\n' > "$dir/adbd"
chmod +x "$dir/adbd"
touch "$dir/ffs/adb/ep1"
run start || fail "start after stop failed"
[ "$(linked)" = "ncm.usb0 uac2.gs0 midi.gs0 ffs.adb " ] || fail "with adbd: $(linked)"

# A controller that refuses everything: it has to give up, not to go on for ever.
rm "$G/UDC"
mkdir "$G/UDC"
! run start || fail "it says that a refused gadget works"
grep -q 'refuses the gadget' "$dir/log" || fail "no word about a refused gadget"

# One that takes two functions: ADB has to go first, then MIDI.
rmdir "$G/UDC"
sed "s|if put \"\$udc\" \"\$G/UDC\" 2>/dev/null; then|if [ \$n -le 3 ] \&\& put \"\$udc\" \"\$G/UDC\"; then|" "$dir/S50" > "$dir/S50few"
cmp -s "$dir/S50" "$dir/S50few" && fail "the test does not fit the script any more"
$shell "$dir/S50few" start >> "$dir/log" 2>&1 || fail "it gave up although two functions fit"
[ "$(linked)" = "ncm.usb0 uac2.gs0 " ] || fail "with room for two: $(linked)"

echo "usb_script_test ok ($shell)"
