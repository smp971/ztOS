// SPDX-License-Identifier: GPL-2.0-only
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/reboot.h>
#include <sys/utsname.h>
#include <unistd.h>

int main(void)
{
	struct utsname info;
	struct fb_var_screeninfo geometry = {0};

	mount("devtmpfs", "/dev", "devtmpfs", MS_NOSUID, NULL);
	int screen = open("/dev/tty0", O_WRONLY);
	int journal = open("/dev/kmsg", O_WRONLY);
	int fb = open("/dev/fb0", O_RDONLY);
	int framebuffer_ready = fb >= 0 && !ioctl(fb, FBIOGET_VSCREENINFO, &geometry);
	if (fb >= 0)
		close(fb);
	if (uname(&info))
		return 1;

	if (journal >= 0) {
		dprintf(journal, "<5>CROWN_MAINLINE_PROBE kernel=%s framebuffer=%s %ux%u\n",
			info.release, framebuffer_ready ? "ready" : "missing", geometry.xres, geometry.yres);
	}
	if (screen >= 0) {
		dprintf(screen, "\033[2J\033[H\nGalaxy Note9 - Linux mainline RAM test\n\n"
			"Kernel: %s\nFramebuffer: %s %ux%u\n\n"
			"Returning to the installed system in 25 seconds.\n",
			info.release, framebuffer_ready ? "ready" : "missing", geometry.xres, geometry.yres);
	}
	unsigned int remaining = 25;
	while (remaining)
		remaining = sleep(remaining);
	if (journal >= 0)
		dprintf(journal, "<5>CROWN_MAINLINE_PROBE restarting\n");
	reboot(RB_AUTOBOOT);
	if (journal >= 0)
		dprintf(journal, "<3>CROWN_MAINLINE_PROBE reboot syscall failed\n");
	for (;;)
		pause();
}
