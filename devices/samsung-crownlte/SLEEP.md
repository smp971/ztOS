# Note9 screen-off and system suspend

Status: **6 December 2026**, installed SM-N960F prototype.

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
driver is `none`. There is no selected `deep` state. Automatic sleep and
systemd suspend remain masked. No kernel suspend was attempted in this
session, and idle power consumption has not been measured off the charger.

The power-key wake source is enabled. Initially the RTC class was absent;
the exact-kernel [Crown RTC module](modules/rtc/README.md) now provides it.
Two four-second alarms arrived while the system stayed awake. That confirms
calendar access, alarm programming and IRQ delivery, not resume from sleep.
The optional service only loads the verified RTC; it does not arm alarms,
change clocks or enable automatic suspend.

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
