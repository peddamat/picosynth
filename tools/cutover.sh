#!/usr/bin/env bash
# Moves the WSL builds to ~/picosynth-build (Linux disk), with Ninja and ccache, then builds and tests.
# Safe to run again. Old build* folders are left alone.
# Run it from WSL, or from a Windows checkout with tools/cutover.cmd. Install the tools first:
#   sudo bash tools/cutover.sh --install
set -euo pipefail

if [ "${1:-}" = "--install" ]; then  # needs root
    apt-get update
    apt-get install -y cmake ninja-build ccache g++ git ripgrep universal-ctags pkg-config g++-arm-linux-gnueabihf qemu-user \
        libasound2-dev libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev
    exit 0
fi

# The system tools only: no Nix, devbox or Windows programs, and none of their flags.
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
unset CC CXX CFLAGS CXXFLAGS LDFLAGS
cd "$(dirname "$0")/.."

ccache --set-config max_size=5G
ccache --set-config "base_dir=$HOME"
ccache --set-config hash_dir=false
ccache --zero-stats >/dev/null

out="$HOME/picosynth-build/$(basename "$PWD")"
mkdir -p "$out"
times=()
step() {  # name, command...
    local name=$1 start=$SECONDS
    shift
    echo; echo "=== $name"
    "$@"
    times+=("$(printf '%-18s %5ss' "$name" $((SECONDS - start)))")
}

for p in desktop arm tsan; do
    step "$p configure" cmake --preset "$p"
    step "$p build" cmake --build --preset "$p"
done

step "desktop tests" ctest --preset desktop
step "tsan tests" setarch -R ctest --preset tsan
arm_tests() {
    local t
    for t in ring_test audio_test sample_test ui_test app_test demo_test; do
        echo "$t"
        QEMU_CPU=cortex-a7 qemu-arm "$out/arm/$t"
    done
}
step "arm tests" arm_tests
armv8=$(arm-linux-gnueabihf-objdump -d "$out/arm/boardtest/boardtest" |
    grep -cE "vmaxnm|vminnm|vrint|vsel" || true)

echo; echo "=== Done. Builds are in $out"
printf '%s\n' "${times[@]}"
echo "ARMv8 instructions in boardtest (must be 0): $armv8"
ccache --show-stats
[ "$armv8" = 0 ]
