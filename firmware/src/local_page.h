#ifndef LOCAL_PAGE_H
#define LOCAL_PAGE_H
#include <lvgl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/*
 * The Local page: what the models running on this computer are doing, from
 * the app's `local` lines (pc/local_models.py). One object that draws itself,
 * over the dials and under the header. LVGL thread only.
 */
enum local_state { LOCAL_NONE, LOCAL_EMPTY, LOCAL_WAKE, LOCAL_LOAD, LOCAL_GEN };
enum local_show { LOCAL_HIDE, LOCAL_PAGE, LOCAL_NO_OTHER };
void local_page_build(lv_obj_t *parent);
void local_page_gone(void);
/* LOCAL_NO_OTHER: the second provider's page while there is none; `who` is
 * the one that is missing, "Codex" or "Claude". */
void local_page_show(enum local_show s, const char *who);
void local_page_line(const char *json);
void local_page_tick(void);			/* once a second */
void local_page_repaint(void);			/* a new theme */
enum local_state local_page_state(void);
/* `age`, seconds since the desk was last busy, or less if a local model has
 * answered since: the board must not doze off beside one at work. */
int32_t local_page_awake_s(int32_t age);
int local_page_tps(void);			/* whole tokens a second, 0 unknown */
bool local_page_fact(int i, char *buf, size_t n);	/* for the llama to say */
#endif
