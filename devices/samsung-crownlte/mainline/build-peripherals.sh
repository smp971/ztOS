#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
src=$(realpath "${1:?pass upstream Linux v7.4-rc6 source}")
mkdir -p "${2:?pass a separate build directory}"
out=$(realpath "$2")
port=$(realpath "${3:?pass the pinned S9+ driver source directory}")
busybox=$(realpath "${4:?pass static ARM64 BusyBox with modprobe and blockdev}")
export ARCH=arm64 CROSS_COMPILE=${CROSS_COMPILE:-aarch64-linux-gnu-}
test "$(make -s -C "$src" kernelversion)" = 7.4.0-rc6
test "$src" != "$out"
LC_ALL=C "${CROSS_COMPILE}readelf" -h "$busybox" | grep -q AArch64
if LC_ALL=C "${CROSS_COMPILE}readelf" -l "$busybox" | grep -q INTERP; then
    echo 'BusyBox must be statically linked' >&2
    exit 1
fi

mod=$out/crown-drivers
stage=$out/ramfs
dt=arch/arm64/boot/dts/exynos
mkdir -p "$mod" "$stage/bin"
install -m644 "$here/"exynos9810-crownlte{,-peripherals}.dts "$src/$dt/"
install -m755 "$busybox" "$stage/bin/busybox"
install -m644 "$port/src/ufs/"{ufs-exynos9810.c,ufs-cal-9810.c,ufs-cal-9810.h} "$mod"
install -m644 "$port/src/soc/"{s9p-clkgate.c,s9p-max77705-muic.c,s9p-acpm.c,s9p-acpm.h} "$mod"
install -m644 "$port/src/usb/phy-exynos9810-usbdrd.c" "$mod"
sed -i 's/\r$//' "$mod/"*.[ch]
patch --batch -d "$mod" -p1 < "$here/exynos9810-acpm-probe.patch"
sed -i '/#include <linux\/init.h>/a #include <linux/module.h>' "$mod/s9p-clkgate.c"
printf '\nMODULE_DESCRIPTION("Exynos 9810 peripheral clock setup");\nMODULE_LICENSE("GPL");\n' >> "$mod/s9p-clkgate.c"
sed -i '/of_device_is_compatible(dev->of_node, "samsung,s6sy761")/c\	       (of_device_is_compatible(dev->of_node, "samsung,s6sy761") ||\n\t        of_device_is_compatible(dev->of_node, "samsung,s6sy771"));' "$mod/s9p-acpm.c"

python3 - "$src" <<'PY'
from pathlib import Path
import sys

src = Path(sys.argv[1])
edits = {
    'drivers/input/touchscreen/s6sy761.c': (
        '\t{ .compatible = "samsung,s6sy761", },\n',
        '\t{ .compatible = "samsung,s6sy771", },\n'),
    'drivers/ufs/host/Kconfig': (
        'config SCSI_UFS_VARIABLE_SG_ENTRY_SIZE\n',
        '\tdefault y\n'),
}
for name, (anchor, addition) in edits.items():
    path = src / name
    text = path.read_text()
    if anchor + addition in text:
        continue
    if text.count(anchor) != 1:
        raise SystemExit(f'Expected unique v7.4-rc6 source anchor in {name}')
    path.write_text(text.replace(anchor, anchor + addition, 1))
PY

if ! grep -Fq '/* S9P_I2C_TIMING */' "$src/drivers/i2c/busses/i2c-exynos5.c"; then
    patch --batch --forward -d "$src" -p1 < "$here/exynos9810-hsi2c.patch"
fi

cat > "$mod/Makefile" <<'EOF'
ccflags-y += -I$(srctree)/drivers/ufs/host
CFLAGS_s9p-acpm.o += -DCONFIG_S9P_ACPM -include $(src)/s9p-acpm.h
obj-m += crown-ufs.o s9p-clkgate.o s9p-max77705-muic.o s9p-acpm.o phy-exynos9810-usbdrd.o
crown-ufs-y := ufs-exynos9810.o ufs-cal-9810.o
EOF

sed -E '/# CONFIG_(BLOCK|MODULES|NET|USB_SUPPORT|WATCHDOG) is not set/d' "$here/probe.config" > "$out/peripherals.config"
cat "$here/peripherals.config" >> "$out/peripherals.config"
make -s -C "$src" O="$out" KCONFIG_ALLCONFIG="$out/peripherals.config" allnoconfig
"$src/scripts/config" --file "$out/.config" --set-str LOCALVERSION -crownlte-peripherals
make -s -C "$src" O="$out" olddefconfig
for setting in BINFMT_SCRIPT=y RD_GZIP=y MODULES=y BLOCK=y EFI_PARTITION=y \
    SCSI_UFS_VARIABLE_SG_ENTRY_SIZE=y SCSI_UFSHCD_PLATFORM=y USB_DWC3=m \
    USB_DWC3_GADGET=y USB_CONFIGFS_ACM=y USB_CONFIGFS_NCM=y INPUT_EVDEV=y \
    TOUCHSCREEN_S6SY761=m I2C_EXYNOS5=m I2C_CHARDEV=y NETDEVICES=y PACKET=y INET=y \
    S3C2410_WATCHDOG=y; do
    grep -qx "CONFIG_$setting" "$out/.config" || { echo "Missing CONFIG_$setting" >&2; exit 1; }
done

jobs=${JOBS:-$(nproc)}
make -C "$src" O="$out" -j"$jobs" Image modules exynos/exynos9810-crownlte-peripherals.dtb
make -C "$src" O="$out" M="$mod" -j"$jobs" modules
make -s -C "$src" O="$out" INSTALL_MOD_PATH="$stage" modules_install
make -s -C "$src" O="$out" M="$mod" INSTALL_MOD_PATH="$stage" modules_install
release=$(cat "$out/include/config/kernel.release")
depmod -b "$stage" "$release"
install -m755 "$here/probe-peripherals.sh" "$stage/init"

# The unprivileged builder stages a cpio with root ownership and a console node.
(
    cd "$stage"
    find bin init lib -type d -printf 'dir /%p 0755 0 0\n'
    find bin init lib -type f -printf "file /%p $stage/%p %m 0 0\n"
    printf 'dir /dev 0755 0 0\nnod /dev/console 0600 0 0 c 5 1\n'
) > "$out/peripherals.cpio.list"
"$out/scripts/gen_init_cpio" "$out/peripherals.cpio.list" | gzip -n > "$out/peripherals.cpio.gz.new"
mv "$out/peripherals.cpio.gz.new" "$out/peripherals.cpio.gz"
(
    cd "$out"
    sha256sum arch/arm64/boot/Image "$dt/exynos9810-crownlte-peripherals.dtb" peripherals.cpio.gz
) > "$out/probe.sha256"
cat "$out/probe.sha256"
