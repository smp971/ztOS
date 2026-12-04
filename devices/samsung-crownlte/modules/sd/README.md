# Crown microSD host

This module provides the tested SM-N960F SD slot through an isolated copy of
the pinned Linux 7.1 DesignWare core. `prepare-crownlte-sd.py` verifies source
hashes and applies `core.patch`; the in-kernel MMC driver is retained.

The board setup follows the original Crown DT and Samsung GPL controller,
clock and regulator descriptions. It restores its owned clock/rail/GPIO state
on removal. The accepted path uses a 4-bit legacy bus at 6.5 MHz, PIO and
32 KiB maximum requests. Extended Exynos timeout encoding is required;
the generic timer encoding stopped reads before any data arrived. Bounded
PIO requests also prevent long transfers exceeding their read deadline.

`read_only=1` is the default. It sets card write protection before discovery
and rejects write/program/erase requests, including raw MMC requests. The
accepted installed phone explicitly uses `read_only=0` after a temporary-file
write/fsync/readback/deletion test and a clean, unmounted FAT check.

Build against the exact kernel's generated configuration and symbol exports:

```sh
python3 scripts/prepare-crownlte-sd.py --kernel-source "$K" --output "$SD"
make -C "$K" O="$O" ARCH=arm64 KCONFIG_NOSILENTUPDATE=1 M="$SD" modules
```

The loader verifies the hardware kit and module identity. Keep the resulting
source bundle, configuration, build recipe and metadata in the private
build-input repository. BOOT changes are unnecessary for this module.

The installed FAT32 card is mounted at `/media/sdcard`; Files → home has an
`SD card` shortcut. The mount follows its block device and uses noexec,
nosuid/nodev and errors=remount-ro. Stop `SD card mount` in Devices & Services
before removing the card. The default public mount is read-only; the accepted
phone has a separate read-write configuration. FAT32 is hardware-tested;
exFAT, NTFS and other filesystem/card combinations are not accepted here.
