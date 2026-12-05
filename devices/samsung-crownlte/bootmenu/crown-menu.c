/* SPDX-License-Identifier: GPL-2.0-only */
/* Experimental Note9 cold-boot selector. No storage or partition writes. */
#include <string.h>
#include <lib/debug.h>
#include <lib/simplefb.h>
#include <lib/libfdt/libfdt.h>
#include <main/boot.h>
#include "inflate.h"
#include "payload.h"

extern unsigned char android_kernel[], android_kernel_end[];
extern unsigned char android_ramdisk[], android_ramdisk_end[];
static unsigned char android_fdt[524288] __attribute__((aligned(8)));
static unsigned char linux_tree[65536] __attribute__((aligned(8)));
static int android_valid;
extern struct video_info *fb_info;

#define REG32(a) (*(volatile unsigned int *)(unsigned long)(a))
#define ANDROID_ENTRY 0x80080000UL
#define ANDROID_INITRD 0x84000000UL

static int contains(const char *text, int len, const char *part)
{
    int n = strlen(part), i;
    for (i = 0; i + n <= len; i++)
        if (!memcmp(text + i, part, n))
            return 1;
    return 0;
}

static unsigned long ticks(void)
{
    unsigned long t;
    __asm__ volatile("mrs %0, cntpct_el0" : "=r"(t));
    return t;
}

static unsigned long frequency(void)
{
    unsigned long f;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(f));
    return f;
}

static unsigned int keys(void)
{
    /* GPA0[3:4] volume, GPA2[4] power; read existing sboot pin setup. */
    unsigned int v = ~REG32(0x14050004);
    unsigned int p = ~REG32(0x14050044);
    return ((v >> 3) & 1) | (((v >> 4) & 1) << 1) | (((p >> 4) & 1) << 2);
}

static void clean_range(void *start, unsigned long n)
{
    unsigned long ctr, line, a, end = (unsigned long)start + n;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    line = 4UL << ((ctr >> 16) & 15);
    a = (unsigned long)start & ~(line - 1);
    for (; a < end; a += line)
        __asm__ volatile("dc cvac, %0" : : "r"(a) : "memory");
    __asm__ volatile("dsb sy" : : : "memory");
}

static void present_menu(void)
{
    if (!fb_info)
        return;
    /* sboot can leave data caching enabled. Make console writes visible to
     * scanout, then request the next command-mode panel transfer. */
    clean_range(fb_info->address, (unsigned long)fb_info->width *
                fb_info->height * fb_info->stride);
    REG32(0x16030070) = 0x1281;
    __asm__ volatile("dsb sy" : : : "memory");
}

static int prepare_android(void *sboot_fdt)
{
    unsigned long address = (unsigned long)sboot_fdt;
    const char *args;
    const void *property;
    int len, chosen, size;
    if (address < 0x80000000UL || address > 0x1fff00000UL || (address & 7) ||
        fdt_check_header(sboot_fdt))
        return 0;
    size = fdt_totalsize(sboot_fdt);
    if (size <= 0 || size > (int)sizeof(android_fdt) - 1024 ||
        fdt_open_into(sboot_fdt, android_fdt, sizeof(android_fdt)))
        return 0;
    property = fdt_getprop(android_fdt, 0, "model", &len);
    if (!property || len < 14 || !contains(property, len, "Crown"))
        return 0;
    chosen = fdt_path_offset(android_fdt, "/chosen");
    args = fdt_getprop(android_fdt, chosen, "bootargs", &len);
    if (!args || len < 1 || args[len - 1] ||
        !contains(args, len, "androidboot.hardware=samsungexynos9810"))
        return 0;
    property = fdt_getprop(android_fdt, chosen, "linux,initrd-start", &len);
    if (!property || (len != 4 && len != 8))
        return 0;
    if (len == 4) {
        if (fdt_setprop_u32(android_fdt, chosen, "linux,initrd-start", ANDROID_INITRD) ||
            fdt_setprop_u32(android_fdt, chosen, "linux,initrd-end",
                            ANDROID_INITRD + CROWN_ANDROID_RAMDISK_SIZE))
            return 0;
    } else {
        if (fdt_setprop_u64(android_fdt, chosen, "linux,initrd-start", ANDROID_INITRD) ||
            fdt_setprop_u64(android_fdt, chosen, "linux,initrd-end",
                            ANDROID_INITRD + CROWN_ANDROID_RAMDISK_SIZE))
            return 0;
    }
    return 1;
}

static int start_android(void)
{
    unsigned long size = android_kernel_end - android_kernel;
    int ret;
    if (!android_valid || size != CROWN_ANDROID_GZIP_SIZE ||
        android_ramdisk_end - android_ramdisk != CROWN_ANDROID_RAMDISK_SIZE)
        return -1;
    printk(KERN_INFO, "Loading original Android kernel...\n");
    /* The recovery watchdog stays armed; allow up to ~82 seconds for Android
     * to take ownership. No watchdog policy or kernel changes on either OS.
     */
    REG32(0x10060008) = 65535;
    ret = crown_inflate((void *)ANDROID_ENTRY, CROWN_ANDROID_KERNEL_SIZE,
                        android_kernel, size);
    if (ret)
        return ret;
    if (memcmp((void *)(ANDROID_ENTRY + 56), "ARMd", 4))
        return -2;
    memcpy((void *)ANDROID_INITRD, android_ramdisk, CROWN_ANDROID_RAMDISK_SIZE);
    clean_range((void *)ANDROID_ENTRY, CROWN_ANDROID_KERNEL_SIZE);
    clean_range((void *)ANDROID_INITRD, CROWN_ANDROID_RAMDISK_SIZE);
    clean_range(android_fdt, fdt_totalsize(android_fdt));
    printk(KERN_INFO, "Starting LineageOS; recovery fallback armed.\n");
    load_kernel_and_jump(android_fdt, 0, 0, 0, (void *)ANDROID_ENTRY);
    return -3;
}

void crown_boot_menu(void **linux_fdt, void *sboot_fdt)
{
    unsigned long f = frequency(), start, deadline, now, changed, last_pet;
    unsigned int previous = keys(), current, pressed;
    int selected = 0, chosen, ret;
    /* Capture the dynamic Samsung tree before either kernel overwrites it.
     * Never fall back to a saved tree containing stale boot-time metadata.
     */
    android_valid = prepare_android(sboot_fdt);
    if (fdt_open_into(*linux_fdt, linux_tree, sizeof(linux_tree)))
        return;
    *linux_fdt = linux_tree;
    chosen = fdt_path_offset(linux_tree, "/chosen");
    if (chosen >= 0) {
        fdt_setprop_string(linux_tree, chosen, "zboot,bootmenu-version", "crown-prototype-2");
        fdt_setprop_u32(linux_tree, chosen, "zboot,android-fdt-valid", android_valid);
        fdt_setprop_u64(linux_tree, chosen, "zboot,sboot-fdt-address", (unsigned long)sboot_fdt);
        fdt_setprop_u32(linux_tree, chosen, "zboot,menu-framebuffer-ready", fb_info != 0);
    }
    if (fb_info) {
        fb_info->scale_f = 4;
        memset(fb_info->address, 0, (unsigned long)fb_info->width *
                fb_info->height * fb_info->stride);
    }
    printk(KERN_INFO, "\nGALAXY NOTE9 - BOOT MENU\n\n");
    printk(KERN_INFO, "Volume down: ztOS (default)\n");
    printk(KERN_INFO, "Volume up:   LineageOS / Android\n");
    printk(KERN_INFO, "Power:       start selected system\n\n");
    printk(KERN_INFO, "Selected: ztOS. Starts after 8 seconds.\n");
    if (!android_valid)
        printk(KERN_WARNING, "Android unavailable: Samsung boot tree not validated.\n");
    present_menu();
    if (f < 1000 || f > 1000000000UL)
        return; /* Keep default if the generic timer isn't usable. */
    start = ticks();
    last_pet = start;
    changed = start;
    deadline = start + f * 30;
    for (;;) {
        now = ticks();
        if (now >= deadline || now - changed >= f * 8)
            break;
        if (now - last_pet >= f) {
            REG32(0x10060008) = 23805;
            last_pet = now;
        } /* A stalled timer must stop feeding the recovery watchdog. */
        current = keys();
        pressed = current & ~previous;
        previous = current;
        if (pressed & 2) {
            selected = 0;
            changed = now;
            printk(KERN_INFO, "Selected: ztOS\n");
            present_menu();
        } else if ((pressed & 1) && android_valid) {
            selected = 1;
            changed = now;
            printk(KERN_INFO, "Selected: LineageOS / Android\n");
            present_menu();
        }
        if (pressed & 4)
            break;
    }
    if (selected) {
        ret = start_android();
        printk(KERN_ERR, "Android handoff failed (%d), starting ztOS.\n", ret);
    }
    REG32(0x10060008) = 23805;
}
