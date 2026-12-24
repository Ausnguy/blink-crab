#ifndef TOUCH_CYD_H
#define TOUCH_CYD_H
#include <stdbool.h>
#include "touch_math.h"
/* The touch chip, read steadily while a finger is down (touch_cyd.c). */
void touch_set_map(const struct touch_map *t);
void touch_default_map(struct touch_map *t);
/* While set, nothing else hears the panel: the setup reads it raw. */
void touch_setup_mode(bool on);
/* The finger now. False when it is up. `seq` moves with every reading. */
bool touch_raw(int *rx, int *ry, unsigned *seq);
void touch_seen(int *z, int *dx, int *dy);
#endif
