# Note9 iris bring-up status

Status: **6 December 2026**. Iris capture and authentication are not working.

The saved Samsung Note9 device tree identifies `fimc-is-secure@10`, compatible
`samsung,sensor-module-5f1`, at I²C address `0x10`, with dedicated iris enable,
reset and master-clock controls. It specifies 1.05 V digital, 2.8 V analog
and 1.8 V I/O rails. This is hardware identification from the saved tree,
not live capture acceptance.

Samsung's GPL
[S5K5F1 module driver](https://github.com/LineageOS/android_kernel_samsung_universal9810/blob/5a2dd7d6f3a05168d2f1303c3b29e9e9fa39b781/drivers/media/platform/exynos/fimc-is2/sensor/module_framework/modules/fimc-is-device-module-5f1.c)
places it in the FIMC-IS2 camera framework, with a secure sensor scenario,
CSI transport and sensor setfiles. The existing driver cannot simply be
loaded into this Linux 7.1 kernel.

The live Crown system currently exposes no `/dev/video*` or `/dev/media*`
camera pipeline. Further work needs verified power/reset/clock sequencing,
a matching sensor driver, CSI/ISP integration and controlled frame capture.
Iris illumination must follow the actual emitter/controller specification;
the rear-flashlight driver deliberately excludes the iris channel. No iris
emitter was enabled and no biometric data was captured during this audit.

Even after usable images, enrollment, matching, protected templates and
integration with system authentication would be separate work. There is
currently no iris-unlock option to enable in the shell.
