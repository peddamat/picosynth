#!/usr/bin/env bash
# Build the minimal MONAD-PICO SPI NAND Buildroot image for Luckfox Pico Mini B.
# Clones LuckfoxTECH/luckfox-pico at a pinned commit, applies our BoardConfig, kernel fragment,
# minimal Buildroot defconfig, USB host DTS patch, and rootfs overlay (including boardtest),
# then builds U-Boot, kernel, Buildroot rootfs, SPI NAND partition images, and update.img.
set -euo pipefail

LUCKFOX_SDK_COMMIT="824b817f889c2cbff1d48fcdb18ab494a68f69d1"
LUCKFOX_SDK_TARBALL_URL="https://github.com/LuckfoxTECH/luckfox-pico/archive/${LUCKFOX_SDK_COMMIT}.tar.gz"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

SDK_DIR="${REPO_ROOT}/build-sdk"
OUT_DIR="${REPO_ROOT}/build-image"
# The "arm" preset's folder if it exists, so a stale build-arm is not picked up.
BOARDTEST_BIN="${HOME}/picosynth-build/$(basename "${REPO_ROOT}")/arm/boardtest/boardtest"
[ -f "${BOARDTEST_BIN}" ] || BOARDTEST_BIN="${REPO_ROOT}/build-arm/boardtest/boardtest"
USB_MODE="host"

while [ $# -gt 0 ]; do
    case "$1" in
        --sdk-dir) SDK_DIR="$2"; shift 2 ;;
        --out-dir) OUT_DIR="$2"; shift 2 ;;
        --boardtest) BOARDTEST_BIN="$2"; shift 2 ;;
        --usb-mode) USB_MODE="$2"; shift 2 ;;
        -h|--help)
            cat <<EOF
Usage: $0 [--sdk-dir DIR] [--out-dir DIR] [--boardtest PATH] [--usb-mode host|peripheral|otg]
EOF
            exit 0
            ;;
        *) echo "Unknown argument: $1" >&2; exit 1 ;;
    esac
done

if [ "${USB_MODE}" != "host" ] && [ "${USB_MODE}" != "peripheral" ] && [ "${USB_MODE}" != "otg" ]; then
    echo "ERROR: --usb-mode must be 'host', 'peripheral' or 'otg' (got '${USB_MODE}')" >&2
    exit 1
fi

if [ ! -f "${BOARDTEST_BIN}" ]; then
    echo "ERROR: boardtest binary not found at ${BOARDTEST_BIN}" >&2
    echo "Build build-arm/boardtest/boardtest first, or pass --boardtest PATH." >&2
    exit 1
fi

echo "==> Preparing Luckfox SDK at ${SDK_DIR} (commit ${LUCKFOX_SDK_COMMIT})"
STAMP_FILE="${SDK_DIR}/.monad_sdk_commit"
if [ ! -f "${STAMP_FILE}" ] || [ "$(cat "${STAMP_FILE}")" != "${LUCKFOX_SDK_COMMIT}" ]; then
    TARBALL="${SDK_DIR}.tar.gz"
    mkdir -p "$(dirname "${SDK_DIR}")"
    # Resumable archive download avoids git pack timeouts on this multi-GB SDK.
    curl -fL -C - --retry 10 --retry-delay 5 -o "${TARBALL}" "${LUCKFOX_SDK_TARBALL_URL}"
    rm -rf "${SDK_DIR}"
    mkdir -p "${SDK_DIR}"
    tar -xzf "${TARBALL}" --strip-components=1 -C "${SDK_DIR}"
    rm -f "${TARBALL}"
    echo "${LUCKFOX_SDK_COMMIT}" > "${STAMP_FILE}"
fi

# Preserve pristine patched files so incremental runs are idempotent.
DTS_REL="sysdrv/source/kernel/arch/arm/boot/dts/rv1103g-luckfox-pico-mini.dts"
CPUFREQ_REL="sysdrv/source/kernel/drivers/cpufreq/rockchip-cpufreq.c"
BR_DEFCONFIG_REL="sysdrv/tools/board/buildroot/luckfox_pico_defconfig"
for rel in "${DTS_REL}" "${CPUFREQ_REL}"; do
    if [ ! -f "${SDK_DIR}/${rel}.orig" ]; then
        cp "${SDK_DIR}/${rel}" "${SDK_DIR}/${rel}.orig"
    else
        cp "${SDK_DIR}/${rel}.orig" "${SDK_DIR}/${rel}"
    fi
done

echo "==> Installing MONAD-PICO board config, kernel fragment, and minimal Buildroot defconfig"
BOARD_CFG_DST="${SDK_DIR}/project/cfg/BoardConfig_IPC/BoardConfig-monad-pico-nand.mk"
cp "${SCRIPT_DIR}/BoardConfig-monad-pico-nand.mk" "${BOARD_CFG_DST}"
ln -sf "project/cfg/BoardConfig_IPC/BoardConfig-monad-pico-nand.mk" "${SDK_DIR}/.BoardConfig.mk"

cp "${SCRIPT_DIR}/monad-pico.config" "${SDK_DIR}/sysdrv/source/kernel/arch/arm/configs/monad-pico.config"
cp "${SCRIPT_DIR}/monad_pico_defconfig" "${SDK_DIR}/${BR_DEFCONFIG_REL}"

# If Buildroot was already unpacked in an incremental build, update its configs/ copy too.
for cfgdir in "${SDK_DIR}"/sysdrv/source/buildroot/buildroot-*/configs; do
    if [ -d "${cfgdir}" ]; then
        cp "${SCRIPT_DIR}/monad_pico_defconfig" "${cfgdir}/luckfox_pico_defconfig"
    fi
done

echo "==> Applying UP CONFIG_PREEMPT kernel patch (fail-fast check)"
patch -d "${SDK_DIR}" -p1 --dry-run < "${SCRIPT_DIR}/kernel-preempt-up.patch"
patch -d "${SDK_DIR}" -p1 < "${SCRIPT_DIR}/kernel-preempt-up.patch"

if [ "${USB_MODE}" != "peripheral" ]; then
    echo "==> Applying USB ${USB_MODE} mode DTS patch (fail-fast check)"
    patch -d "${SDK_DIR}" -p1 --dry-run < "${SCRIPT_DIR}/dts-usb-${USB_MODE}.patch"
    patch -d "${SDK_DIR}" -p1 < "${SCRIPT_DIR}/dts-usb-${USB_MODE}.patch"
else
    echo "==> Keeping USB peripheral mode in DTS (--usb-mode peripheral)"
fi

echo "==> Preparing rootfs overlay with init scripts and boardtest"
OVERLAY_DST="${SDK_DIR}/project/cfg/BoardConfig_IPC/overlay/overlay-monad-pico"
rm -rf "${OVERLAY_DST}"
mkdir -p "${OVERLAY_DST}/usr/local/bin"
cp -a "${SCRIPT_DIR}/overlay/." "${OVERLAY_DST}/"
chmod 755 "${OVERLAY_DST}"/etc/init.d/S*
install -m 755 "${BOARDTEST_BIN}" "${OVERLAY_DST}/usr/local/bin/boardtest"

echo "==> Building U-Boot, kernel, and minimal Buildroot rootfs (skipping camera media/app)"
# Buildroot rejects PATH entries containing whitespace (e.g. Windows Program Files on WSL2).
CLEAN_PATH=""
IFS=':' read -r -a _path_parts <<< "${PATH}"
for _p in "${_path_parts[@]}"; do
    case "${_p}" in
        ""|*" "*|*$'\t'*) continue ;;
    esac
    CLEAN_PATH="${CLEAN_PATH:+${CLEAN_PATH}:}${_p}"
done
export PATH="${CLEAN_PATH}"

# Rockchip's bundled toolchain wrappers and kernel 5.10 scripts invoke `#!/usr/bin/env python`.
if ! command -v python >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1; then
    SHIM_DIR="${SDK_DIR}/.monad-bin"
    mkdir -p "${SHIM_DIR}"
    ln -sf "$(command -v python3)" "${SHIM_DIR}/python"
    export PATH="${SHIM_DIR}:${PATH}"
fi
(
    cd "${SDK_DIR}"
    ./build.sh sysdrv
)

echo "==> Verifying required kernel config options"
KERNEL_CFG=""
for candidate in \
    "${SDK_DIR}/sysdrv/source/objs_kernel/.config" \
    "${SDK_DIR}/sysdrv/source/kernel/.config"; do
    if [ -f "${candidate}" ]; then
        KERNEL_CFG="${candidate}"
        break
    fi
done
if [ -z "${KERNEL_CFG}" ]; then
    echo "ERROR: could not locate built kernel .config" >&2
    exit 1
fi

REQUIRED_SYMBOLS=(
    "CONFIG_PREEMPT=y"
    "CONFIG_CPU_FREQ_DEFAULT_GOV_PERFORMANCE=y"
    "CONFIG_SND_USB_AUDIO=y"
    "CONFIG_HID=y"
    "CONFIG_HIDRAW=y"
    "CONFIG_USB_HID=y"
    "CONFIG_USB_XHCI_HCD=y"
    "CONFIG_USB_DWC3=y"
    "CONFIG_USB_DWC3_DUAL_ROLE=y"
    "CONFIG_IKCONFIG_PROC=y"
)
missing=0
for sym in "${REQUIRED_SYMBOLS[@]}"; do
    if ! grep -qx "${sym}" "${KERNEL_CFG}"; then
        echo "ERROR: required kernel option missing from ${KERNEL_CFG}: ${sym}" >&2
        missing=1
    fi
done
if [ "${missing}" -ne 0 ]; then
    exit 1
fi
echo "    All ${#REQUIRED_SYMBOLS[@]} required kernel options verified in ${KERNEL_CFG}"

echo "==> Packaging SPI NAND partition images and update.img"
(
    cd "${SDK_DIR}"
    ./build.sh firmware
    ./build.sh updateimg
)

echo "==> Collecting output images into ${OUT_DIR}"
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}"
cp -a "${SDK_DIR}/output/image/." "${OUT_DIR}/"
ls -lh "${OUT_DIR}"
