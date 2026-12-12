# Note9 screen-off and system suspend

Status: **12 December 2026**, SM-N960F prototype.

## Accepted screen-off behavior

A short Power press turns the screen off. The next short press wakes it
without immediately turning it off again on release. The user confirmed
that the interface returns and finger touch works after five seconds off.
Holding Power for about 900 ms opens **Power off / Restart / Cancel**;
the menu and Cancel were physically accepted. Power off and Restart submit
normal systemd shutdown requests, but neither destructive menu action was
exercised in this session. The hardware forced-reset combination is separate.

The shell keeps its existing Waydroid screen-off/freeze helper and Crown
screen-state bridge for the modem and sensors. These do not prove system
suspend. The accepted Panfrost runtime-on policy is retained to avoid the
previous black-frame regression.

## Live kernel findings

The running `7.1.0-ztos-crownlte-rescue-g8cd9520d35a6-dirty` exposes
`freeze mem disk`, but `mem_sleep` contains only `[s2idle]` and the CPU-idle
driver is `none` on a normal boot. Automatic sleep and systemd suspend
remain masked. The optional backend can expose `deep` for one explicit
trial.

A screen-off trial on battery sampled the fuel gauge nine times across
40 seconds. Median discharge current was 590 mA and Linux accumulated
no time in suspend. Camera had been left open in this trial and still
held the capture device afterwards. Repeat from Start with Camera
closed before using a measurement as a baseline for idle power.

The power-key wake source is enabled. Initially the RTC class was absent;
the exact-kernel [Crown RTC module](modules/rtc/README.md) now provides it.
Two four-second alarms arrived while the system stayed awake. That confirms
calendar access, alarm programming and IRQ delivery, not resume from sleep.
The optional service only loads the verified RTC; it does not arm alarms,
change clocks or enable automatic suspend.

## Experimental AP trial

`scripts/prepare-crownlte-sleep.py` prepares the Crown-only trial modules
from pinned shared source. The Crown SICD wake masks eliminated a false
GRP4 assertion during preparation. In the 12-second AP test, ACPM and the
driver counted one AP entry, but the phone resumed after about 0.32 s.
The RTC alarm counter did not advance. The boot ID stayed the same and
the peripherals were restored. MIF sleep and timed deep sleep remain
unvalidated.

The PMU recorded an external interrupt, with GPA1-6 pending at resume.
Linux maps that GPIO to the MAX77705 charger interrupt. The trial tool can
wait for the USB cable and charger to disconnect and records pending wake
lines without masking the charger, Power key or sensor hub.

## Remaining work

Before a bounded s2idle test, review the currently loaded UFS, microSD,
USB, Wi-Fi, GPU and sensor/modem suspend/resume paths together. In particular,
the Crown SD board driver does not yet register system PM callbacks, and
the accepted GPU policy holds runtime power on. The 30-second watchdog also
needs a documented suspend handoff. An awake RTC alarm is a prerequisite,
not a sufficient recovery guarantee for a hung device callback.

Deep sleep then needs a Crown-validated SoC/firmware and wake-source sequence,
plus call/SMS, Android alarms, storage integrity and repeated wake tests.
The extensive S9 results under `power/suspend/` are reference material;
they are not Note9 hardware acceptance. Do not copy its prebuilt modules
or enable its automatic sleep daemon on the basis of those results.
