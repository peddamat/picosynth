#!/bin/sh
# Runs image/overlay/etc/init.d/S99picosynth with a stand-in for monad-pico. Usage: start_script_test.sh SCRIPT [SHELL]
# The board's shell is BusyBox, so give "busybox sh" as SHELL where it is installed.
set -u
script="$1"
shell="${2:-sh}"
dir="$(mktemp -d)"
name="mpstand$$"  # its own, because the script looks for running programs by name. At most 15 letters
stop_all() {
    $shell "$dir/S99" stop >/dev/null 2>&1
    rm -rf "$dir"
}
trap stop_all EXIT
fail() { echo "FAILED ($shell): $*"; ls -l "$dir"; cat "$dir"/log* 2>/dev/null; exit 1; }

# The script calls itself, so the copy gets the shell to test in its first line.
{ echo "#!$(command -v ${shell%% *})$(expr "$shell" : '[^ ]*\( .*\)')"; tail -n +2 "$script"; } > "$dir/S99"
chmod +x "$dir/S99"
# It does what the file "do" says, and takes a moment to end, as the real one does to finish a screen transfer.
cat > "$dir/$name" <<STAND_IN
#!/bin/sh
echo "\$*" >> "$dir/starts"
echo "start \$(wc -l < "$dir/starts")"
trap 'sleep 0.3; echo closed >> "$dir/closed"; exit 0' TERM
case "\$(cat "$dir/do")" in
fail) exit 1 ;;
crash) kill -SEGV \$\$ ;;
done) exit 0 ;;
shut_down) exit 3 ;;
esac
while :; do sleep 0.05; done
STAND_IN
chmod +x "$dir/$name"

export PICOSYNTH_BIN="$dir/$name" PICOSYNTH_IMAGE_BIN="$dir/none" PICOSYNTH_OFF="$dir/off"
export PICOSYNTH_LOG="$dir/log" PICOSYNTH_PID="$dir/pid" PICOSYNTH_WAIT=0.1
starts() { [ -f "$dir/starts" ] && wc -l < "$dir/starts" || echo 0; }
until_true() {  # up to 10 s, because the PC may be busy
    n=0
    while ! eval "$1"; do
        n=$((n + 1))
        [ $n -lt 200 ] || fail "$2"
        sleep 0.05
    done
}
S99() { $shell "$dir/S99" "$@"; }
# In place of usb-port: says what the file "port" says, once there is one.
cat > "$dir/usb-port" <<STAND_IN
#!/bin/sh
echo "\$1" >> "$dir/asked"
until [ -e "$dir/port" ]; do sleep 0.05; done
cat "$dir/port"
STAND_IN
chmod +x "$dir/usb-port"
export PICOSYNTH_USB_PORT="$dir/usb-port"
echo mk3 > "$dir/port"

echo run > "$dir/do"
touch "$dir/off"
S99 start
sleep 0.3
[ "$(starts)" -eq 0 ] || fail "it started with the off switch set"
[ "$(cat "$dir/asked")" = find ] || fail "with the off switch set nobody looks after the port"
rm "$dir/off"

S99 start
until_true '[ "$(starts)" -eq 1 ]' "it did not start"
[ "$(cat "$dir/starts")" = "--mk3 --require-mount" ] || fail "wrong options"
S99 start
sleep 0.3
[ "$(starts)" -eq 1 ] || fail "it started a second one"

S99 stop || fail "stop reported an error"
[ "$(cat "$dir/closed")" = closed ] || fail "stop did not wait until the program had closed the screens"
[ ! -e "$dir/pid" ] || fail "the pid file is still there"
S99 stop || fail "stop with nothing running reported an error"

echo fail > "$dir/do"
S99 start
until_true '[ "$(starts)" -ge 5 ]' "it did not start a failing program again"
grep -q '^start 2$' "$dir/log.first" || fail "the log of the first failure is not kept"
grep -q 'exit status 1' "$dir/log.first" || fail "the log does not say how it ended"
S99 stop || fail "stop reported an error while the program was failing"
now="$(starts)"
sleep 0.4
[ "$(starts)" -eq "$now" ] || fail "it was started again after stop"

rm "$dir/starts"
echo crash > "$dir/do"
S99 start
until_true '[ "$(starts)" -ge 1 ]' "it did not start after stop"
echo run > "$dir/do"
until_true '[ -f "$dir/log.first" ] && grep -q "^start" "$dir/log" 2>/dev/null' "it did not start again after a crash"
grep -q 'exit status 139' "$dir/log.first" || fail "the crash is not in the log"
S99 stop || fail "stop reported an error after a crash"

rm "$dir/starts"
echo done > "$dir/do"
S99 start
until_true '[ "$(starts)" -eq 1 ] && [ ! -e "$dir/pid" ]' "it did not end with the program"
sleep 0.3
[ "$(starts)" -eq 1 ] || fail "it was started again after it ended by itself"

rm "$dir/starts"
echo shut_down > "$dir/do"
export PICOSYNTH_POWEROFF="touch $dir/off_now"
S99 start
until_true '[ -e "$dir/off_now" ]' "SHUT DOWN did not switch off"
sleep 0.3
[ "$(starts)" -eq 1 ] && [ ! -e "$dir/pid" ] || fail "it was started again after SHUT DOWN"

rm "$dir/starts" "$dir/port"
echo run > "$dir/do"
S99 start
sleep 0.5
[ "$(starts)" -eq 0 ] || fail "it did not wait for the MK3 or a computer"
S99 stop || fail "stop reported an error while it was waiting"
[ ! -e "$dir/pid" ] || fail "it is still waiting after stop"
S99 start
echo computer > "$dir/port"
until_true '[ "$(starts)" -eq 1 ]' "it did not start for a computer"
[ "$(cat "$dir/starts")" = "--web --port 80 --require-mount" ] || fail "wrong options for a computer"
S99 stop || fail "stop reported an error with a computer"

echo "start_script_test ok ($shell)"
