#ifndef TOKEN_LINE_H
#define TOKEN_LINE_H
#include <lvgl.h>
#include <stdbool.h>
/*
 * "Today 3.1M . Dec 84.2M . 2026 1.3B+" under the dials, for the provider
 * whose page it is, from the app's `tok` lines (pc/token_days.py). The plus
 * is for a year whose start was not counted. LVGL thread only.
 */
#define TOKEN_LINE_Y 208
void token_line_msg(const char *json);
bool token_line_has(const char *tag);
void token_line_build(lv_obj_t *parent);
void token_line_gone(void);
void token_line_show(const char *tag);		/* NULL hides it */
void token_line_opa(lv_opa_t o);
#endif
