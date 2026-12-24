#ifndef TOUCH_CAL_H
#define TOUCH_CAL_H
#include <stdbool.h>
/*
 * Touch setup: five dots to tap, and this panel's own map comes out of it and
 * stays on the board. Every one of these panels reads a little differently.
 * From Settings > About, by holding the BOOT button on the back for a second
 * (which works however far off the touch is), or a `crab` line with "cal".
 * LVGL thread only. Weak: the host builds have no panel.
 */
void touch_cal_init(void) __attribute__((weak));
void touch_cal_start(void) __attribute__((weak));
#endif
