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

## Peripheral probe

This separate image loads the Note9 UFS controller, USB device controller
and Y771 touchscreen in sequence. It uses the same framebuffer and reboot
path as the minimal probe and carries its own initramfs. The UFS check sets
the discovered UFS disks and their partitions read-only before reading the
GPT signature and the F2FS magic on the verified `USERDATA` partition.
The USB check exposes a CDC ACM serial endpoint for status messages. The
touchscreen check waits for evdev events while the test screen is visible.

The first SM-N960F peripheral test on 7 December 2026 detected a
127,943,049,216-byte UFS LUN and read the primary GPT and the F2FS signature
without mounting a partition. The USB controller appeared, but gadget bind
failed because the ACM function was absent from the configuration. The
touchscreen test stopped before an input result. ztOS was available again
after the test.

On 8 December 2026, the corrected ACM function bound to `10c00000.usb` and
the host configured the gadget. Windows enumerated the CDC ACM interface as
`COM16`. The Y771 module loaded with the Exynos AutoV9 timing and IRQ polling
fallback, but the log ended while waiting for an input device after requesting
touchscreen power recovery. The phone returned to ztOS. The installed kernel
also recorded a timeout on its first Y771 probe and subsequently registered the
touchscreen after retrying.

A subsequent run on 8 December verified status message delivery over `COM16`
using the separate USB logger. ACPM found MFD channel 2 with the same ring
addresses as the installed kernel. The last status was `Waiting for touch
input device`. The log did not record an LDO power cycle or a registered input
device before ztOS returned.

The fourth run confirmed the Y771 I²C client at `0-0048`. The last kernel
marker followed the write that signals the first ACPM request. The log did not
record an ACPM reply, an LDO power cycle or a registered touchscreen. ztOS
returned after the test.

The next diagnostic build reads the LDO35 register first, then attempts power
recovery if that read succeeds. It polls the shared SRAM reply queue directly
and validates the firmware's ring indices. The probe allows 36 seconds for
the input device to register. The ACPM reply and touch events still need
verification on the phone.

Use the [pinned S9+ driver sources](https://github.com/SheroAbi/galaxy-s9plus-mainline-linux/tree/bcee6014fc2e44a4c4f1c34bca0a880d4b543ec3),
the same upstream Linux version, `patch`, `depmod`, and an ARM64 static BusyBox
with `modprobe`, `blockdev`, `timeout` and the standard shell applets.

```sh
bash devices/samsung-crownlte/mainline/build-peripherals.sh \
  /path/to/linux-7.4-rc6 /path/to/peripheral-build /path/to/s9plus /path/to/busybox
```

Pass the resulting `Image`, `exynos9810-crownlte-peripherals.dtb` and
`peripherals.cpio.gz` to `kexec` with `--dtb` and `--initrd`. Use the
verified Crown exit ramfs for the handoff. The probe reports `CROWN_PERIPHERALS`
in pstore and returns through the normal reboot mode. Keep the USB cable
connected and tap the screen when the touch prompt appears.
