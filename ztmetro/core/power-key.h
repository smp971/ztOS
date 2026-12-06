/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef ZTMETRO_POWER_KEY_H
#define ZTMETRO_POWER_KEY_H
#include <stdbool.h>
#include <stdint.h>

#define POWER_HOLD_MS 900U
enum power_key_action { POWER_KEY_NONE, POWER_KEY_WAKE, POWER_KEY_TOGGLE, POWER_KEY_MENU };
struct power_key_state { bool down, long_sent, woke; uint32_t started; };

static inline enum power_key_action power_key_down(struct power_key_state *s, uint32_t now, bool screen_on)
{
    if (s->down) return POWER_KEY_NONE;
    *s = (struct power_key_state){ .down=true, .woke=!screen_on, .started=now };
    return s->woke ? POWER_KEY_WAKE : POWER_KEY_NONE;
}
static inline enum power_key_action power_key_held(struct power_key_state *s, uint32_t now)
{
    if (!s->down || s->long_sent || (uint32_t)(now-s->started)<POWER_HOLD_MS) return POWER_KEY_NONE;
    s->long_sent=true;
    return POWER_KEY_MENU;
}
static inline enum power_key_action power_key_up(struct power_key_state *s, uint32_t now)
{
    enum power_key_action action=POWER_KEY_NONE;
    if (s->down && !s->long_sent)
        action=(uint32_t)(now-s->started)>=POWER_HOLD_MS ? POWER_KEY_MENU : (s->woke ? POWER_KEY_NONE : POWER_KEY_TOGGLE);
    *s=(struct power_key_state){0};
    return action;
}
static inline void power_key_cancel(struct power_key_state *s) { *s=(struct power_key_state){0}; }

/* Three stacked rows: power off, restart, cancel. Gaps/body/outside do
 * nothing. A destructive action needs down/up in the same row. */
static inline int power_menu_hit(double x, double y, double width, double top, double height)
{
    if (x<24 || x>width-24 || height<=0) return -1;
    for (int row=0; row<3; row++) {
        double start=top+row*(height+12);
        if (y>=start && y<=start+height) return row;
    }
    return -1;
}
static inline bool power_menu_commit(int down, int up, bool cancelled)
{
    return !cancelled && down>=0 && down<3 && down==up;
}
#endif
