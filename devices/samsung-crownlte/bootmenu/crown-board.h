/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef CROWN_BOOTMENU_BOARD_H
#define CROWN_BOOTMENU_BOARD_H
#include <stdint.h>

/* Exynos9810 ALIVE starts with ETC1 at offset 0. GPA0/GPA2 follow it;
 * offsets verified against exynos9810_pin_banks0 in the accepted kernel. */
#define CROWN_GPA0_DAT 0x14050024UL
#define CROWN_GPA2_DAT 0x14050064UL

/* The Exynos9810 timer DT specifies this because sboot does not initialize
 * CNTFRQ_EL0. Its arbitrary contents must not govern menu deadlines. */
#define CROWN_COUNTER_HZ 26000000UL

static inline unsigned int crown_keys_decode(uint32_t gpa0, uint32_t gpa2)
{
    uint32_t v = ~gpa0, p = ~gpa2;
    return ((v >> 3) & 1) | (((v >> 4) & 1) << 1) | (((p >> 4) & 1) << 2);
}
#endif
