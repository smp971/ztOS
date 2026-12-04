# Note9 functional bring-up

## microSD FAT32 read/write acceptance: 2026-12-05

The earlier SD prototype recognized the card but used the generic DesignWare
timeout encoding. Exynos uses separate timer-extension bits; the Crown driver
now installs the extended timer callbacks from Linux 7.1's Exynos driver. This
first enabled repeatable sector/partition-table reads on 2 December. The USB
connection then disappeared before filesystem mounting was completed.

On 5 December the phone was accessible with the same kernel/configuration in
a later boot. The temporary old module file was empty and its checksum guard
rejected it; it was rebuilt from the retained source and synced before use.
At the initial one-bit/400 kHz test speed, larger reads exhausted their deadline
after roughly 5 KiB. A 4-bit legacy bus at 6.5 MHz and 32 KiB maximum PIO
requests passed an 8 MiB sequential read at about 3.1 MB/s without new errors.

The inserted 128 GB SDXC card has one FAT32 partition, approximately 116 GiB.
It mounted at `/media/sdcard`, and the user confirmed existing files/folders
open in Files. A 64 KiB temporary file was written as the graphical user,
fsynced, read back byte-for-byte and deleted. The FAT checker reported only an
old dirty marker and the corresponding primary/backup boot-sector difference.
After retaining a 1 KiB metadata checkpoint, the standard FAT utility cleared
that marker. Verification confirmed only boot-sector byte 65 changed, the
backup was unchanged, and an unmounted read-only FAT check returned clean with
the original file/cluster counts. No formatting or user-file repair was done.

The source is a Crown board wrapper plus a checksum-pinned patch to Linux's
MMC core, prepared by `scripts/prepare-crownlte-sd.py`. Read-only mode remains
the default and blocks data writes and media-programming requests before I/O.
The accepted phone explicitly enables read/write. Native tests cover extended
timer encoding, read-only request rejection and module/configuration identity.
The loader uses the existing complete matched-kernel guard as well.

The reader service and device-bound FAT mount were installed with a udev rule.
Stopping the mount, restarting only the SD reader, automatic remount and a
second temporary-file write/readback/deletion test passed. The mount follows
device removal and is managed after local filesystems to avoid a startup-order
cycle. Kernel/module/configuration checks, the enabled service, mount policy
and Files shortcut are saved in the existing kit; source/build inputs stay in
the private repository. No phone reboot was performed for this update.

Mounted read/write capacity is about 110 GiB free. Audio, modem/home/4G,
flashlight, Waydroid and IAL services stayed active. A full cold boot, physical
hot removal/reinsertion and exFAT/NTFS/other card combinations remain separate
acceptance tests. Use Devices & Services → SD card mount → Stop before removal.

## Phone window blocking shell navigation: 2026-12-02

After the voice-call acceptance, the user reported a shell crash while the
dialer remained visible. Live inspection found the original compositor process
still running, greetd active, the modem idle/home/4G and no recent coredump,
GPU fault or OOM kill. Closing only the idle Phone window restored navigation;
the user confirmed Start and normal navigation returned without a reboot.

The call-end path assumed the Phone window would unmap after its outro. An
ordinary Phone window instead returns to its keypad/history and stays mapped,
leaving the compositor's special call-over-lock input cover in place. The
shell now remembers the terminal call notification and releases that cover
once Phone removes its call backdrop and no call remains active. A fresh call
or emergency dialer resets the end latch; cleanup preserves the screen lock.

Native compilation, backend-cleanup/launch checks and a compiled regression
against the actual compositor cleanup function passed. A live local fake-call
test then verified that an ordinary Phone window stays alive while its special
cover and lock marker are removed. It sent no modem call. Only the graphical
session was restarted to apply the new binary; CP/audio and the phone boot ID
were preserved. This fixes a separate shell-window lifecycle bug from the
earlier modem call-state resurrection.

## SIM-call audio and teardown acceptance: 2026-12-02

After local hangup, the modem daemon used to recreate an active call after ten
seconds if it had seen a nonempty call list. That re-enabled proximity and
locked out touch even though the user had ended the call. Local/remote terminal
events now suppress late lists until a fresh dial/ring. Modem acknowledgement
is a separate `call_end_pending` state and never reactivates audio/proximity.
Unsent release commands are removed before a new call; two complete empty
lists confirm release. Mixer commands use the stable card name and a timeout.
Offline native regressions cover a minute of stale lists and new-call races.

The final user-initiated SIM call passed two-way speech on the earpiece and
speaker, then a clear return to the earpiece. The user also confirmed the
phone remained usable after hangup. Live checks subsequently showed `idle`,
`call_end_pending=0`, `call_muted=0`, DSP route/microphone Off, SIM ready,
home/4G and the existing mobile-data preference enabled. Codec errors, IPC
retries, DSP restarts and watchdog recoveries remained zero for this module.

An earlier experiment had no speech and the CP entered `CRASH_EXIT` after
switching to speaker; that sequence alone did not establish the crash cause.
Recovery restored the media driver and restarted only the CP. Bounded DSP
text diagnostics then showed that voice PCM channels 4/2 had no initialized
firmware tasks: a mailbox acknowledgement had not established VSS readiness.
Starting audio before CP boot and preserving the shared ready marker across
calls subsequently produced initialized VSS tasks and working two-way speech.
The temporary firmware-log probe was removed from the accepted module.

The production Crown adaptation preserves the maintained VSS/VPARAM mappings,
call microphone path, amplifier revision-B register translation and stock DT
wiring checks. It adds a privileged bounded VSS-start control and a read-only
ready check. The opt-in audio service loads before CP secure boot; a Type=exec
voice helper starts after CP ONLINE without holding up the networking broker
that completes the IPC handshake. Only a verified ready marker creates the
runtime readiness flag. No call, amplifier route or microphone is opened by
that helper. Physical voice tests confirmed the automatic startup path.

The first successful call exposed robotic voice after speaker-to-earpiece
switching. Rebuilding the virtual PCM/receiver path during that transition
fixed the subsequent physical test. `CallAudio1` now uses the same broker as
Phone and reports only the earpiece/speaker routes when CP/VSS are ready.
Mute lifetime, idle-control rejection and unavailable-device handling have
offline tests; physical mute is not claimed.

The networking daemon also clears stale call/network state on fatal modem
channel loss instead of spinning on POLLHUP. Samsung SIM-edge notifications
also use POLLHUP, so their status ioctl is acknowledged and ONLINE/SIM attach/
detach states are classified separately; this classification has offline
regression coverage. Real PIN operations were not retried during these tests.

The matched module, daemon, helpers, service ordering, IAL backend and local
voice opt-in flag were verified and saved into the existing connectivity kit.
No phone reboot or partition write was needed for this call update; the boot
ID remained unchanged. Source/build inputs and exact hashes are retained in
the private build-input repository. A complete cold boot, incoming calls,
physical mute, Bluetooth/headset call routing, VoLTE and extended reliability
remain unaccepted. SMS delivery is a separate acceptance test.

## Waydroid kernel and matched peripheral transition: 2026-12-02

The private CI BOOT from source `06c858d` adds built-in Binder/BinderFS,
container networking and ARM32 compatibility for vendor services. Fourteen
hardware modules were rebuilt against its exact generated configuration and
exported symbols. Kernel/kit configuration and binary checks run before module
loading, including after rollback. One checkpoint retains the previous BOOT
and matching kit. BOOT was read back after writing and its read-only protection
restored. No Android data, EFS, RADIO or RECOVERY partition was rewritten.

The new kernel and all hardware services started; the user confirmed ztOS
and finger touch. Android 13 then completed boot, acquired a bridge DHCP lease
and rendered Android Settings with Mali-G72/Panfrost (vendor Mesa 26.0.8).
The host retains its separate accepted Mesa/runtime-PM policy. The initial S9
360x672 logical size left the Android window undersized and touch unusable.
Fixed 411x777 logical geometry matches the Note9 compact portrait app area at
host scale 3.5 (1438x2719 Android pixels). After restarting only the Android
session, the user confirmed that Android Settings works. Android IP traffic
and DNS were verified independently. Dynamic resize, rotation, arbitrary apps,
Android camera/calls and protected media are not accepted by this test.

The SDK Android folder exposes the installed launcher catalogue separately
from the host's flat native-app list. The privileged readiness helper creates
the boot-ready marker; the user boot service cannot write directly into /run.

## Rear flashlight through the stock GPIO path: 2026-12-02

The earlier S2MPB02 experiment changed the I2C enable bits but did not produce
visible rear light. Samsung's actual rear-torch sysfs operation uses GPIO mode:
GPG2-4 drives torch enable and GPG3-5 is held low for flash. The new Crown driver
uses that path, preserves the flash-current nibble and never enables flash or
the second/iris LED channel. Register updates are checked by readback. Its
maximum is the stock user-torch table's code 9 (180 mA).

A read-only probe confirmed PMIC revision 1. The user confirmed the bounded
40 mA test, then confirmed on/off through the shell's Flashlight quick action.
The driver, service, explicit IAL torch configuration and ordinary-user sysfs
access are in the existing persistent kit. Stop/unload lowers both gate pins.
The loader checks the module's release, resolved configuration hash and binary
checksum; NFC and S Pen retain their prior guarded loading path.

The user restarted the phone before this kit update was saved. The old kit
therefore restored the earlier loader and the new service refused to load,
as shown by its journal. The corrected files were reapplied, the service
verified, and the same kit updated atomically. No agent-issued phone restart
was needed. Cold-boot acceptance of this final saved kit remains pending.

## System SIM Toolkit and cellular state: 2026-12-01

The SDK system app `com.zerone.simtoolkit` replaces the separate SIM PIN
window. Its four pages expose SIM/operator state, CS/PS/EPS registration,
reported cell and RSSI information, bounded local signal history, and explicit
PIN/APN/network controls. The app list, native Settings and locked-SIM watcher
launch the same single-instance app. The user confirmed the installed interface,
touch, page navigation and PIN/APN menus on the Note9.

The live daemon reports a ready SIM, home EPS/PS registration, 4G and the
preserved mobile-data preference. Its read-only PIN-facility query succeeds.
Cell information and RSSI are available through the ordinary-user API; no
device identifiers are included in the public preview or signal history.
SIM removal/locking clears the previous operator, registration and APN cache.
APN profiles come from the installed carrier list; newly saved manual profiles
are scoped to the current SIM network. Existing APN file contents were retained.

All 15 app/API tests passed on the phone, including offscreen SDK construction,
mocked PIN submission, request-result handling, APN file guards and history
limits. Native PIN, radio-state and call-state regressions also passed. PIN
operations clear their fields and are never automatically retried; a successful
observed unlock closes the prompt. No real PIN was entered, changed, enabled
or disabled in this installation, and physical acceptance of the new PIN-setting
operations remains outstanding. Operator STK applets are not implemented.

The app and native components were installed and included in the existing
persistent kit. Only the networking daemon was restarted; the phone retained
the same boot, the audio services remained active, and no Android partition or
modem firmware was changed. A subsequent cold boot remains a separate test.

## Prevent saved call routing from returning at boot: 2026-12-01

ALSA's saved `state.ZrnAbox` still contained `Voice Call = Earpiece` after
the live recovery. The boot journal shows ALSA restoration before PipeWire
starts, with the driver entering call mode and subsequently timing out DSP
messages. `crown-sanitize-alsa-state` now removes only that transient control
from the saved Crown card. All other card and media controls are retained.
The ALSA restore service runs the guard before restore and after save, and
is ordered after Crown audio initialization and before the networking daemon
and greeter. No live mixer or modem control is changed by the guard.

The existing saved file was sanitized, then checked for idempotence; the
original and sanitized data both passed libasound's configuration parser.
Atomic replacement, file mode preservation and symlink rejection were tested
in a temporary directory. Service dependency verification passed. An isolated
PipeWire server using a nonexistent ALSA card reproduces the startup failure
with a mandatory input and remains running with the installed `nofail`
configuration. The live audio server was not restarted by these tests.
Both safeguards are in the existing kit; a cold boot is still required to
validate the complete startup path. General GPU, modem and suspend stability
are separate outstanding acceptance work.

## Audio recovery and experimental SD host: 2026-12-01

PipeWire's first startup failed when the explicit Crown microphone adapter
could not open PCM device 2 (`EIO`). The capture object was mandatory, so
this also stopped all playback and exhausted the socket activation limits.
Its configuration now uses `flags = [ nofail ]`: a capture initialization
failure no longer prevents the audio server from starting. After confirming
that the modem was idle, the stale Earpiece mixer route was switched off and
the user audio services were restarted, without a phone reboot. The speaker
filter was selected, the microphone node returned, and the user confirmed
three test tones were audible. The configuration is in the existing kit;
cold-start microphone readiness and modem voice audio still need validation.

A private, nonpersistent SD host prototype now detects the inserted 128 GB
SDXC card as a 116.1 GiB read-only `mmcblk0`. This required both stock 2.8 V
rails (VMMC LDO31 and VQMMC LDO2), the FSYS1 clock gates, GPIO routing and
Samsung's controller timing layout. Reads still time out before any data
bytes arrive, including a one-bit, low-clock PIO test with the stock legacy
DQS flags. The partition table and filesystem cannot yet be read, so there
is no SD mount path. No format or card data writes were performed. The exact
kernel's exFAT module was also built and loaded, but no exFAT card mount has
been validated; NTFS remains unsupported. These experimental modules are
not included in the persistent kit.

## Storage and graphics compatibility follow-up: 2026-12-01

This phone's UFS user LUN reports 127,943,049,216 bytes (127.94 decimal GB),
so this is the 128 GB variant. The writable ztOS image filled completely
while application installers and their caches used the original 4 GiB.
It was expanded online to 32 GiB with preallocation, loop capacity refresh
and ext4 online resize. The same boot remained running throughout. About
27.6 GiB is now available inside ztOS, with about 37 GiB free in the shared
USERDATA pool. No partition table, Android filesystem or user files were
deleted or reformatted. `crown-grow-state.py` validates the board, unique
backing file, complete loop mapping, mounted filesystem and host headroom;
it supports growth only and leaves an enlarged image intact on failure.

Settings now has a **storage** page with live capacity, used/available space,
system reserve, low-space indication and separate Crown shared-pool and SD
status. Reads do not traverse user directories or delete files. A native
ARM64 build and offscreen page render passed, and the user confirmed the
installed page and available capacity. The Settings binary and growth helper
are in this phone's persistent kit; no phone reboot was needed.

The newer Mesa 26.3.1 session showed allocation failures, GPU page faults
and JOB_BUS_FAULT during heavier use. A coherent private Mesa 26.2.6 runtime
from the existing fallback was selected for the graphical session, including
its matching GBM backend and LLVM. Mixing the old libgbm with the new system
GBM backend failed EGL startup; the coherent bundle passed an isolated GLES
probe and 907 panel-sized offscreen shader/readback frames over 20 seconds.
That test does not cover physical scanout. GPU faults recurred on another
boot with Mesa 26.2.6, so a Mesa version change alone is insufficient.

The live GPU was automatically suspending after 50 ms. A temporary runtime-on
trial then produced no new kernel GPU faults, and the user confirmed the black
frames stopped during their heavier-use test. `crown-gpu-runtime.service` now
keeps Panfrost active as a reversible compatibility policy. This is a tested
workaround, not a completed kernel PM repair; idle power may increase and
longer validation is still required. Kernel #16 and the full 0.2.3-BETA-1.3
base remain installed. Clock and voltage settings were not changed.

The networking daemon now clears an ended call on the CP's terminal release
event and ignores that call's late AT lists until a new setup/ring/dial.
The previous-call guard protects a new call from a late release. An isolated
native regression test wraps file access and shell commands and tests these
transitions without contacting the modem. After installation the live daemon
reported idle, SIM ready, home/4G and retained `data_on=1`; the compositor
reported call-over/proximity-off. Full two-way call audio and a real call
ending at either side remain acceptance tests.

The base DT has no SD controller node. MMC/DW-Exynos, FAT and ext4 are built
in; exFAT, NTFS and NTFS3 are disabled in the base configuration. The private
module experiment described above adds a host without replacing BOOT or DT,
but it does not yet provide usable card access.

## NFC, SIM unlock and base update: 2026-12-01

Upstream `93978f8d181a1962ffc88dcb60cfbe380d552871` (0.2.3-BETA-1.3)
is merged into the Crown branch. A complete ARM64 root image was built from
the signature-verified Arch Linux ARM input and signed packages, separately
from the running root. Offline ext4 checks passed; 35 existing Crown ELF
programs resolved their dependencies against the new base. A single planned
restart then booted the complete new base. `/etc/os-release` reports
0.2.3-BETA-1.3; the kernel remains the Crown #16 rescue build. The current
renderer log reports Mali-G72 MC18/Panfrost with Mesa 26.3.1, the system's
failed-unit list is empty, and NFC/audio/networking/IAL services are active.
The user confirmed the interface displays and finger touch works after this
boot. The existing 4 GiB state image was retained; the old root and kit are
preserved through one fallback set of hard links, without another full copy.
SIM reports ready/home, but no current packet technology or mobile-data
connection is established. This boot does not prove LTE, call audio, deep
suspend or long-term stability.

The **SIM PIN** app shows a masked numeric keypad when the modem reports
`SIM PIN`. Its ordinary-user watcher starts one dialog when PIN/PUK status
arrives, including after graphical-session startup. Only an explicit button
press submits a PIN; the code is never saved or retried automatically. PUK
requires the operator's recovery code and cannot be submitted through this
PIN keypad. PIN2 and network-personalization locks are kept separate. The
native control channel is root-owned, wheel-writable and accepts one pending
PIN operation. Offline tests cover validation, transport and log redaction;
the actual phone accepted an unlock through the GUI. A later live check
reported SIM ready/home. This does not establish LTE or call audio.

An absent/locked SIM is a normal waiting state for `crown-network-select`,
so it no longer kills the modem daemon after its startup timeout. Shell and
Settings distinguish a PIN/PUK lock, an absent card and a modem error.

**NFC Tags** reads Type 2/Type 4 NDEF through the Crown S3NRN82 transport.
The original DT wiring, active-low VEN, LDO38 1.8 V and normal-mode CLKOUT1
settings were checked. N7+ startup uses the stock AP-direct 26 MHz command
before CORE_RESET/INIT; the controller's existing RF version matches the
original Samsung configuration. No controller firmware, RF table or tag
writes were performed. The user confirmed that a physical tag is detected.
Tag contents stay in RAM and belong to the requesting D-Bus client; URI
records are displayed as text. The shell quick action opens the reader and
shows availability/scanning instead of claiming an NFC enable switch.
The service, module, application and shell integration are in the private
persistent kit. Five parser/transport tests passed.

**S Pen remains experimental.** The W9018 query
reported the expected coordinates, firmware and pressure range, and the
user initially confirmed selection/scrolling. Finger touch then became
stuck and recovered after unloading the module. Packet release ordering,
IRQ draining, a stale-tool release watchdog and compositor proximity-out
handling prevent that stuck finger state. A subsequent pen-only freeze
occurred after 1,288 samples without I2C errors. The next revision adds
the stock normal-mode survey-exit command and delayed recovery of an
asserted IRQ queue. It received 5,884 samples, recovered 15 pending queues
and reported no I2C errors in the observed interval. The user confirmed
repeated stylus use, pauses, and switching back to the finger. That module
and its service are now in this phone's private persistent kit; acceptance
after another boot and longer idle/use tests remain pending. The source
kit builder enables it only when a module is explicitly supplied. Pressure
support in the input driver does not establish pressure-aware Wayland apps.

Crown's optional screen bridge forwards screen on/off to the sensor and
modem daemons while the S9 clock daemon is disabled. It does not enable
deep suspend or change clocks. Binder/Waydroid, call audio, deep suspend,
native display brightness and the dual-boot selector remain unfinished.

## Sensor utilities and event-state correction: 2026-11-30

The same phone boot was still running after almost 72 hours. Live checks found
eleven responding OSIAL interfaces, a ready hub, SIM ready/home/4G and no failed
system or user units. This is a later observation of the same boot, not proof
of uninterrupted LTE service or independent cold-start acceptance.

The new **Note9 Sensors** application is indexed as the 26th desktop app. It
adds a relative spirit level, saved zero,
live ambient light and binary proximity, explicitly unscaled gyro/pressure
readings, pause/resume and the existing automatic software-dimming control.
It reads OSIAL as the ordinary desktop user, with bounded D-Bus requests in a
worker thread. Sampling pauses in the background; sensor watches expire after
the client stops renewing them. Zeroing rejects movement, freefall and stale
samples, including samples collected before the app was backgrounded.
Settings live in the user's existing persistent state. This does not enable
native HA8 brightness or auto-rotation; physical axis calibration for rotation
is still outstanding.

The application's live test exposed an OSIAL proximity bug: the old 1.5-second
mtime check rejected a valid unchanged on-change reading. Sensord now publishes
`prox-generation` for its enable interval and tags `prox-current` with that
generation. Disabling the sensor, screen-off, daemon restart and hub reset
invalidate prior readings; renewing an active watch preserves its last event.
Crown OSIAL uses this generation protocol when present, retaining strict age
checks for continuously sampled motion data and older daemon compatibility.
The live phone returned valid unchanged proximity across a six-second interval.

Validation passed: fifteen IAL tests, four level/data-validation tests, native
pty proximity, hub-queue and rotation suites, ordinary-user live reads, desktop
entry validation and a Qt render using all five actual sensor streams. The Qt
preview verifies the application's own rendering; it is not a compositor
screenshot or physical touch confirmation. The sensor daemon and IAL service
were updated with backups; neither phone nor compositor was restarted. The
application, desktop entry, daemon and adapter are in the private persistent
kit. Acceptance after a planned boot is still pending.

## Live diagnosis and userspace update: 2026-11-27

OSIAL hardware follow-up: **eleven of thirteen interfaces now answer on D-Bus**.
The Crown manifest/module and private persistent kit add Sensors1, Lights1 and
Accel1 to the earlier eight-interface update. This interface count describes
responding APIs; brightness, suspend and other individual features can still
report unavailable. CallAudio1 and Android1 remain unserved.

After a Lineage Recovery → System restart, the unchanged Crown hub module
reported ready and published live light, acceleration, gyroscope, pressure and
proximity samples. Native sensord was updated to 0.2.3 so all five streams work
through the current control protocol. Sensors1 reports lux, acceleration in
m/s², binary proximity, and explicitly named raw gyro/pressure readings whose
scales remain unverified. Expired motion samples and a stopped daemon are
rejected. Recovery is a confirmed workaround on this phone; reliable hub
initialization after an independent cold boot is still unresolved.

The Crown-only RGB module uses the verified stock wiring and limits its
current setting to code 5. The user confirmed red, green and blue physically.
The notification LED and its service are included in the private kit. The
torch chip accepts register writes, but the first bounded test produced no
visible light. The second test at stock minimum current has no physical
confirmation. Its temporary module was turned off and unloaded; no torch
capability or boot service is claimed.

SCORE passed real 16×16 matrix calculations at its existing 33 MHz boot clock:
integer Q16 gave 0/256 wrong results, and fractional Q16 matched the DSP's
floor-per-product reference for all 256 results. No clock or voltage writes
were made. The Crown module rejects non-Crown boards and stops its interface
on a DSP IRQ fault instead of retrying firmware boot in hard IRQ. The boot
service checks the exact kernel configuration, firmware hashes, power/SYSMMU
state and clock selection, then repeats both arithmetic tests before creating
the readiness marker used by OSIAL. This establishes accelerator bring-up,
not application inference integration or faster compositor rendering. Access
remains restricted to system services. Never unload the SCORE module live.

Devices and Services now prefers a device-specific catalogue and uses Crown
units, driver nodes and readiness checks. A detected driver is described as
available rather than proof that the complete feature works; failed units
are still shown. The GTK portal's missing Wayland activation environment was
fixed, and the non-nested shell now publishes that environment on startup.
A Crown user-unit drop-in reconnects the GTK portal after a broken display
connection, with bounded retries. An injected backend-process failure recovered
automatically without restarting the compositor. Both system and user failed-
unit lists were empty after that check.
The wlroots 0.20 listener teardown assertion was fixed; the native regression
test covers both partially initialized and normally attached backends.

Fourteen on-phone IAL adapter tests and three SCORE admission/parser tests
passed. Native backend-cleanup, launch, authentication and keyboard checks
passed. This update retains the running #16 kernel, base image, BOOT and
Android partitions. The feature kit is persistent but its latest additions
still need acceptance after a planned reboot; no extra phone reboot was made
just to install these modules and userspace changes.

The earlier Haptics1, Modem1 and AudioDevice1 integration remains in place.
Haptics discovers its input device again if the module loads after IAL starts,
avoiding an ordering dependency on boot. Modem state comes from the running
Shannon daemon and CP state; controls use its nonblocking, bounded FIFO
protocol. Signal bars are 0..5, mapped to 0..100. Offline CP or a stopped daemon
does not reuse a stale connected state. AudioDevice exposes the actual Crown
driver's recovery/codec counters; calibration and speaker protection report
false, and call routing remains unvalidated with CP VSS disabled.

The user confirmed both physical OSIAL vibrations and the earlier eight
connected interfaces on screen. Subsequent live queries still report SIM
ready/home/4G. OSIAL's description
identifies Accel1 as model-inference hardware (SCORE), distinct from Panfrost,
and explains that an answering interface can still have unavailable features.

Call audio is still disabled (`cp_vss=0`). The stock DT's VSS size/offset and
the running CP's VSS/parameter offsets match the driver's expected layout;
that read-only check does not validate the DSP mapping or voice route. Those
paths and a user-authorized real call still need testing. Android/Binder
requires a kernel build with Binder enabled; enabling a userspace manifest is
insufficient. Display1 and Sleep1 answer queries but native HA8 brightness and
suspend remain unavailable.

App-menu follow-up: the installed Settings and ZrnDevTest binaries lacked
desktop entries, so they could appear as built-in Start tiles but not in the
all-apps list. Their entries are now included in the native install, Crown UI
updater/rollback and persistent kit. Crown also exposes the already installed
Chromium browser with native Wayland, alongside Superscan; WhatsApp's separate
headless profile is unchanged. Desktop validation passed and the running
indexer rebuilt the list from 22 to 25 applications. The compositor reloaded
it without a session restart or phone reboot.

Follow-up on the same day: one CP-only reset recovered the physically inserted
SIM1. Subsequent checks reported `sim=ready`, `registered=home`, `tech=4G`
and an assigned IPv4 context. HTTPS attempts had no receive traffic; the user
then clarified that the SIM has no active data option, so Internet service is
not an acceptance result and no further mobile traffic tests were made.

`crown-modem-check.service` now provides one bounded SIM-detection retry per
boot, after initial settling. It does nothing for a ready SIM, an active or
incoming call, an active data context, or an unknown state. The real ready-SIM
path and the disruptive-operation guards were checked. After a controlled
power-off and user restart, SIM1 registered home on 4G automatically; the
boot check logged `CROWN_SIM_READY_NO_RESET`. This is one successful boot,
not an extended LTE reliability or Internet test. The service uses Wants
rather than Requires so stopping the old
network daemon during recovery does not stop its own recovery process.

Sensor transport tests with bit-banged SPI and a slower hardware prescaler
also failed. The default hardware transport, prescaler 3 and supply-cut off
were restored. A controlled power-off and user restart also failed to recover
the hub. SPI tracing showed only zero reply bytes before patch download.
LHD successfully opens the power-control paths, raises GPS_PWR_EN, and LDO37
reads enabled (`ec`). The installed hub module is byte-identical to the
October working module; both wake-lock shims have identical function code.
These checks locate the failure in hub startup/transport, but do not prove
which signal, clock or retained chip state causes it. No additional speculative
PMIC writes or repeated phone restarts were made.

The optional sensor readiness wait now runs inside the service's main
process, rather than `ExecStartPre`: missing sensors no longer delay
multi-user/graphical startup for up to 60 seconds. Live service activation
returned in 0.06 s while the compositor remained running. A failed hub is
still reported as unavailable, and the wrapper has a bounded wait and no
restart loop. Configuration-file permissions copied from DrvFS have been
normalized. The local RC bundles target this already prepared phone; they are
neither complete fresh-install images nor declared stable phone releases.

This observation supersedes the October hardware status below where it differs.
SSH and COM35 both work from Windows. The earlier read-only snapshot, before
the hardware follow-up above, established:

| Area | Earlier observation |
| --- | --- |
| Boot | Kernel `7.1.0-ztos-crownlte-rescue`, build #16; radios stage with persistent state. Stored BOOT matches the complete `crownlte-state.img` prefix; full partition SHA256 is `a1ac6a9a476f3481a3ad61f5fc55e52e47ad625948690b74f0b4eb33aa91e96d`. This identifies stored BOOT, not a separate measured-boot attestation. |
| Root/storage | Read-only ext4 base plus writable ext4 state and overlay root. After restart: 3.4 GiB state space and 83 GiB host space free. The 10 GiB base image's SHA256 was reverified live. |
| Memory/battery | About 5.38 GiB RAM visible. After restart: battery 100%, full, 29.6 C; charge-current and USB-input limits both read 1 A. |
| UI/GPU | ztMETRO runs with Panfrost GLES on Mali-G72 MC18. The user confirmed display, touch and app launch before and after the update. Native panel brightness remains unavailable; pixels are dimmed in the compositor. |
| Wi-Fi/BT | Wi-Fi associated and bound HTTPS probe returned 200. Bluetooth adapter powered; no new paired-audio test. |
| Audio/input | ALSA speaker and microphone devices, PipeWire output/filter and Note9 microphone present. Touch, keys and haptic input device present. No S Pen input device. Physical audio/haptics confirmation remains the October result. |
| Modem | SIM ready, home registration and 4G after one CP-only recovery, then automatically after the full shutdown/restart. IPv4 context assigned. Mobile Internet and call audio remain unvalidated. |
| Sensors/GNSS | Hub not ready, including after shutdown/restart. All-zero SPI replies and LHD autobaud timeouts. No current sensor samples or GNSS fix. Default transport restored; diagnostic tracing disabled. |

Upstream `2360ba9` (0.2.3) was combined with the Crown port in the separate
`codex/note9-upstream-0.2.3` worktree. The new `ztoscoru` name is excluded from
generic auto-start on Crown, keeping unvalidated S9 components off. The fresh
image layer now uses the previously validated Panfrost session settings, and
its IAL manifest describes the known battery and rumble device.

Native shell/app/browser compilation succeeded on the phone. The launch,
authentication and keyboard tests passed after linking their DotMatrix
dependencies and updating the stale cursor-dot drag expectation to the
upstream behavior. The shell and native apps were installed with
`scripts/update-crownlte-ui.py`, preserving hardware daemons and BOOT. The user
confirmed the new interface works; the persistent kit hash was verified and
automatic UI rollback was cancelled. The running shell reports
`ztMETRO 0.2.3 (2360ba9-crownlte) (wlroots 0.20.2)`.

This is a shell/native-app update. `/etc/os-release` still describes the
0.2.0-BETA-1 base image; no full base-image replacement, PIN/vault activation,
or modem firmware update was performed. Subsequent shutdown/restart confirmed
the new UI, kit and writable state return automatically. The user confirmed
the interface and touch again after this boot. Backup UI and kit remain on
the phone under `/unencrypted/ztos/ui-updates/20261127T063103Z` (as seen from
the host mount). Kernel/display presentation and sensor startup still require
hardware work.

Only hardware-tested results count as working. Original Android partitions
and calibration backups must be retained; no calls or messages are sent
without the user's specific instruction. Batch kernel changes to minimize
reboots. Current storage: test-14 BOOT, read-only base plus 4 GiB state image.

| Area | Confirmed | Remaining acceptance |
| --- | --- | --- |
| Telephony | SIM, automatic modem boot, home registration and 4G on the November shutdown/restart | Extended LTE reliability, IP data with an active option, microphone-to-modem and call audio |
| Display | HA8 boot framebuffer, Panfrost, about 45–50 FPS | Native display presentation, real brightness, improved measured frame time |
| Power | Gauge, 1 A limits, clean shutdown, persistent state | Suspend/resume, wake, idle consumption and thermal controls |
| Bluetooth audio | BlueZ controller, firmware, discovery, audio endpoints | Pairing and playback with physical headphones/speaker; user has none available |
| Note9 inputs | Touch and keys; live sensor streams after recovery; user-confirmed RGB LED; earlier microphone and haptics | Reliable cold-start hub initialization, gyro/pressure scaling, rotation integration, S Pen and calibration |
| Dual boot | Original Lineage BOOT/recovery backups and preserved partitions | Explicit boot selection, reliable return to each OS, persistent choice |
| Cameras/GPS | Stock device information and original vendor firmware available | Camera sensor/ISP pipeline, sensor hub/GNSS transport and real satellite fix |

## Historical hardware tests: 2026-10-30 to 2026-10-31

The results below describe those tests, not the current sensor-hub state.

Test 15: user authorized a local five-second microphone recording and playback,
followed by deletion. CS47L93 returned ID 0x6371/revision 1; 48 kHz stereo
capture completed, and the user confirmed clear speech. The temporary recording
was deleted without copying it off the phone. PipeWire source integration and
automatic capture-module settings are installed in the persistent kit.

Sensor bring-up uses the Crown Q firmware from the original kernel, not the
STAR firmware embedded in the generic transport. The extracted 851,282-byte
patch matches SHA256 `4c68dfd8822648b86f7461bb30f537fbda48a04e02268b23610fd0d94b530120`;
it also matches the original Android kernel byte-for-byte. SSP reports chip
0x55 and firmware 19121600. A six-second sample returned 32 samples each from
accelerometer, gyro and pressure, two proximity records and five light records.
The Crown sensor-hub and sensor services are installed and active. Only their
LHD process uses the compatibility library; the Android libraries stay intact.
The service holds a Linux sleep inhibitor because this compatibility library
does not yet implement Android SystemSuspend wake locks. Deep suspend remains
pending. Native panel brightness and physical rotation are separate acceptance
tests; receiving light/acceleration does not establish those features.

The stock GPS engine can load using the original tethering/i18n APEX payloads
and a private uevent compatibility prototype. Its native bridge has reached
HAL start, but a test produced SIGBUS and no NMEA/fix was established. GPS test
services are bounded and are not enabled at boot. Do not mark GNSS working.

Test 16 adds two independent desktop apps, leaving the existing streaming Music
app intact. Local Music scans `~/Music`, supports an additional persistent file
list, sequential playback, pause, seek and volume through mpv/PipeWire. Voice
Recorder captures only after an explicit Record press, saves private WAV files
in `~/Documents/Recordings`, finalizes on Save or window close, and offers
playback and confirmed deletion. Low storage and a one-hour recording limit
stop capture. The microphone is the previously validated `crown-microphone`
PipeWire node. Button haptics use the shell's existing strength preferences.

The installed kit now includes the validated Crown haptic module and its boot
service. Live activation succeeded without a reboot; the shell already holds
the haptic event device open. On-device tests passed UI construction, WAV
finalization using a synthetic recorder process, and real mpv/PipeWire playback,
pause and seek of temporary silence. Test audio was deleted automatically;
these tests did not capture the physical microphone. The recorder starts on
Wayland and both desktop entries are indexed. The user confirmed that the
interface displays correctly and physical microphone recording/playback work.
Settings/data remain in the existing writable state
image; this update did not change BOOT or original Android partitions.

Test 17 fixes SuperScan's black window with a Crown-only launcher setting
`PAN_MESA_DEBUG=noafbc,linear` for the browser and its WebKit children. Before
the change the compositor repeatedly rejected buffers with `EGL_BAD_MATCH`.
The user confirmed the local HTML test page became visible with this setting.
The installed entry point now applies it automatically; a subsequent launch
through that entry point produced zero new EGL_BAD_MATCH errors in the checked
interval. Panfrost GLES and WebKit direct frames remain active; the sandbox is
unchanged. The original ARM64 ELF is preserved under the Crown browser library
directory (SHA256 `3374b19cb8f564386b49fe61c32f8ab6e703a6f4d9963f92f06fd0a7e9041a37`).
The launcher and ELF are in the persistent kit. No phone reboot was required.
