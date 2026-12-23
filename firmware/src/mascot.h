#ifndef MASCOT_H
#define MASCOT_H
#include <lvgl.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* The animated starburst between the two dials. LVGL thread only. */
#define MASCOT_W 112
#define MASCOT_H_PX 112
#define MASCOT_Y 48
#define MASCOT_RESET_CX 102
#define MASCOT_RESET_Y 194
enum mascot_mood { MASCOT_CALM, MASCOT_READY, MASCOT_WORKING, MASCOT_NEEDS_YOU, MASCOT_FAILED };
void mascot_build(lv_obj_t *parent);
void mascot_gone(void);			/* the screen was deleted */
/* One scene, three characters: the crab for Claude, a robot for Codex, a
 * llama for local models. AT_LEFT is the Local page's corner; AT_ALONE is the
 * middle with nothing around it. */
enum mascot_skin { SKIN_CRAB, SKIN_BOT, SKIN_LLAMA };
enum mascot_place { AT_NONE, AT_STAGE, AT_LEFT, AT_ALONE };
#define MASCOT_LEFT_CX 64
void mascot_show(enum mascot_skin who, enum mascot_place where);
void mascot_bot_mood(enum mascot_mood m);
void mascot_mood(enum mascot_mood m);
void mascot_pause(bool paused);		/* asleep, or something covers it */
void mascot_sparkle(void);		/* a usage figure moved */
/* Claude's figures, once a second, whichever page shows: percent (-1 unknown)
 * and seconds to each reset (-1 unknown). The crab learns from these. */
void mascot_usage(int s_pct, int32_t s_in, int w_pct, int32_t w_in);
/* And the page in front's: its reset times, pace marks and facts. */
void mascot_view(int s_pct, int32_t s_in, int w_pct, int32_t w_in);
/* "5:20 PM"; with `day`, "Wed 10:00 PM". `t` is local seconds since 1970. */
void mascot_fmt_time(int64_t t, bool day, char *buf, size_t n);
/* From the USB cable: who it is for. NULL or -1 leaves a thing as it was. */
void mascot_setup(const char *name, const char *msg, int bday_mmdd, int led_order, bool arm, bool reset);
void mascot_ctx(int row, int rows, int pct, int32_t age_s);	/* one open chat; pct -1 unknown */
void mascot_test(int what);		/* see mascot.c */
void mascot_fmt_date(int64_t t, char *buf, size_t n);	/* "Tue Dec 22" */
#endif
