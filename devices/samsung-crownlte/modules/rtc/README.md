# Crown RTC wake-alarm prerequisite

This Crown-only build of `power/rtc/zrn-exynos-rtc.c` exposes the stock
Exynos9810 calendar at `0x141e0000` and alarm IRQ SPI31 / GIC63. The tick
interrupt at GIC64 is not the alarm. Loading refuses an existing firmware
alarm, and registration cannot set the established system clock through
RTC_HCTOSYS. The calendar accepts valid BCD dates in 2000–2099.

On 6 December 2026 the module was rebuilt against the installed Crown
`06c858d` kernel/configuration and loaded without rebooting. Calendar reads
matched current UTC. Two four-second alarms, with the system **awake**,
advanced both the IRQ count and `alarm_fires` from 0 to 2. No manual calendar
write was needed. This is **not** acceptance of wake from system suspend.

Build only against the exact kernel's generated configuration and exports:

```sh
make -C "$K" O="$O" ARCH=arm64 KCONFIG_NOSILENTUPDATE=1 M="$RTC" modules
```

Keep the generated configuration, source bundle, recipe and module identity
in the private build-input repository. Never substitute the S9 prebuilt.
The optional `crown-rtc.service` verifies the kit and module before loading;
it does not program an alarm, change either clock or enable automatic sleep.
Kernel alarmtimer can pin the first wake-capable RTC module until reboot,
so this service deliberately has no unload action.

See [the Crown sleep status](../../SLEEP.md) for what still blocks deep sleep.
