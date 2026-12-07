#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:?pass the upstream Linux v7.4-rc6 source directory}")
mkdir -p "${2:?pass a separate build directory}"
out=$(realpath "$2")
export ARCH=arm64 CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
test "$(make -s -C "$src" kernelversion)" = 7.4.0-rc6
test "$src" != "$out"
dt=arch/arm64/boot/dts/exynos/exynos9810-crownlte.dts
install -m644 "$here/exynos9810-crownlte.dts" "$src/$dt"
"${CROSS_COMPILE}gcc" -static -Os -Wall -Wextra -Werror "$here/probe-init.c" -o "$out/probe-init"
cat > "$out/initramfs.list" <<EOF
dir /dev 0755 0 0
nod /dev/console 0600 0 0 c 5 1
file /init $out/probe-init 0755 0 0
EOF
make -C "$src" O="$out" KCONFIG_ALLCONFIG="$here/probe.config" allnoconfig
"$src/scripts/config" --file "$out/.config" --set-str LOCALVERSION -crownlte-ram-test \
    --set-str INITRAMFS_SOURCE "$out/initramfs.list"
make -s -C "$src" O="$out" olddefconfig
for config in BLK_DEV_INITRD BINFMT_ELF DEVTMPFS DRM_SIMPLEDRM DRM_FBDEV_EMULATION FB_DEVICE FRAMEBUFFER_CONSOLE PSTORE_RAM PSTORE_CONSOLE POWER_RESET_SYSCON SYSCON_REBOOT_MODE VT_CONSOLE; do
    grep -qx "CONFIG_$config=y" "$out/.config" || { echo "Missing $config" >&2; exit 1; }
done
make -C "$src" O="$out" -j"${JOBS:-$(nproc)}" Image exynos/exynos9810-crownlte.dtb
(
    cd "$out"
    sha256sum arch/arm64/boot/Image "${dt%.dts}.dtb"
) > "$out/probe.sha256"
cat "$out/probe.sha256"
