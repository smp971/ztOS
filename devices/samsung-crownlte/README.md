# ztOS for Samsung Galaxy Note9

**0.2.3-BETA-1.3 · SM-N960F · crownlte · Exynos 9810 · Linux 7.1**

ztOS on the Galaxy Note9: the **ztMETRO** shell, native apps and the Python/Qt
SDK on Arch Linux ARM, with Panfrost graphics and a Crown-specific device layer.
The interface, touch, media audio, Wi-Fi, NFC and basic cellular registration
have been exercised on the phone. This remains an **experimental port**, with
separate hardware limitations rather than a finished daily-driver release.

This port targets the tested **SM-N960F with 6 GB RAM and 128 GB storage**.
Other Note9 variants and board revisions have not been accepted by this port.

**Jump to:** [Status](#status) · [SIM Toolkit](#sim-toolkit) ·
[Screenshots](#screenshots) ·
[Known quirks](#known-quirks) · [Builds](#builds) ·
[Storage and boot](#storage-and-boot) · [Source map](#source-map)

## Status

These entries describe the installed prototype and accumulated physical tests.
A successful CI build verifies compilation and packaging, not hardware behavior.
Detailed evidence and earlier bring-up stages are in [BRINGUP.md](BRINGUP.md).
Status updated **12 December 2026**.

| Component | State | What has been confirmed / what remains |
|---|---|---|
| Boot and interface | Works | Linux 7.1 Crown Binder/COMPAT kernel, ztMETRO and native apps; interface and touch physically confirmed with the matched hardware kit. |
| Upstream kernel RAM boot | Minimal probe verified | [Linux 7.4-rc6 RAM probe](mainline/README.md) reached userspace, displayed a 1440 × 2960 framebuffer console and restarted into ztOS. |
| UFS on Linux 7.4-rc6 | Read-only probe verified | The [peripheral probe](mainline/README.md#peripheral-probe) read the primary GPT and `USERDATA` F2FS signature on the 128 GB UFS disk. |
| USB on Linux 7.4-rc6 | CDC ACM and NCM verified | The [peripheral probe](mainline/README.md#peripheral-probe) sent status messages over `COM16`, leased an IPv4 address to Windows and replied to a host ping. |
| Battery gauge on Linux 7.4-rc6 | Voltage read verified | The [peripheral probe](mainline/README.md#peripheral-probe) read the MAX77705 cell voltage over I²C. |
| Mobian Trixie native RAM test | Systemd, Phoc and Phosh verified | The [Mobian RAM probe](mobian/README.md) booted a separate Mobian image with Crown Linux 7.1 and returned to ztOS on a timer. Touch remains pending in this mode. |
| Display and touch | Works | Bootloader framebuffer at 1440 × 2960, Crown Y771 touch and graphical navigation. Native panel takeover and suspend remain separate work. |
| Brightness | Software dimming confirmed | Settings → Display adjusts the composited image even with the bootloader framebuffer. OLED panel brightness control still requires native panel support. |
| GPU | Partial | Mali-G72 MC18 with Panfrost/GLES. A coherent private Mesa 26.2.6 bundle plus runtime-on policy stopped user-observed black frames during the accepted test. Kernel runtime-PM is not fully repaired. |
| Native utilities | Installed | Calculator, Calendar, Clock, Notes and Gallery render through Wayland shared-memory buffers on the Note9. Calendar and Notes save locally. Clock schedules daily alarms through the user systemd session. |
| Native WhatsApp | Installed, pairing pending | Opens from Start with the shared-memory renderer on the Note9. Engine and UI tests use simulated accounts. |
| USB administration | Partial | CDC-NCM network/DHCP, SSH and USB serial console work. NCM traffic stalled during the call session; serial remained usable and rebinding the gadget restored the link. |
| Internal storage | Works | Read-only base image with a separate 32 GiB ext4 writable overlay inside Android USERDATA; persistence tested. Settings has a storage page. |
| Wi-Fi and 4G failover | Works in the tested setup | HTTPS passed over Wi-Fi, over `rmnet0` after disconnecting Wi-Fi, and over the restored Wi-Fi connection. USB management stayed connected. |
| Bluetooth | Partial | Controller, discovery, LG FP3 pairing and audio tested. Extended reconnection and playback reliability still need work. |
| Speakers | Works, startup validation pending | User-confirmed media tones and interface audio. PipeWire capture failure isolation and saved-call-route protection are installed. |
| Microphone | Works, startup validation pending | Local recording/playback physically confirmed. The microphone node is present after audio recovery; independent cold-start readiness still needs testing. |
| SIM and cellular | Partial | Primary SIM detection, PIN unlock and home/4G registration tested. Recovery restored the SIM and 4G registration after `CRASH_EXIT` without a phone reboot. PIN management and scoped APN controls have regression coverage. Live PIN changes and extended network reliability remain pending. |
| Voice calls | Basic use accepted | Two-way SIM-call audio on earpiece and speaker, clear return to earpiece, and usable touch/proximity after hangup physically confirmed. Matched VSS startup and routing fixes are installed and persistent; cold boot, incoming calls and extended reliability still need acceptance. |
| SMS | Unvalidated | The modem interface exposes SMS operations; end-to-end delivery has not been accepted. |
| NFC | Works for tag reading | Physical NFC tag detection confirmed with the Crown initialization correction. |
| S Pen | Partial | Repeated pen/finger use confirmed after the recovery fix. Devices and Services shows the driver's sample count and peak pressure. Pressure-sensitive drawing, docking and longer cold-start tests remain. |
| Sensors | Partial | Live sensor streams, proximity and the Sensors app tested. The hub can still need a recovery-to-system cycle. |
| Haptics | Works | Physical vibration and OSIAL requests confirmed. |
| Notification LED | Works | Red, green and blue physically confirmed. |
| Battery and charging | Partial | Gauge reporting and requested 1 A current limits tested. Suspend, idle consumption and continuous thermal behavior need more validation. |
| Power key and menu | Basic use accepted | Short Power screen-off/wake with working touch, and the 900 ms hold menu with Cancel physically confirmed. Power off/Restart use systemd; the actual shutdown/reboot menu actions still need acceptance. |
| SCORE | Partial | Native integer/fractional arithmetic tests passed; not a general application acceleration release. |
| microSD | FAT32 read/write accepted | The 128 GB card mounts at `/media/sdcard`; Files access physically confirmed. Read/fsync/write/readback/deletion, filesystem checks, reader restart and mounting after a full reboot passed. About 3.1 MB/s in the accepted legacy PIO mode; other filesystems remain separate tests. |
| Rear flashlight | Works | Stock S2MPB02 GPIO torch path; physical light and on/off through the shell's Flashlight tile confirmed. The matched module/service also started under the new Binder kernel. |
| Front and main rear cameras | Works in ztCamera | [Native RAW capture and ztCamera](../../camera/README.md#note9-front-and-primary-rear-cameras). Live preview, facing switch and autofocus verified on both sensors. |
| Camera video audio | Encoder verified | MP4 with AAC sound and silent mode passed with an isolated test audio source. The Camera menu controls whether recording uses the microphone. |
| Telephoto / iris / GNSS | Unvalidated | See [IRIS.md](IRIS.md) for the iris sensor. |
| Waydroid | Basic use accepted | Android 13 boots with Binder, ARM32 vendor compatibility, DHCP/DNS and Panfrost/GLES. Android Settings works with touch after the Note9 compact portrait geometry correction. Other apps and Android audio/camera/calls need separate validation. |
| Suspend / RTC | Screen-off and awake alarms accepted | The experimental backend entered AP sleep but woke before the RTC alarm. Automatic suspend stays disabled. See [SLEEP.md](SLEEP.md). |
| Internal Android dual boot | Prototype under test | Default ztOS boot, dynamic Samsung tree capture and a visible menu passed. The fixed 26 MHz timer and panel update are confirmed; physical selection and internal Android boot remain unaccepted. |

## Voice calls

The accepted SIM-call test covers earpiece → speaker → earpiece with clear
speech in both directions. The phone remains usable after hangup and returns
to home/4G registration. Call audio and microphone routes return to Off; late
modem reports cannot recreate a terminated call or re-enable proximity.

Crown voice is enabled only with the matched rebuilt audio module and the
local `/etc/ztos/crown-voice-enabled` flag. Audio loads before the CP boots;
`crown-voice-firmware` then starts VSS while the networking broker completes
the CP handshake. It verifies the shared firmware-ready marker rather than
assuming a mailbox acknowledgement means voice PCM is ready. This startup
sequence and the route fix were exercised without rebooting the phone, and
the accepted files were saved into its existing persistent kit.

The Crown `CallAudio1` backend exposes earpiece/speaker controls only when VSS
and the CP are ready. Route changes rebuild the voice streams, fixing the
robotic voice reported after switching back from speaker. Mute commands use
the same modem broker as Phone; physical mute acceptance is still pending.
Bluetooth/headset call routing, incoming-call acceptance, VoLTE and a complete
cold-boot test remain separate work. Media Bluetooth acceptance does not prove
Bluetooth call audio.

## Android applications

**Start → Android** opens an SDK folder containing the Waydroid launcher
shortcuts, including Android Settings and Files. The list refreshes when
Android apps are installed or removed. Launches use the existing readiness and
visible-window checks. The folder is also included in new Crown base builds.

The accepted setup uses fixed **411 × 777 logical points**, matching the
Note9's **compact** portrait app area at host scale 3.5. The guarded composer
patch accepts this Crown geometry; reinstalling the recipe preserves it.
Changing display size or rotating Android windows still requires validation.
The current image is ARM64 Android 13 VANILLA; Google Play is not installed.

## SIM Toolkit

The system SDK application replaces the old standalone SIM PIN window. Its
interface and touch, including the PIN/APN pages, are physically confirmed.
It provides:

- **stare**: SIM, operator, registration, technology, mobile data and the active APN.
- **rețea**: separate CS/PS/EPS registration, reported LAC/TAC and cell ID, observation age and APN source.
- **semnal**: reported RSSI and a local graph; at most 720 samples, collected every 15 seconds while the app is open.
- **opțiuni**: explicit mobile-data/airplane controls, re-registration, PIN management and APN editing.

PIN entry uses a masked numeric keypad. Unlock, change, enable and disable each
require an explicit submission; codes are not saved or automatically retried.
The app closes after an observed successful unlock. PUK is identified without
sending PUK guesses. PIN-setting operations have simulated-transport and UI test
coverage; no real SIM PIN was changed or disabled during installation.

The APN selector reads the installed carrier database, shows the modem's active
profile, and supports automatic or manual configuration. Newly saved manual
profiles are scoped to the current SIM network. Saving/reconnecting asks for
confirmation. Existing APN contents and the mobile-data preference were retained
when the new app was installed.

The app is cellular management/diagnostics; operator-provided SIM Application
Toolkit applets and proactive STK commands are not implemented by this UI.
See [the app source and tests](../../apps/sim-toolkit/README.md).

## Screenshots

<img src="screenshots/sim-toolkit-preview.png" width="280" alt="SIM Toolkit SDK dashboard preview">

SDK preview with sample data. The live Note9 interface and touch were confirmed
separately on the installed application; this image contains no device identities.

## Known quirks

- **Graphics:** the installed Mesa/runtime-on compatibility policy is part of the working setup. Holding the GPU active can increase idle power use. A new base/kernel must be accepted with its matched graphics and peripheral configuration.
- **Audio:** restoring a saved Earpiece route had started a phantom DSP call at boot. The saved-state guard removes that transient control; a microphone failure also no longer kills the playback server. The complete cold-boot path still needs acceptance.
- **Phone navigation:** an ordinary Phone window used to retain the special call-over-lock input cover after returning to its keypad. The shell now releases it after the call outro while preserving the lock; native and live simulated-call regressions passed.
- **USB administration:** NCM can stop transferring while the phone and serial console remain responsive. Gadget rebinding recovered this session without a phone reboot; the transport fault still needs investigation.
- **Cellular:** PIN unlock and registration are separate states. The corrected VSS startup and earpiece/speaker test passed after an earlier failed experiment. Call teardown also keeps the phone usable after hangup. Extended call reliability and independent cold-boot acceptance remain pending. APN changes do not prove the reason for registration refusal.
- **Browser:** nested web scrolling and heavy/video playback still need work; hardware video decoding is not established.
- **Sensor hub:** live streams after a recovery-to-system cycle do not establish independent cold-start reliability.
- **microSD:** the accepted FAT32 card mounts at `/media/sdcard` with a Files → home → SD card shortcut. Stop **SD card mount** in Devices & Services before removal. The tested path uses conservative 6.5 MHz, 4-bit PIO; exFAT, NTFS and other card/filesystem combinations remain unaccepted.

## Builds

[Build Note9 (crownlte)](https://github.com/smp971/ztOS/actions/workflows/build-note9.yml)
runs regression tests and builds the base system on native ARM64 GitHub runners.
The private BOOT pipeline builds Linux, uniLoader and a Samsung BOOT container
using an explicit allowlist of verified private inputs. BOOT artifacts and their
logs stay in the private repository. Public source changes request the matching
BOOT source revision automatically; active private kernel builds finish before
the next queued request.

| Output | What it contains |
|---|---|
| `crownlte-root.img.gz` | Compressed 10 GiB Arch Linux ARM / ztOS base image, including SIM Toolkit and the Android folder. |
| `SHA256SUMS`, `BUILD-INFO.json` | File checksums, source commit, version, Arch input identity and the precise build scope. |
| `crownlte-ci.img` | Private experimental BOOT with radios stage, persistent-state support and recovery fallback. |
| BOOT config, DTB and verification report | Kernel configuration and structural checks against the private Crown references. |

The first system and BOOT builds passed. The workflows never install images on
a phone. A newly built BOOT still needs its **matching rebuilt peripheral kit**
and physical acceptance before installation. It is not a complete ready-to-flash
release, and the general S9 installer/prebuilt BOOT is not an accepted Note9 path.

See [CI.md](CI.md) for workflow behavior, artifact retention, private-input
handling and native build requirements. Fresh public CI images use the upstream
initial login `zerone` / `toor`; installed-device accounts remain local.

## Storage and boot

The tested phone's UFS user LUN reports **127,943,049,216 bytes**, corresponding
to the 128 GB model. Current ztOS storage is file-backed:

```text
Android USERDATA (F2FS)
└── /unencrypted/ztos/
    ├── crownlte-root.img                 base system, mounted read-only
    ├── crownlte-state.img                32 GiB ext4 writable overlay
    └── crownlte-connectivity-kit.tar.gz  matched hardware/userspace additions
```

ztOS is the default test system. Original Android partitions and the existing
Lineage Recovery remain available, with original BOOT/recovery references kept
locally. An optional [Lineage/ztOS menu prototype](bootmenu/README.md) has been
compiled separately and installed on the test phone. Default ztOS startup and
Samsung tree capture and menu display passed; **button selection and internal
Android boot remain unaccepted**. The menu is not enabled by the standard build.
Do not format USERDATA or replace partitions with a loop image. The storage
helper supports checked online growth of the state file; Settings → storage
shows the writable volume separately from the shared Android storage pool.

## Source map

| Path | Purpose |
|---|---|
| [`layer.sh`](layer.sh), [`vendor/ztos/`](vendor/ztos/) | Crown userspace policy and ztOSIAL device backends. |
| [`overlay/`](overlay/), [`tools/`](tools/) | Services, audio policy, SDK launchers, device helpers and diagnostics. |
| [`modules/nfc/`](modules/nfc/), [`modules/spen/`](modules/spen/), [`modules/torch/`](modules/torch/), [`modules/sd/`](modules/sd/), [`modules/rtc/`](modules/rtc/) | Optional Crown peripheral modules with kernel/configuration checks. |
| [`../../apps/sim-toolkit/`](../../apps/sim-toolkit/) | SDK SIM dashboard, signal history and explicit PIN/APN controls. |
| [`../../kernel/`](../../kernel/) | Device-tree generation and Crown touch/charging/kernel patches. |
| [`../../initramfs/`](../../initramfs/) | Loop-root/state setup and Crown shutdown/power helpers. |
| [`bootmenu/`](bootmenu/) | Experimental preboot selector for ztOS and the internally installed LineageOS. |
| [`../../scripts/ci/`](../../scripts/ci/) | Public system build and private BOOT input/build tooling. |
| [`tests/`](tests/), [`../../ztmetro/modemd/tests/`](../../ztmetro/modemd/tests/) | Interface, parser, UI, PIN, APN, call-state and input regressions. |

This work builds on [ztOS](https://github.com/Zerone-Laboratories/ztOS), its S9
layer and the pinned [S9+ mainline port](https://github.com/SheroAbi/galaxy-s9plus-mainline-linux).
Device dumps, accounts, EFS/calibration and vendor inputs are kept outside the
public source tree. Historical hardware measurements and acceptance limits
remain in [BRINGUP.md](BRINGUP.md).
