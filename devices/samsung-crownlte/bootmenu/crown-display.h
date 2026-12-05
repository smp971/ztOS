/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef CROWN_BOOTMENU_DISPLAY_H
#define CROWN_BOOTMENU_DISPLAY_H
#include <stdint.h>

/* Exynos9810 has six DECON windows, enabled in bit zero of each nibble.
 * Its command-mode panel needs a global/window shadow request as well as
 * an unmasked TE trigger, even when only framebuffer contents changed.
 */
static inline uint32_t crown_decon_update_request(uint32_t data_path)
{
    uint32_t windows = 0;
    unsigned int win;
    for (win = 0; win < 6; win++)
        if (data_path & (1U << (win * 4)))
            windows |= 1U << win;
    return windows ? (1U << 31) | windows : 0;
}

static inline uint32_t crown_decon_unmask(uint32_t trigger)
{
    return (trigger | 1U) & ~(1U << 4);
}
#endif
