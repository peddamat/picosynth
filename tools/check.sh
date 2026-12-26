#!/usr/bin/env bash
# Builds and tests with short output, for coding agents. The full output goes to a log, named when a step fails.
# One compile and one full test run at a time on the whole PC, because it has little RAM. Linux and WSL only.
#
#   tools/check.sh quick [TEST...]   desktop build, then all tests or the named ones
#   tools/check.sh one TEST [ARG...] desktop build, then one test program with arguments (app_test undo)
#   tools/check.sh full              everything a pull request needs: desktop, tsan, arm and the ARMv8 check
#   tools/check.sh screens [DIR]     pictures of the views as PNG files
#   tools/check.sh ci PR             waits for the CI of a pull request. Run it in the background
set -uo pipefail
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
unset CC CXX CFLAGS CXXFLAGS LDFLAGS
cd "$(dirname "$0")/.."
build="$HOME/picosynth-build"
out="$build/$(basename "$PWD")"
logs="$out/logs"
mkdir -p "$logs"

usage() { sed -n '4,9s/^# *//p' "$0"; exit 2; }

step() {  # name, command...
    local name=$1 log start=$SECONDS
    shift
    log="$logs/${name// /-}.log"
    if "$@" > "$log" 2>&1; then
        echo "ok   $name $((SECONDS - start))s"
    else
        echo "FAIL $name $((SECONDS - start))s, log: $log"
        grep -E 'FAILED|error:|Error |\*\*\*|WARNING: ThreadSanitizer|Timeout' "$log" | head -15
        echo "--- last lines"
        tail -8 "$log"
        return 1
    fi
}

compile() {  # preset
    [ -f "$out/$1/build.ninja" ] || step "$1 configure" cmake --preset "$1" || return 1
    step "$1 build" flock "$build/.compile.lock" nice cmake --build --preset "$1" -j3
}

arm_tests() {  # test...
    local t
    for t in "$@"; do
        echo "== $t"
        QEMU_CPU=cortex-a7 qemu-arm "$out/arm/$t" || return 1
    done
}

full() {
    local p rc=0 a b c n
    for p in desktop tsan arm; do compile "$p" || return 1; done
    exec 8> "$build/.test.lock"
    flock 8
    step "desktop tests" ctest --preset desktop -j2 & a=$!
    step "arm tests 1" arm_tests app_test ring_test demo_test & b=$!
    step "arm tests 2" arm_tests audio_test sample_test ui_test & c=$!
    wait $a || rc=1
    step "tsan tests" setarch -R ctest --preset tsan || rc=1
    wait $b || rc=1
    wait $c || rc=1
    n=$(arm-linux-gnueabihf-objdump -d "$out/arm/boardtest/boardtest" | grep -cE "vmaxnm|vminnm|vrint|vsel")
    echo "ARMv8 instructions in boardtest (must be 0): $n"
    [ "$n" = 0 ] || rc=1
    return $rc
}

screens() {  # folder
    local dir=$1
    mkdir -p "$dir"
    step "ui_test pictures" "$out/desktop/ui_test" "$dir" || return 1
    python3 - "$dir" <<'PY' || return 1
import pathlib, struct, sys, zlib

def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

for ppm in pathlib.Path(sys.argv[1]).glob("*.ppm"):
    magic, width, height, _, pixels = ppm.read_bytes().split(None, 4)
    assert magic == b"P6"
    w, h = int(width), int(height)
    rows = b"".join(b"\0" + pixels[y * w * 3:(y + 1) * w * 3] for y in range(h))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    ppm.with_suffix(".png").write_bytes(png + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))
    ppm.unlink()
PY
    echo "PNG files in $dir:"
    ls "$dir" | tr '\n' ' '
    echo
}

ci() {  # pull request number
    local run
    gh pr checks "$1" --watch --interval 30 > "$logs/ci.log" 2>&1
    if gh pr checks "$1" > "$logs/ci.log" 2>&1; then
        echo "CI of #$1 passed"
        return 0
    fi
    grep -vw -e pass -e skipping "$logs/ci.log"
    for run in $(grep -w fail "$logs/ci.log" | grep -oE 'runs/[0-9]+' | cut -d/ -f2 | sort -u); do
        gh run view "$run" --log-failed > "$logs/ci-$run.log" 2>&1
        echo "--- $logs/ci-$run.log"
        grep -E 'FAILED|error( [A-Z]+[0-9]+)?:|\*\*\*|Timeout' "$logs/ci-$run.log" | cut -c1-250 | head -15
    done
    return 1
}

mode=${1:-}
[ $# = 0 ] || shift
case $mode in
    quick)
        compile desktop || exit 1
        filter=()
        [ $# = 0 ] || filter=(-R "^($(IFS='|'; echo "$*"))\$")
        step "tests" ctest --preset desktop -j3 --no-tests=error "${filter[@]}" ;;
    one)
        [ $# -ge 1 ] || usage
        compile desktop || exit 1
        step "$1" "$out/desktop/$1" "${@:2}" ;;
    full)
        if full; then echo "FULL RUN PASSED"; else echo "FULL RUN FAILED"; exit 1; fi ;;
    screens)
        compile desktop || exit 1
        screens "${1:-$out/screens}" ;;
    ci)
        [ $# = 1 ] || usage
        ci "$1" ;;
    *) usage ;;
esac
