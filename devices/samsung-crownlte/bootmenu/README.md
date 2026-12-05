# Experimental Note9 boot selector

This is a **prototype, not a hardware-accepted dual boot release**.
It is not enabled by the standard image build, installer or device layer.
Prototype 4 is installed for testing. Default ztOS boot and Samsung dynamic-tree
capture passed with the earlier prototypes. The menu became visible after the
DECON global/window shadow-update request was added, but button selection did
not work. The corrected selector reads GPA0/GPA2 at their Exynos9810 offsets
after the ETC1 bank and uses the board's fixed 26 MHz counter frequency:
Samsung's bootloader does not initialize `CNTFRQ_EL0`. Font scale and prefix
spacing now agree. Physical button selection and internal Android boot are
still pending. No Android partition layout changes are needed.

Prototype 4's live trace confirmed raw `CNTFRQ_EL0=0`, the fixed 26 MHz
frequency, an 8.000-second menu wait and a completed DECON shadow update.
That boot selected the default ztOS; no Android handoff was attempted.

Recovery logs show clean storage shutdown and an explicit session command to
reboot to recovery after a sensor-hub failure. They do not demonstrate a kernel
panic or hardware-watchdog reset. A later prototype-1 ztOS boot ran for over
eight hours with the hub ready and home/4G registration. Sensor-hub cold-start
reliability remains a separate issue.

The selector embeds the accepted ztOS Linux 7.1 Image and device tree together
with the original internally installed LineageOS 24 / Android 17 kernel and
ramdisk. Only the Android kernel is compressed. The native ARM64 prototype
build is 43,231,248 bytes, below the 57,671,680-byte BOOT partition limit.
Decompression reproduced the original Android kernel SHA-256. Five native
tests cover malformed input, output boundaries, section parsing and the DECON
window/trigger and Crown key/clock policies. This does **not** establish Android boot.

The proposed controls are **Volume down → ztOS**, **Volume up → LineageOS**,
then **Power → start**. ztOS is the default after eight seconds; the menu has a
30-second maximum wait. It only reads GPIO inputs and never writes storage.

Android requires the current Samsung bootloader's dynamic device tree,
including its boot arguments and memory configuration. The selector captures
the original arm64 `x0` before setup, validates the Crown identity and Android
boot arguments, and patches only the initrd addresses. It deliberately refuses
Android if this preflight fails, rather than substituting a historical tree.
The original Samsung DT table is retained in the outer BOOT. The existing
recovery watchdog remains armed. RECOVERY, SYSTEM, VENDOR, EFS and RADIO are
never replaced by this tooling.

## Prepare and compile

The preparation tool requires the exact recorded original Android BOOT and
accepted ztOS BOOT hashes. Other images are rejected. Device boot payloads and
build outputs belong in the **private build-input repository**, not this tree.

```sh
python3 devices/samsung-crownlte/bootmenu/prepare.py \
  --loader-repo /path/to/clean/s9plus-checkout \
  --ztos-boot /private/crownlte-ci.img \
  --ztos-dtb /private/crownlte-ci.dtb \
  --android-boot /private/original-BOOT.img \
  --ztos-source "$PWD" \
  --output /private/new-bootmenu-stage

# Native ARM64 build; this only creates a file, never installs it.
cd /private/new-bootmenu-stage
sh build.sh
```

In the first ztOS boot, Samsung supplied the dynamic FDT at `0x8a000000` and
the Android-tree preflight returned valid. The build gate keeps the relocated
loader, BSS and stack below that address. The same kernel/module identity,
Wi-Fi, home/4G registration and persistent kit were confirmed after startup.
The FAT32 SD card also mounted automatically read/write after the reboot.
These observations do not establish that the Android handoff works.

The loader checkout must be clean at
`bcee6014fc2e44a4c4f1c34bca0a880d4b543ec3`. The output directory must not exist.
The packer reuses the already accepted ztOS kernel rather than rebuilding it;
its module ABI and persistent kit therefore remain unchanged. Output includes
`payload.json`, `build-result.json` and `crownlte-dualboot.img`.

Remaining acceptance gates: visible menu and button selection, verified Samsung
tree capture, unchanged ztOS boot and peripherals, clean shared-F2FS shutdown,
internal Android boot, and a return from Android to ztOS. Keep the existing
recovery and a verified accepted ztOS BOOT available during these tests.

## Sources

- [uniLoader, pinned S9+ tree](https://github.com/SheroAbi/galaxy-s9plus-mainline-linux/tree/bcee6014fc2e44a4c4f1c34bca0a880d4b543ec3/bootloader/uniLoader), GPL-2.0.
- [Accepted DECON scanout/update sequence](https://github.com/SheroAbi/galaxy-s9plus-mainline-linux/blob/bcee6014fc2e44a4c4f1c34bca0a880d4b543ec3/src/gpu/drm/s9p/s9p-decon.c).
- Crown key banks and timer use the accepted Linux tree's
  `drivers/pinctrl/samsung/pinctrl-exynos-arm64.c` (`exynos9810_pin_banks0`)
  and `arch/arm64/boot/dts/exynos/exynos9810.dtsi` (`timer/clock-frequency`).
- Unmodified `puff.c` / `puff.h` by Mark Adler, zlib 1.3.1 commit
  [`51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf`](https://github.com/madler/zlib/tree/51b7f2abdade71cd9bb0e7a373ef2610ec6f9daf/contrib/puff).
  The original license is retained in `puff.h`. `setjmp.h` supplies GCC's
  freestanding builtins; `inflate.c` validates the fixed gzip envelope, bounds,
  consumed stream and output CRC32 before any kernel handoff.
