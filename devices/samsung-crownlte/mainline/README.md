# Galaxy Note9 upstream Linux RAM probe

This target uses Linux `v7.4-rc6` and the upstream Galaxy S9 device tree.
The Note9 description adds the verified SM-N960F memory banks and firmware
reservations. The probe includes its own ARM64 initramfs and uses simpledrm,
the framebuffer console and the existing ramoops window. It does not depend
on the ztOS root filesystem.

Verified on SM-N960F on 7 December 2026. Linux `7.4-rc6` ran `/init`,
reported a 1440 × 2960 framebuffer through simpledrm, displayed the test
screen, and restarted automatically into the installed ztOS kernel. The
normal shutdown record was recovered from pstore after the restart.

Build on Linux with GNU Make, the requirements for building the Linux kernel,
and an ARM64 cross compiler with a static libc. Give the script a disposable
upstream source checkout and a separate build directory.

```sh
bash devices/samsung-crownlte/mainline/build-probe.sh /path/to/linux-7.4-rc6 /path/to/build
```

The outputs are `arch/arm64/boot/Image`,
`arch/arm64/boot/dts/exynos/exynos9810-crownlte.dtb` and `probe.sha256`,
relative to the build directory. The kernel leaves block devices and USB
disabled for this initial test. The initramfs checks `/dev/fb0`, prints the
result to the console and logs `CROWN_MAINLINE_PROBE` to the kernel log before
requesting a normal reboot 25 seconds later. The probe's reboot-mode node
selects the installed system, and ramoops saves a shutdown record.

Use the running kernel's ARM64 `kexec_load` interface with the matching DTB.
Use `systemctl kexec` from ztOS so its current exit ramfs detaches the writable
system image and its F2FS backing filesystem before handing off. Inspect the
old boot log in `/sys/fs/pstore` or `/var/lib/systemd/pstore` when ztOS returns.
A framebuffer device in the new kernel proves that Linux accepted its geometry.
Visible text also requires the panel controller to keep scanning that buffer
across the warm handoff.
