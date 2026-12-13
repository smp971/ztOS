# Mobian native RAM probe for the Galaxy Note9

This probe starts the installed Mobian Trixie userspace using the matching
Crown Linux 7.1 `Image` and live Note9 device tree. It protects the UFS block
devices in read-only mode, mounts the `USERDATA` F2FS and Mobian ext4 image
read-only, and gives Mobian a temporary writable overlay in RAM.

The probe expects an installed arm64 Mobian Phosh system at
`/unencrypted/ztos/mobian-trixie/rootfs.img` inside `USERDATA`. The adjacent
`setup.state` reads `Mobian Phosh installed`. The image contains systemd,
Phosh, Phoc and the Mobian test user at UID 1000.

Build the external initramfs on Linux with `dtc`, `cpio`, `readelf`, Python 3,
and a static ARM64 BusyBox with `blockdev`, `losetup` and `switch_root`.

```sh
bash devices/samsung-crownlte/mobian/build-ram-probe.sh \
  /private/crown-7.1/Image /private/crown-live.dtb /path/to/busybox /private/mobian-ram
```

The generated `Image`, `crownlte.dtb` and `mobian.cpio.gz` are inputs to
ARM64 `kexec` with `--dtb` and `--initrd`. Use the clean ztOS exit ramfs for
the handoff. The loader tree requests the normal ztOS boot mode for a hardware
watchdog reset. The matched Crown 7.1 image forces its embedded command line.
Use the matching kernel config and a separate test copy to select diagnostic
arguments such as `systemd.log_target=kmsg systemd.log_level=debug loglevel=8`.

```sh
python3 devices/samsung-crownlte/mobian/force-test-cmdline.py \
  /private/crown-7.1/Image /private/crown-7.1/crownlte-ci.config \
  /private/mobian-ram.cmdline /private/crown-7.1/Image-mobian-test
```

Give `build-ram-probe.sh` this test `Image` for the diagnostic run.

The test requests native DRM and libinput in Phoc. It reports `CROWN_MOBIAN`
milestones to pstore and sends status lines to the `crown-mobian-ram` USB
serial device. A systemd timer requests a normal restart at 135 seconds, and
the initramfs also schedules a 155-second fallback. Any changes made in Mobian
during this RAM test are volatile.

The touchscreen check runs in the initramfs and in the Mobian session. It
reports the Y771 device-tree binding, I²C driver, evdev node and userspace
classification separately. Keep ACPM enabled when testing the Y771 rails.
The earlier `initcall_blacklist=s9p_acpm_init` profile is useful for isolating
boot and graphics and disables the kernel path used for touch power recovery.

The first SM-N960F test reached Mobian's arm64 systemd as PID 1 with the
storage read-only. The journal ended during early systemd initialization.
The same Mobian userspace started its base services as a systemd container
on the running Crown kernel.

A later native test with `initcall_blacklist=s9p_acpm_init` reached systemd
services and ran both Phoc and Phosh on DRM `card0`. The serial log identified
Debian 13, `mobian-phosh-base` 0.5.3, and PID 1 as systemd. The reboot timer
fired at 135 seconds and ztOS returned. This run isolated the ACPM startup
path. The probe did not report a Y771 input device, so touch remains pending.

## Building a Debian ztMETRO probe

`build-ztmetro.sh` builds ztMETRO against a private libdrm, Pixman and wlroots
prefix and renders sample screens offscreen. Use an isolated Debian Trixie
build environment with the C compiler, Meson, Ninja, pkg-config, and the DRM,
GBM, EGL, libinput, libseat, Cairo, Pango and librsvg development libraries.
Use the Trixie backports for Wayland, wayland-protocols and libxkbcommon.
The tested source combination is libdrm 2.4.134, Pixman 0.46.4 and wlroots 0.20.2.

```sh
bash devices/samsung-crownlte/mobian/build-ztmetro.sh \
  /src/libdrm-2.4.134 /src/pixman-0.46.4 /src/wlroots-0.20.2 /tmp/ztmetro-trixie
```

The executable lands in `bin/`, its private libraries in `prefix/lib/`, and
the offscreen renders in `screens/`. The build and sample screens were verified
in an isolated Debian Trixie x86-64 environment. Native AArch64 runtime, DRM
input and the Crown phone services still need testing in Mobian.
