/*
 * A pixel crab for the middle of the gauge screen, dressed for Christmas.
 *
 * Everything is a filled box, so a frame is cheap: compose() lists the boxes
 * once per frame and draw_cb() paints the ones that touch the strip being
 * drawn. Integer maths only, no allocation of its own. Progress `u` runs
 * 0..1024; every move starts and ends standing still.
 */
#include "mascot.h"
#include "crab.h"
#include "local_page.h"
#include "mascot_draw.h"
#include "theme.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define FRAME_MS 60
#define MAXB 170
#define FLAKES 12
#define CX (MASCOT_W / 2)
#define GROUND 104
#define CLAY 0xD97757
#define CLAY_D 0xB85C3E
#define INK 0x17110F
#define SNOW 0xFFFFFF
#define RED 0xD7263D
#define GREEN 0x2FBF71
#define GOLD 0xFFC94D
#define PINK 0xFF6FA5
#define PURPLE 0x8B5CF6
#define ORANGE 0xFF8A1F
#define BLUE 0x4DA3FF

enum move { M_REST, M_SCUTTLE, M_WAVE, M_JUMP, M_DANCE, M_TURN, M_GIFT, M_LOOK, M_LOVE, M_DIZZY, M_STRETCH, M_YAWN, M_COUNT };
#define M_PICKS M_LOVE		/* the rest happen for a reason */
enum season { S_NONE, S_XMAS, S_NEWYEAR, S_LOVE, S_PATRICK, S_SPOOKY, S_BDAY };

static lv_obj_t *obj, *word, *at_s, *at_w;
static bool paused, shown, xmas = true;
static enum season sea = S_XMAS;
static struct crab_save me;
static bool me_loaded;
static uint32_t clock_real;		/* ms, never paused */
static bool task_on;
static uint32_t task_t0, done_t0, level_t0, wear_t0;
static bool done_lit, level_lit, wearing;
static enum outfit wear;
static lv_obj_t *tick_s, *tick_w, *gift_o, *gift_title, *gift_text, *gift_hint;
static bool gift_open;
static uint32_t wait_t0;
static int8_t ctx[4] = { -1, -1, -1, -1 };
static bool ctx_told;
static bool dirty;			/* unsaved, but not worth a write yet */
static uint32_t saved_t0, fire_t0;
static bool fire;			/* a milestone's fireworks */
static int visitor = -1;		/* who is passing by */
static uint32_t vis_t, vis_next = 420000;	/* on the scene's own clock */
static uint32_t gift_t0;

/* Firmware only (crab_hw.c); the preview has none of them. */
extern void crab_hw_load(struct crab_save *s) __attribute__((weak));
extern void crab_hw_save(struct crab_save *s) __attribute__((weak));
extern void crab_hw_led(const uint8_t v[3]) __attribute__((weak));
extern bool crab_hw_quiet(void) __attribute__((weak));
static void save_me(void)
{
	if (crab_hw_save != 0) {
		crab_hw_save(&me);
	}
	dirty = false;
	saved_t0 = clock_real;
}
static enum mascot_mood mood, bot_mood;
static enum mascot_skin skin;
static enum mascot_place place;
static enum mascot_mood mood_now(void)
{
	return skin == SKIN_BOT ? bot_mood : skin == SKIN_LLAMA ? MASCOT_CALM : mood;
}
static enum move move;
static uint32_t move_t, word_t, clock_ms, spark_t = 100000;
static uint8_t word_i;
static uint32_t seed = 0x5EED1225;
static struct { int16_t x, y, w, h; uint32_t rgb; bool round; } box[MAXB];
static int nbox;
static struct { int16_t x, y16; uint8_t v, r; } flake[FLAKES];

static const char *const w_calm[] = { "Snow day", "Cozy", "Humming", "Hot cocoa?" };
static const char *const w_ready[] = { "Ta-da!", "Your turn", "All wrapped!", "Ho ho ho!" };
static const char *const w_work[] = { "Wrapping...", "Jingling...", "Sleighing...", "Baking...",
	"Elfing...", "Decorating...", "Caroling...", "Unwrapping...", "Snowballing...", "Merrying..." };
static const char *const w_need[] = { "Need you!", "Psst...", "Over here!" };
static const char *const w_fail[] = { "Bah humbug", "Uh oh..." };
static const char *const n_calm[] = { "Hanging out", "Daydreaming", "Stretching", "Just vibing" };
static const char *const n_ready[] = { "All done!", "Your turn", "Ta-da!", "Ready" };
static const char *const n_work[] = { "Pondering...", "Brewing...", "Noodling...", "Conjuring...",
	"Percolating...", "Tinkering...", "Scheming...", "Simmering...", "Scuttling...", "Cooking..." };
static const char *const b_calm[] = { "Standing by", "Beep boop", "Defragging", "Compiling joy" };
static const char *const b_ready[] = { "Shipped it!", "Your turn", "Exit code 0", "All green!" };
static const char *const b_work[] = { "Refactoring...", "Compiling...", "Linting...", "Patching...", "Running tests..." };
static const char *const b_need[] = { "Approve?", "Need you!", "Over here!" };
static const char *const b_fail[] = { "Exit code 1", "Stack trace!" };
static const char *const l_gen[] = { "Spitting tokens", "No cloud!", "Trotting...", "Running hot" };
static const char *const l_load[] = { "Warmed up", "Chewing...", "Ask me stuff", "All local" };
static const char *const l_bed[] = { "Zzz...", "Napping", "Counting sheep", "Low power" };
static const char *const l_wake[] = { "Waking up...", "Stretching...", "Coffee first..." };
static const char *const l_none[] = { "Anyone home?", "Zzz...", "So quiet...", "Got llamas?" };
static const char *const n_fail[] = { "Uh oh...", "Oops" };

static uint32_t rnd(uint32_t n)
{
	seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
	return seed % n;
}
/* deg: whole degrees; amp px */
static int32_t wob(int32_t deg, int32_t amp)
{
	deg %= 360;
	return (lv_trigo_sin((int16_t)(deg < 0 ? deg + 360 : deg)) * amp) / 32768;
}
static int32_t absi(int32_t v) { return v < 0 ? -v : v; }
static int32_t hump(int32_t u) { return wob(u * 180 / 1024, 1024); }	/* 0..1024..0 */

static void add(int x, int y, int w, int h, uint32_t rgb, bool round)
{
	if (nbox < MAXB && w > 0 && h > 0) {
		box[nbox].x = (int16_t)x; box[nbox].y = (int16_t)y;
		box[nbox].w = (int16_t)w; box[nbox].h = (int16_t)h;
		box[nbox].rgb = rgb; box[nbox].round = round;
		nbox++;
	}
}

static uint32_t move_ms(enum move m)
{
	static const uint16_t ms[M_COUNT] = { 2400, 3600, 2100, 1700, 3000, 1500, 3600, 2600, 2400, 3000, 2600, 3000 };

	if (m == M_REST) {
		return mood_now() == MASCOT_WORKING ? 2600 : mood_now() == MASCOT_NEEDS_YOU ? 240 : ms[m];
	}
	return ms[m];
}

static int hour_now(void);
static void next_move(void)
{
	static enum move last;
	enum move m;

	move_t = 0;
	if (mood_now() == MASCOT_FAILED || move != M_REST) {
		move = M_REST;
		return;
	}
	if (mood_now() == MASCOT_NEEDS_YOU) {
		move = rnd(2) ? M_JUMP : M_WAVE;
		return;
	}
	do {
		m = (enum move)(1 + rnd(M_PICKS - 1));
	} while (m == last || (m == M_GIFT && !xmas) ||
		 (skin != SKIN_CRAB && (m == M_GIFT || m == M_TURN)));
	if ((hour_now() >= 22 || hour_now() < 5) && rnd(3) == 0) {
		m = skin == SKIN_CRAB ? M_YAWN : M_LOOK;
	}
	last = move = m;
}

/* Firmware only: local seconds since 1970, -1 until the computer has told us. */
extern int64_t net_time_local_s(void) __attribute__((weak));
static int64_t local_now(void) { return net_time_local_s != 0 ? net_time_local_s() : -1; }

static const char *const wday[] = { "Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed" };

void mascot_fmt_time(int64_t t, bool day, char *buf, size_t n)
{
	int m = (int)(t % 86400 / 60), h = m / 60;

	snprintf(buf, n, "%s%s%d:%02d %s", day ? wday[t / 86400 % 7] : "", day ? " " : "",
		 h % 12 ? h % 12 : 12, m % 60, h < 12 ? "AM" : "PM");
}

/* Days since 1970 to month (0-11) and day (1-31). */
static void month_day(int64_t t, int *mo, int *d)
{
	static const uint8_t len[] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
	int c = (int)((t / 86400 + 731) % 1461);	/* 1968 was a leap year */
	bool leap = c < 366;
	int y = leap ? c : (c - 366) % 365;

	for (*mo = 0; *mo < 11; (*mo)++) {
		int l = len[*mo] + (*mo == 1 && leap);

		if (y < l) {
			break;
		}
		y -= l;
	}
	*d = y + 1;
}

void mascot_fmt_date(int64_t t, char *buf, size_t n)
{
	static const char *const mon[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
					   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	int mo, d;

	month_day(t, &mo, &d);
	snprintf(buf, n, "%s %s %d", wday[t / 86400 % 7], mon[mo], d);
}

enum { V_UFO, V_SNOWMAN, V_STAR, V_BABY, V_DUCK, V_GHOST, V_CAT, V_BALLOON, V_ROCKET, V_BUTTERFLY,
       V_PENGUIN, V_GOLD, V_COUNT };
static void levelled(int was);
static int use_s = -1, use_w = -1;
static int32_t in_s = -1, in_w = -1;
/* The page in front, which is not always the crab's own Claude. */
static int v_s = -1, v_w = -1;
static int32_t vin_s = -1, vin_w = -1;
static char fact[32];
static uint8_t fact_i;
static bool said_fact;
static struct { char text[24]; uint32_t rgb; } news[3];	/* said next, in order */
static int n_news;

static void tell(const char *t, uint32_t rgb)
{
	if (n_news < 3) {
		snprintf(news[n_news].text, sizeof(news[0].text), "%s", t);
		news[n_news++].rgb = rgb;
	}
}

/* Seconds until a window fills at its average rate so far; -1 when it will not
 * fill before it resets, -2 when it is too early to say. */
static int32_t fills_in(int pct, int32_t left, int32_t window)
{
	int32_t gone = window - left;

	if (pct < 3 || left <= 0 || gone < window / 20) {
		return -2;
	}
	int64_t t = (int64_t)(100 - pct) * gone / pct;

	return t < left ? (int32_t)t : -1;
}

static bool timer_said;

/* "Working 2h 58m", but "Working 12h": what fits under the crab. */
static void hours(char *b, const char *what, uint32_t min, const char *end)
{
	if (min < 600) {
		snprintf(b, 24, "%s %uh %um%s", what, (unsigned)(min / 60), (unsigned)(min % 60), end);
	} else {
		snprintf(b, 24, "%s %uh%s", what, (unsigned)(min / 60 > 999 ? 999 : min / 60), end);
	}
}

static int ctx_max(void)
{
	int m = -1;

	for (int i = 0; i < 4; i++) {
		m = LV_MAX(m, ctx[i]);
	}
	return m;
}

void mascot_ctx(int row, int rows, int pct, int32_t age_s)
{
	for (int i = LV_MAX(rows, 0); i < 4; i++) {
		ctx[i] = -1;
	}
	if (row >= 0 && row < 4 && row < rows) {
		ctx[row] = (int8_t)(age_s > 3600 ? -1 : pct);	/* an old chat is nobody's worry */
	}
	int m = ctx_max();

	if (m >= 75 && !ctx_told) {
		ctx_told = true;
		tell("Chat filling up", theme_pal()->mid);
		tell("Try /compact", theme_pal()->mid);
	} else if (m < 60) {
		ctx_told = false;
	}
}

/* The next useful thing to say, or false when there is nothing to report. */
static bool next_fact(uint32_t *rgb)
{
	const struct palette *p = theme_pal();
	int64_t now = local_now();
	char tm[20];

	/* How long it has been at it comes first, every time. */
	if (skin == SKIN_CRAB && mood == MASCOT_WORKING && task_on && clock_real - task_t0 >= 60000 && !timer_said) {
		uint32_t m = (clock_real - task_t0) / 60000;

		timer_said = true;
		*rgb = p->text;
		if (m < 60) {
			snprintf(fact, sizeof(fact), "Working %u min", (unsigned)m);
		} else {
			hours(fact, "Working", m, "");
		}
		return true;
	}
	timer_said = false;
	int full = ctx_max();

	for (int tries = 0; tries < 10; tries++) {
		int k = fact_i++ % 10;

		if (skin != SKIN_CRAB && k > 2) {
			continue;
		}

		if (k == 6) {
			int m = crab_fuel_min(&me, use_s);

			if (m < 0 || m > 300 || use_s >= 100) {
				continue;
			}
			*rgb = m < 30 ? p->mid : p->g1;
			if (m < 60) {
				snprintf(fact, sizeof(fact), "Fuel: ~%d min", m < 5 ? m : m / 5 * 5);
			} else {
				snprintf(fact, sizeof(fact), "Fuel: ~%dh %dm", m / 60, m % 60 / 10 * 10);
			}
			return true;
		}
		if (k == 7) {
			int used, of;

			if (use_w >= 100 || !crab_budget(&me, use_w, in_w, now, &used, &of)) {
				continue;
			}
			if (used < 1) {
				continue;	/* nothing to say yet */
			}
			snprintf(fact, sizeof(fact), "Today %d%% of %d%%", used, of);
			*rgb = used > of ? p->mid : p->text;
			return true;
		}
		if (k == 8) {			/* going to waste, and the week can spare it */
			if (use_s < 0 || use_s > 50 || in_s < 600 || in_s > 3600 ||
			    fills_in(use_w, in_w, 7 * 86400) >= 0 || use_w >= 90) {
				continue;
			}
			snprintf(fact, sizeof(fact), "%d%% unused!", 100 - use_s);
			*rgb = p->g1;
			return true;
		}
		if (k == 9) {
			if (full < 75) {
				continue;
			}
			snprintf(fact, sizeof(fact), "Chat %d%% full", full);
			*rgb = full >= 90 ? p->high : p->mid;
			return true;
		}
		bool wk = k == 1;
		int pct = wk ? v_w : v_s;
		int32_t left = wk ? vin_w : vin_s;

		*rgb = p->text;
		if (k == 3) {
			int n = crab_today(&me, now);

			if (n < 1) {
				continue;
			}
			snprintf(fact, sizeof(fact), n == 1 ? "1 prompt today"
				 : n < 100 ? "%d prompts today" : "%d prompts!", n);
			*rgb = p->g1;
			return true;
		}
		if (k == 4) {
			int n = crab_streak(&me, now);

			if (n < 2) {
				continue;
			}
			snprintf(fact, sizeof(fact), "%d-day streak!", n);
			*rgb = p->g2;
			return true;
		}
		if (k == 5) {
			if (me.tasks == 0 && me.seen == 0) {
				continue;
			}
			int met = 0;

			for (int i = 0; i < V_COUNT; i++) {
				met += me.seen >> i & 1;
			}
			if (met > 0 && (fact_i / 10) & 1) {
				snprintf(fact, sizeof(fact), "Found %d of %d", met, V_COUNT);
			} else {
				snprintf(fact, sizeof(fact), "Crab level %d", crab_level(me.xp));
			}
			*rgb = p->g2;
			return true;
		}
		if (k == 2) {
			int mo, d;

			if (now < 0) {
				continue;
			}
			month_day(now, &mo, &d);
			if (sea == S_BDAY) {
				snprintf(fact, sizeof(fact), "Happy Birthday!");
			} else if (sea == S_LOVE) {
				snprintf(fact, sizeof(fact), "Feel the love");
			} else if (sea == S_PATRICK) {
				snprintf(fact, sizeof(fact), "Feeling lucky");
			} else if (sea == S_SPOOKY) {
				snprintf(fact, sizeof(fact), d == 31 ? "Halloween!" : "Boo!");
			} else if (mo == 11 && d < 25) {
				snprintf(fact, sizeof(fact), d == 24 ? "Xmas tomorrow!"
					 : "%d days to Xmas", 25 - d);
			} else if (mo == 11 && d == 25) {
				snprintf(fact, sizeof(fact), "Merry Xmas!");
			} else if ((mo == 11 && d == 31) || (mo == 0 && d == 1)) {
				snprintf(fact, sizeof(fact), "Happy New Year!");
			} else {
				continue;
			}
			return true;
		}
		if (pct < 0 || left <= 0) {
			continue;
		}
		if (pct >= 100) {
			if (now < 0) {
				continue;
			}
			mascot_fmt_time(now + left + 30, false, tm, sizeof(tm));
			snprintf(fact, sizeof(fact), wk ? "Week used up" : "Back at %s", tm);
			*rgb = p->high;
			return true;
		}
		if (pct >= 90) {
			snprintf(fact, sizeof(fact), wk ? "Week: %d%% left" : "Only %d%% left!", 100 - pct);
			*rgb = p->high;
			return true;
		}
		int32_t f = fills_in(pct, left, wk ? 7 * 86400 : 5 * 3600);

		if (f == -2) {
			continue;
		}
		if (f < 0) {
			snprintf(fact, sizeof(fact), wk ? "Week on track" : "On track");
			*rgb = p->low;
		} else if (now < 0) {
			continue;
		} else if (wk) {
			snprintf(fact, sizeof(fact), "Week full %s", wday[(now + f) / 86400 % 7]);
			*rgb = p->mid;
		} else {
			mascot_fmt_time(now + f, false, tm, sizeof(tm));
			snprintf(fact, sizeof(fact), "Full ~%s", tm);
			*rgb = p->mid;
		}
		return true;
	}
	return false;
}

static void reset_label(lv_obj_t *l, int32_t left, bool day)
{
	int64_t now = local_now();
	char b[24] = "";

	if (now >= 0 && left > 0) {
		/* To the nearest minute, so it does not flicker between two. */
		mascot_fmt_time(now + left + 30, day, b, sizeof(b));
	}
	if (strcmp(lv_label_get_text(l), b) != 0) {
		lv_label_set_text(l, b);
	}
}

static void next_word(void);

/*
 * The pace tick: where the dial would be if the window were spent evenly. An
 * 18 px object on the ring, moved along it; the line is drawn at its angle.
 */
#define RING_CY 106
#define RING_R 40
static void place_tick(lv_obj_t *o, int cx, int32_t left, int32_t window)
{
	if (left <= 0 || left > window || !shown || place != AT_STAGE) {
		lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
		return;
	}
	int deg = 135 + (int)((int64_t)270 * (window - left) / window);

	if ((intptr_t)lv_obj_get_user_data(o) != deg) {
		lv_obj_set_user_data(o, (void *)(intptr_t)deg);
		lv_obj_align(o, LV_ALIGN_TOP_MID, cx + wob(deg + 90, RING_R),
			     RING_CY - 10 + wob(deg, RING_R));
		lv_obj_invalidate(o);
	}
	lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void tick_draw(lv_event_t *e)
{
	lv_obj_t *o = lv_event_get_target(e);
	int deg = (int)(intptr_t)lv_obj_get_user_data(o);
	lv_draw_line_dsc_t d;
	lv_area_t a;

	lv_obj_get_coords(o, &a);
	int x = (a.x1 + a.x2 + 1) / 2, y = (a.y1 + a.y2 + 1) / 2;
	int dx = wob(deg + 90, 8), dy = wob(deg, 8);

	lv_draw_line_dsc_init(&d);
	d.p1.x = x - dx; d.p1.y = y - dy;
	d.p2.x = x + dx; d.p2.y = y + dy;
	d.color = lv_color_hex(theme_pal()->bg);
	d.width = 6;
	lv_draw_line(lv_event_get_layer(e), &d);
	d.color = lv_color_hex(theme_pal()->text);
	d.width = 3;
	lv_draw_line(lv_event_get_layer(e), &d);
}

static uint32_t sec_t0;

void mascot_usage(int s_pct, int32_t s_in, int w_pct, int32_t w_in)
{
	bool fresh = use_s >= 5 && s_pct >= 0 && s_pct < use_s - 4;

	int was = crab_level(me.xp);

	/* On the clock's second, not on each call: a call can also be a repaint. */
	if (lv_tick_elaps(sec_t0) >= 900) {
		sec_t0 = lv_tick_get();
		dirty |= crab_second(&me, use_s, s_pct, w_pct, mood == MASCOT_WORKING, local_now());
	} else {
		s_pct = use_s < 0 ? s_pct : use_s;	/* counted next second */
	}
	levelled(was);
	if (dirty && lv_tick_elaps(saved_t0) > 15 * 60000) {
		save_me();
	}
	use_s = s_pct; in_s = s_in;
	use_w = w_pct; in_w = w_in;
	if (obj == NULL) {
		return;
	}
	if (fresh && skin == SKIN_CRAB) {			/* the five hours started over */
		tell("Fresh limit!", theme_pal()->low);
		spark_t = 0;
		next_word();
	}
}

void mascot_view(int s_pct, int32_t s_in, int w_pct, int32_t w_in)
{
	v_s = s_pct; vin_s = s_in;
	v_w = w_pct; vin_w = w_in;
	if (obj == NULL) {
		return;
	}
	place_tick(tick_s, -MASCOT_RESET_CX, s_in, 5 * 3600);
	place_tick(tick_w, MASCOT_RESET_CX, w_in, 7 * 86400);
	reset_label(at_s, s_in, false);
	reset_label(at_w, w_in, true);
}

static void say(const char *t, uint32_t rgb)
{
	word_t = 0;
	lv_label_set_text(word, t);
	lv_obj_set_style_text_color(word, lv_color_hex(rgb), 0);
}

#define PICK(a) ((a)[(word_i = (uint8_t)(word_i + 1 + rnd(2))) % (sizeof(a) / sizeof((a)[0]))])
#define TEAL 0x5FE3C0
#define WOOLLY 0xF4E7D0
/* The robot and the llama: what they are doing, and a fact between. */
static void friend_word(void)
{
	uint32_t rgb = theme_pal()->text;

	if (skin == SKIN_LLAMA) {
		static uint8_t f;

		if (!said_fact) {
			said_fact = true;
			if (local_page_fact(f++, fact, sizeof(fact))) {
				say(fact, theme_pal()->g2);
				return;
			}
		}
		said_fact = false;
		switch (local_page_state()) {
		case LOCAL_GEN:   say(PICK(l_gen), WOOLLY); break;
		case LOCAL_LOAD:  say(PICK(l_load), WOOLLY); break;
		case LOCAL_WAKE:  say(PICK(l_wake), WOOLLY); break;
		case LOCAL_EMPTY: say(PICK(l_bed), WOOLLY); break;
		default:          say(PICK(l_none), WOOLLY); break;
		}
		return;
	}
	if (!said_fact && bot_mood != MASCOT_NEEDS_YOU && bot_mood != MASCOT_FAILED && next_fact(&rgb)) {
		said_fact = true;
		say(fact, rgb);
		return;
	}
	said_fact = false;
	switch (bot_mood) {
	case MASCOT_READY:     say(PICK(b_ready), TEAL); break;
	case MASCOT_WORKING:   say(PICK(b_work), TEAL); break;
	case MASCOT_NEEDS_YOU: say(PICK(b_need), GOLD); break;
	case MASCOT_FAILED:    say(PICK(b_fail), 0xFF6B6B); break;
	default:               say(PICK(b_calm), TEAL); break;
	}
}

static void next_word(void)
{
	uint32_t rgb;

	if (skin != SKIN_CRAB) {	/* the crab's own news waits for it */
		friend_word();
		return;
	}
	if (n_news > 0) {
		said_fact = true;
		word_t = 0;
		lv_label_set_text(word, news[0].text);
		lv_obj_set_style_text_color(word, lv_color_hex(news[0].rgb), 0);
		memmove(&news[0], &news[1], sizeof(news) - sizeof(news[0]));
		n_news--;
		return;
	}
	/* Every other line is a fact, except while it is asking for help. */
	if (!said_fact && mood != MASCOT_NEEDS_YOU && mood != MASCOT_FAILED && next_fact(&rgb)) {
		said_fact = true;
		word_t = 0;
		lv_label_set_text(word, fact);
		lv_obj_set_style_text_color(word, lv_color_hex(rgb), 0);
		return;
	}
	if (mood == MASCOT_NEEDS_YOU && !said_fact && clock_real - wait_t0 >= 60000) {
		uint32_t m = (clock_real - wait_t0) / 60000;

		said_fact = true;
		word_t = 0;
		if (m < 60) {
			snprintf(fact, sizeof(fact), "Waiting %u min", (unsigned)m);
		} else {
			hours(fact, "Waiting", m, "");
		}
		lv_label_set_text(word, fact);
		lv_obj_set_style_text_color(word, lv_color_hex(m >= 5 ? theme_pal()->high : theme_pal()->mid), 0);
		return;
	}
	said_fact = false;
	lv_obj_set_style_text_color(word, lv_color_hex(CLAY), 0);
	const char *const *w = xmas ? w_calm : n_calm;
	uint32_t n = 4;

	switch (mood) {
	case MASCOT_READY:     w = xmas ? w_ready : n_ready; n = 4; break;
	case MASCOT_WORKING:   w = xmas ? w_work : n_work; n = 10; break;
	case MASCOT_NEEDS_YOU: w = w_need; n = 3; break;
	case MASCOT_FAILED:    w = xmas ? w_fail : n_fail; n = 2; break;
	default: break;
	}
	word_i = (uint8_t)((word_i + 1 + rnd(n - 1)) % n);
	word_t = 0;
	lv_label_set_text_static(word, w[word_i]);
}

static void gift(int x, int y, int s)		/* bottom centre, size s */
{
	add(x - s / 2, y - s, s, s, GREEN, false);
	add(x - 2, y - s, 4, s, GOLD, false);
	add(x - s / 2 - 1, y - s - 1, s + 2, 5, RED, false);
	add(x - 6, y - s - 5, 5, 4, GOLD, false);
	add(x + 1, y - s - 5, 5, 4, GOLD, false);
}

static void heart(int x, int y, int s, uint32_t c)
{
	add(x - 3 * s + s / 2, y, 2 * s, s, c, false);
	add(x + s / 2, y, 2 * s, s, c, false);
	add(x - 3 * s - s / 2, y + s, 7 * s, 2 * s, c, false);
	add(x - 2 * s - s / 2, y + 3 * s, 5 * s, s, c, false);
	add(x - s - s / 2, y + 4 * s, 3 * s, s, c, false);
	add(x - s / 2, y + 5 * s, s, s, c, false);
}

/* (x, y): the middle of the head's top edge. `w` scales with a turn. */
static void wear_it(enum outfit o, int x, int y, int lean, int turn, int look)
{
#define W(v) ((v) * turn / 1024)
	switch (o) {
	case O_SHADES:
		add(x - W(26), y + 8, W(52), 3, INK, false);
		add(x - W(21) + look, y + 8, W(17), 11, INK, false);
		add(x + W(4) + look, y + 8, W(17), 11, INK, false);
		add(x - W(18) + look, y + 10, W(5), 3, BLUE, false);
		add(x + W(7) + look, y + 10, W(5), 3, BLUE, false);
		break;
	case O_PARTY:
		add(x - W(13), y - 5, W(26), 6, PINK, false);
		add(x - W(10) + lean / 4, y - 10, W(20), 6, GOLD, false);
		add(x - W(7) + lean / 3, y - 15, W(14), 6, BLUE, false);
		add(x - W(4) + lean / 2, y - 20, W(8), 6, PINK, false);
		add(x - 4 + lean / 2, y - 26, 8, 8, GOLD, true);
		break;
	case O_COWBOY:
		add(x - W(34), y - 5, W(68), 5, 0x8A5A2B, false);
		add(x - W(36), y - 8, W(8), 5, 0x8A5A2B, false);
		add(x + W(28), y - 8, W(8), 5, 0x8A5A2B, false);
		add(x - W(18), y - 18, W(36), 13, 0x8A5A2B, false);
		add(x - W(14), y - 21, W(11), 4, 0x8A5A2B, false);
		add(x + W(3), y - 21, W(11), 4, 0x8A5A2B, false);
		add(x - W(18), y - 9, W(36), 4, GOLD, false);
		break;
	case O_WIZARD:
		add(x - W(30), y - 4, W(60), 5, PURPLE, false);
		add(x - W(18), y - 10, W(36), 7, PURPLE, false);
		add(x - W(13) + lean / 3, y - 16, W(26), 7, PURPLE, false);
		add(x - W(8) + lean / 2, y - 22, W(17), 7, PURPLE, false);
		add(x - W(3) + lean, y - 27, W(10), 6, PURPLE, false);
		add(x - W(9), y - 9, 4, 4, GOLD, false);
		add(x + W(5), y - 15, 3, 3, GOLD, false);
		add(x - W(2), y - 20, 3, 3, GOLD, false);
		break;
	case O_TOPHAT:
		add(x - W(26), y - 4, W(52), 5, sea == S_PATRICK ? GREEN : 0x3A3F4B, false);
		add(x - W(17), y - 23, W(34), 20, sea == S_PATRICK ? GREEN : 0x3A3F4B, false);
		add(x - W(17), y - 9, W(34), 5, sea == S_PATRICK ? GOLD : RED, false);
		break;
	case O_CROWN:
		add(x - W(20), y - 9, W(40), 9, GOLD, false);
		for (int i = -1; i <= 1; i++) {
			add(x + W(i * 16) - W(4), y - 17, W(8), 9, GOLD, false);
			add(x + W(i * 16) - 3, y - 21, 6, 6, i ? RED : BLUE, true);
		}
		break;
	default:
		break;
	}
#undef W
}

static void hat(int x, int y, int lean, int turn)	/* bottom centre of the trim */
{
	int w = 44 * turn / 1024;

	add(x - w / 2 + 3, y - 12, w - 6, 7, RED, false);
	add(x - w / 2 + 7 + lean / 3, y - 18, w - 15, 7, RED, false);
	add(x - w / 4 + 1 + lean * 2 / 3, y - 23, w / 2, 6, RED, false);
	add(x - 2 + lean, y - 27, 14 * turn / 1024 + 2, 5, RED, false);
	add(x + 9 + lean, y - 25, 9, 9, SNOW, true);
	add(x - w / 2, y - 6, w, 7, SNOW, false);
}

static const char *const v_name[V_COUNT] = { "UFO", "Snowman", "Star", "Baby crab", "Duck",
	"Ghost", "Cat", "Balloon", "Rocket", "Butterfly", "Penguin", "Gold crab" };
#define VIS_MS 26000

/* Fliers cross under the lights, walkers in front of the crab. */
static void draw_visitor(void)
{
	int go = (int)(vis_t * 1024 / VIS_MS), f = (int)(vis_t / 180) & 1;
	bool air = (1 << visitor) & (1 << V_UFO | 1 << V_STAR | 1 << V_GHOST | 1 << V_BALLOON |
				     1 << V_ROCKET | 1 << V_BUTTERFLY);
	int x = -14 + go * 140 / 1024, y = air ? 22 + wob((int)vis_t / 6, 4) : GROUND + 2 - f;

	switch (visitor) {
	case V_UFO:
		add(x - 5, y - 6, 10, 8, 0x9BE7FF, true);
		add(x - 12, y - 1, 24, 7, 0xAEB6C4, true);
		for (int i = -1; i <= 1; i++) {
			add(x + i * 7 - 1, y + 2, 3, 3, f ? GREEN : GOLD, false);
		}
		break;
	case V_STAR:
		for (int i = 1; i < 5; i++) {
			add(x - 4 - i * 6, y - i, 5, 4 - i / 2, i & 1 ? GOLD : ORANGE, false);
		}
		add(x - 2, y - 6, 4, 12, GOLD, false); add(x - 6, y - 2, 12, 4, GOLD, false);
		add(x - 4, y - 4, 8, 8, GOLD, false);
		break;
	case V_GHOST:
		add(x - 7, y - 9, 14, 14, 0xE8ECFF, true); add(x - 7, y - 2, 14, 7, 0xE8ECFF, false);
		add(x - 7, y + 5, 4, 3, 0xE8ECFF, false); add(x + 3, y + 5, 4, 3, 0xE8ECFF, false);
		add(x - 4, y - 4, 3, 4, INK, false); add(x + 2, y - 4, 3, 4, INK, false);
		break;
	case V_BALLOON:
		add(x - 7, y - 11, 14, 16, RED, true); add(x - 4, y - 8, 3, 4, SNOW, true);
		add(x, y + 5, 1, 11, SNOW, false);
		break;
	case V_ROCKET:
		add(x - 8, y - 4, 16, 8, SNOW, false); add(x + 8, y - 2, 5, 4, RED, false);
		add(x - 10, y - 7, 5, 4, RED, false); add(x - 10, y + 3, 5, 4, RED, false);
		add(x + 1, y - 2, 4, 4, BLUE, true); add(x - 15 - f * 3, y - 2, 6 + f * 3, 4, ORANGE, false);
		break;
	case V_BUTTERFLY:
		add(x - (f ? 9 : 5), y - 7, f ? 8 : 4, 8, PURPLE, true); add(x + 1, y - 7, f ? 8 : 4, 8, PURPLE, true);
		add(x - (f ? 7 : 4), y, f ? 6 : 3, 6, PINK, true); add(x + 1, y, f ? 6 : 3, 6, PINK, true);
		add(x - 1, y - 6, 2, 12, SNOW, false);
		break;
	case V_SNOWMAN:
		add(x - 8, y - 14, 16, 15, SNOW, true); add(x - 6, y - 24, 12, 12, SNOW, true);
		add(x - 6, y - 26, 12, 3, INK, false); add(x - 4, y - 31, 8, 6, 0x3A3F4B, false);
		add(x - 3, y - 20, 2, 2, INK, false); add(x + 2, y - 20, 2, 2, INK, false);
		add(x, y - 17, 6, 2, ORANGE, false);
		break;
	case V_BABY:
	case V_GOLD: {
		uint32_t c = visitor == V_GOLD ? GOLD : 0xF0A080;

		add(x - 9, y - 14, 18, 11, c, false); add(x - 13, y - 10, 4, 4, c, false); add(x + 9, y - 10, 4, 4, c, false);
		add(x - 7, y - 3, 3, 4 - f, c, false); add(x + 4, y - 3, 3, 3 + f, c, false);
		add(x - 4, y - 11, 2, 4, INK, false); add(x + 3, y - 11, 2, 4, INK, false);
		if (visitor == V_GOLD) {
			add(x - 12 + f * 20, y - 19, 3, 3, SNOW, false); add(x + 8 - f * 14, y - 23, 3, 3, SNOW, false);
		}
		break;
	}
	case V_DUCK:
		add(x - 9, y - 10, 16, 9, GOLD, true); add(x + 1, y - 17, 9, 9, GOLD, true);
		add(x + 9, y - 13, 5, 3, ORANGE, false); add(x + 5, y - 15, 2, 2, INK, false);
		add(x - 4 + f * 3, y - 2, 4, 3, ORANGE, false);
		break;
	case V_CAT:
		add(x - 9, y - 10, 16, 7, 0x6B7280, false); add(x + 3, y - 16, 10, 9, 0x6B7280, false);
		add(x + 3, y - 19, 3, 4, 0x6B7280, false); add(x + 10, y - 19, 3, 4, 0x6B7280, false);
		add(x - 12, y - 17 + f * 2, 3, 9, 0x6B7280, false); add(x + 5, y - 13, 2, 2, GOLD, false); add(x + 9, y - 13, 2, 2, GOLD, false);
		add(x - 8, y - 3, 3, 4 - f, 0x6B7280, false); add(x + 3, y - 3, 3, 3 + f, 0x6B7280, false);
		break;
	default:	/* V_PENGUIN */
		add(x - 7, y - 20, 14, 19, 0x2B3550, true); add(x - 4, y - 14, 8, 12, SNOW, true);
		add(x - 4, y - 17, 2, 2, SNOW, false); add(x + 2, y - 17, 2, 2, SNOW, false);
		add(x - 2, y - 15, 4, 2, ORANGE, false); add(x - 6 + f, y - 2, 5, 3, ORANGE, false); add(x + 1 - f, y - 2, 5, 3, ORANGE, false);
		break;
	}
}

static void visit(int who)
{
	visitor = who;
	vis_t = 0;
}

static void visitors(void)		/* once a frame */
{
	if (skin != SKIN_CRAB) {
		return;
	}
	if (visitor >= 0) {
		vis_t += FRAME_MS;
		if (vis_t >= VIS_MS) {
			visitor = -1;
		}
	} else if (clock_ms >= vis_next) {
		/* Every 25 to 70 minutes on the screen; the gold one seldom. */
		int who = (int)rnd(V_COUNT);

		vis_next = clock_ms + 1500000 + rnd(2700000);
		if (who == V_GOLD && rnd(4) != 0) {
			who = V_BABY;
		}
		visit(who);
	}
}

static bool catch_visitor(void)
{
	char t[24];

	if (visitor < 0) {
		return false;
	}
	bool first = !(me.seen >> visitor & 1);

	me.seen |= (uint16_t)(1u << visitor);
	snprintf(t, sizeof(t), first ? "New: %s!" : "Hi, %s!", v_name[visitor]);
	tell(t, first ? GOLD : PINK);
	if (first) {
		me.xp += 25;
		dirty = true;
		save_me();
	}
	visitor = -1;
	spark_t = 0;
	next_word();
	return true;
}

static int hour_now(void)
{
	int64_t n = local_now();

	return n < 0 ? 12 : (int)(n % 86400 / 3600);
}

static void compose(void)
{
	const struct palette *p = theme_pal();
	int32_t u = (int32_t)(move_t * 1024 / move_ms(move));
	int t = (int)(clock_ms % 360000);
	int dx = 0, dy = 0, turn = 1024, squash = 0, lean = wob(t / 6, 2);
	int la = 0, ra = 0;			/* how high each claw is held */
	int step = 0, look = 0, hatup = 0;
	bool shut = (t % 3300) < 130, laptop = false, type = false;
	enum mascot_mood cm = mood_now();
	bool crab = skin == SKIN_CRAB;

	u = u > 1024 ? 1024 : u;
	nbox = 0;

	/* the string of lights, twinkling, and what falls past it */
	if (sea != S_NONE) {
		static const uint32_t bulbs[][4] = {
			[S_XMAS] = { RED, GOLD, GREEN, BLUE },
			[S_NEWYEAR] = { GOLD, SNOW, GOLD, BLUE },
			[S_LOVE] = { PINK, RED, SNOW, PINK },
			[S_PATRICK] = { GREEN, GOLD, GREEN, SNOW },
			[S_SPOOKY] = { ORANGE, PURPLE, ORANGE, GREEN },
			[S_BDAY] = { PINK, GOLD, BLUE, GREEN },
		};
		const uint32_t *bulb = bulbs[sea];

		for (int i = 0; i < 8; i++) {
			int x = 3 + i * 14, y = 2 + ((i & 3) == 1 || (i & 3) == 2 ? 3 : 0);
			bool lit = ((t / 420) + i) % 3 != 0;

			add(x, y, 14, 1, p->grey, false);
			add(x + 4, y + 1, 6, 7, lit ? bulb[i & 3] : p->track, true);
		}
		for (int i = 0; i < FLAKES; i++) {
			add(flake[i].x + wob(t / 9 + i * 47, 3), flake[i].y16 / 16,
			    flake[i].r, flake[i].r, xmas ? SNOW : bulb[i & 3], sea != S_NEWYEAR && sea != S_BDAY);
		}
	}
	if (xmas) {
		add(6, GROUND - 1, MASCOT_W - 12, 6, SNOW, true);
		add(16, GROUND - 3, 26, 6, SNOW, true);
		add(68, GROUND - 3, 30, 6, SNOW, true);
	}

	switch (move) {
	case M_SCUTTLE:
		dx = wob(u * 720 / 1024, 15);
		step = (int)(move_t / 90) & 1 ? 1 : 2;
		look = wob(u * 720 / 1024 + 90, 5);
		lean = -look * 2;
		break;
	case M_WAVE:
		ra = 16 + wob((int)move_t * 360 / 420, 6);
		ra = ra * LV_MIN(1024, LV_MIN(u, 1024 - u) * 7) / 1024;
		look = 3;
		break;
	case M_JUMP: {
		int h = absi(wob(u * 360 / 1024, 100));	/* two hops */

		dy = -19 * h / 100;
		squash = h < 22 && u > 60 && u < 964 ? 5 : 0;
		la = ra = 14 * h / 100;
		hatup = 9 * h * h / 10000;
		break;
	}
	case M_DANCE:
		dx = wob((int)move_t * 360 / 1000, 7);
		dy = -absi(wob((int)move_t * 360 / 1000, 5));
		la = dx > 0 ? dx * 2 : 0;
		ra = dx < 0 ? -dx * 2 : 0;
		step = dx > 2 ? 1 : dx < -2 ? 2 : 0;
		lean = dx;
		break;
	case M_TURN: {
		int c = wob(90 + u * 720 / 1024, 1024);

		turn = LV_MAX(absi(c), 120);
		dy = -absi(wob(u * 180 / 1024, 12));
		shut = shut || c < 0;		/* its back has no eyes */
		break;
	}
	case M_GIFT: {
		int k = LV_MIN(1024, LV_MIN(u, 1024 - u) * 6);

		la = ra = 24 * k / 1024;
		dy = -absi(wob((int)move_t * 360 / 700, 3));
		break;
	}
	case M_LOVE:
		dy = -absi(wob((int)move_t * 360 / 600, 6));
		dx = wob((int)move_t * 360 / 1200, 4);
		la = ra = 14;
		break;
	case M_DIZZY:
		dx = wob((int)move_t * 360 / 800, 6);
		squash = 2 + wob((int)move_t * 360 / 400, 2);
		lean = wob((int)move_t * 360 / 800, 6);
		break;
	case M_STRETCH:
		squash = -7 * hump(u) / 1024;
		la = ra = 24 * hump(u) / 1024;
		shut = u > 200 && u < 824;
		break;
	case M_YAWN:
		la = 10 * hump(u) / 1024;
		shut = u > 150 && u < 900;
		squash = -3 * hump(u) / 1024;
		break;
	case M_LOOK:
		look = wob(u * 720 / 1024, 6);
		shut = (u > 480 && u < 540);
		break;
	default:
		laptop = cm == MASCOT_WORKING;
		type = laptop;
		dy = wob(t * 360 / 2400, 100) > 40 ? 1 : 0;	/* breathing */
		break;
	}
	if (type) {
		int k = (int)(clock_ms / 120) & 3;

		la = k == 0 ? 4 : 0;
		ra = k == 2 ? 4 : 0;
	}
	if (cm == MASCOT_FAILED) {
		dx = (clock_ms / FRAME_MS) % 45 < 8 ? ((clock_ms / FRAME_MS) & 1 ? 3 : -3) : 0;
		squash = 5;
		lean = 7;
	}

	int x = CX + dx, bw = 60 * turn / 1024, bh = 36 - squash;
	int by = GROUND - 9 - bh + dy;			/* top of the body */
	int hw = bw / 2;
	uint32_t body = CLAY;

	if (!crab) {
		struct pose p2 = { .dx = dx, .dy = dy, .lean = lean, .la = la, .ra = ra, .look = look,
				   .ms = clock_ms, .shut = shut, .xmas = xmas, .mood = cm,
				   .happy = move == M_LOVE };

		if (skin == SKIN_BOT) {
			bot_draw(&p2);
		} else {
			llama_draw(&p2);
		}
		goto extras;
	}

	if (cm == MASCOT_NEEDS_YOU && (clock_ms / 300) & 1) {
		body = 0xF09A78;
	}
	/* legs, outer pair and inner pair, lifting in turn */
	for (int i = 0; i < 4; i++) {
		static const int8_t lx[4] = { -25, -13, 7, 19 };
		int lift = (step == 1 && !(i & 1)) || (step == 2 && (i & 1)) ? 4 : 0;

		add(x + lx[i] * turn / 1024, by + bh, LV_MAX(2, 6 * turn / 1024), 9 - lift, body, false);
	}
	/* claws: an arm and a pincer */
	if (turn > 500) {
		int ay = by + 15;

		add(x - hw - 10, ay - la, 11, 9, body, false);
		add(x + hw - 1, ay - ra, 11, 9, body, false);
		if (la > 9) {
			add(x - hw - 13, ay - la - 7, 5, 9, body, false);
			add(x - hw - 5, ay - la - 7, 4, 8, body, false);
		}
		if (ra > 9) {
			add(x + hw + 8, ay - ra - 7, 5, 9, body, false);
			add(x + hw + 1, ay - ra - 7, 4, 8, body, false);
		}
	}
	add(x - hw, by, bw, bh, body, false);

	/* face */
	int ey = by + 10, e = 13 * turn / 1024, ew = LV_MAX(2, 6 * turn / 1024);

	if (move == M_LOVE) {
		for (int s = -1; s <= 1; s += 2) {	/* ^ ^ */
			int ex = x + s * 13;

			add(ex - 5, ey + 5, 4, 3, INK, false); add(ex + 1, ey + 5, 4, 3, INK, false);
			add(ex - 3, ey + 2, 6, 3, INK, false);
		}
	} else if (move == M_DIZZY) {
		for (int s = -1; s <= 1; s += 2) {	/* pupils going round */
			int ex = x + s * 13, a = (int)move_t * 360 / 500;

			add(ex - 6, ey - 1, 12, 12, SNOW, true);
			add(ex - 2 + wob(a + 90, 3), ey + 3 + wob(a, 3), 5, 5, INK, true);
		}
	} else if (cm == MASCOT_FAILED) {
		for (int s = -1; s <= 1; s += 2) {	/* x x */
			int ex = x + s * 13;

			add(ex - 5, ey - 1, 3, 3, INK, false); add(ex + 2, ey - 1, 3, 3, INK, false);
			add(ex - 2, ey + 2, 4, 3, INK, false);
			add(ex - 5, ey + 5, 3, 3, INK, false); add(ex + 2, ey + 5, 3, 3, INK, false);
		}
	} else if (move != M_TURN || wob(90 + u * 720 / 1024, 1024) > 0) {
		int eh = shut ? 2 : 11, yy = shut ? ey + 5 : ey;

		if (type) {
			yy += 2;			/* eyes on the screen */
		}
		add(x - e - ew / 2 + look, yy, ew, eh, INK, false);
		add(x + e - ew / 2 + look, yy, ew, eh, INK, false);
	}
	static const uint8_t dress[] = { [S_NONE] = O_NONE, [S_XMAS] = O_SANTA, [S_NEWYEAR] = O_PARTY,
		[S_LOVE] = O_NONE, [S_PATRICK] = O_TOPHAT, [S_SPOOKY] = O_WIZARD, [S_BDAY] = O_PARTY };
	enum outfit o = me.outfit ? (enum outfit)(me.outfit - 1) : (enum outfit)dress[sea];

	if (me.outfit == 0 && o == O_NONE && sea == S_NONE) {
		o = crab_best_outfit(crab_level(me.xp));
	}
	if (wearing) {				/* a new one, tried on */
		o = wear;
	}
	if (xmas) {				/* scarf, with its tail */
		add(x - hw - 1, by + bh - 11, bw + 2, 6, GREEN, false);
		for (int i = 0; i < 4; i++) {
			add(x - hw + 4 + i * 15 * turn / 1024, by + bh - 11, 5 * turn / 1024, 6, SNOW, false);
		}
		if (!laptop && turn > 500) {
			add(x + 12, by + bh - 6, 8, 11, GREEN, false);
			add(x + 12, by + bh + 2, 8, 3, SNOW, false);
		}
	}
	if (o == O_SANTA) {
		hat(x, by + 2 - hatup, lean, turn);
	} else if (o != O_SHADES || !shut || move != M_TURN) {
		wear_it(o, x, by + 1 - hatup, lean, turn, look);
	}
	if (sea == S_SPOOKY) {			/* a pumpkin */
		add(8, GROUND - 13, 20, 14, ORANGE, true);
		add(16, GROUND - 17, 4, 5, GREEN, false);
		add(12, GROUND - 9, 4, 3, INK, false); add(20, GROUND - 9, 4, 3, INK, false);
		add(13, GROUND - 4, 10, 2, INK, false);
	} else if (sea == S_BDAY) {		/* a cake */
		add(87, GROUND - 9, 22, 10, PINK, false);
		add(87, GROUND - 11, 22, 4, SNOW, false);
		add(96, GROUND - 18, 3, 8, BLUE, false);
		add(95, GROUND - 23, 5, 5 + ((t / 200) & 1), GOLD, true);
	}
	if (move == M_YAWN && u > 250 && u < 800) {
		add(x - 4, ey + 11, 8, 8, INK, true);
	}
extras:;
	int hr = hour_now();

	if (move == M_LOVE || sea == S_LOVE) {
		for (int i = 0; i < 3; i++) {
			int p1 = (t / 2 + i * 340) % 1024;

			heart(CX + (i - 1) * 43 + wob(p1 + i * 90, 4), (i == 1 ? 34 : 74) - p1 * (i == 1 ? 24 : 60) / 1024,
			      p1 > 760 ? 1 : 2, i & 1 ? RED : PINK);
		}
	}
	if (crab && (hr >= 5 && hr < 10) && sea != S_BDAY && !laptop) {	/* coffee, steaming */
		add(94, GROUND - 11, 11, 12, SNOW, false); add(105, GROUND - 8, 3, 6, SNOW, false);
		add(95, GROUND - 11, 9, 2, 0x6F4E37, false);
		add(97 + wob(t / 4, 1), GROUND - 17, 2, 4, 0x9AA1AE, false);
		add(101 - wob(t / 4, 1), GROUND - 19, 2, 5, 0x9AA1AE, false);
	} else if (hr >= 22 || hr < 5) {			/* a moon */
		add(4, 14, 15, 15, 0xFFF1B8, true); add(9, 11, 14, 14, p->bg, true);
	}
	if (fire && crab) {
		uint32_t e = clock_real - fire_t0;

		for (int s = 0; s < 3; s++) {
			int age = (int)((e + (uint32_t)s * 400) % 1200), rr = 3 + age * 20 / 1200;
			int fx = 20 + s * 36, fy = s & 1 ? 20 : 30;

			for (int k = 0; k < 8 && age < 1000; k++) {
				add(fx + wob(k * 45 + 90, rr), fy + wob(k * 45, rr), 3, 3,
				    s == 0 ? GOLD : s == 1 ? PINK : BLUE, false);
			}
		}
	}
	if (visitor >= 0 && crab) {
		draw_visitor();
	}
	if (move == M_DIZZY && crab) {
		for (int i = 0; i < 4; i++) {
			int a = (int)move_t * 360 / 900 + i * 90;

			add(x + wob(a + 90, 30) - 3, by - 6 + wob(a, 6), 6, 6, GOLD, false);
		}
	}
	/* how far to the next level */
	if (me.xp > 0 && crab) {
		int lv = crab_level(me.xp);
		uint32_t a = crab_level_xp(lv), b = crab_level_xp(lv + 1);

		add(CX - 30, 110, 60, 2, p->track, false);
		add(CX - 30, 110, (int)(60 * (me.xp - a) / (b - a)), 2, p->g2, false);
	}
	if (laptop && crab) {
		add(x - 19, GROUND - 19, 38, 18, 0xC9CED8, false);
		add(x - 3, GROUND - 13, 6, 5, (clock_ms / 500) & 1 ? GOLD : CLAY_D, true);
		add(x - 23, GROUND - 2, 46, 3, 0x9AA1AE, false);
	}
	if (move == M_GIFT && crab) {
		int k = LV_MIN(1024, LV_MIN(u, 1024 - u) * 6);

		/* dropped from the sky, caught overhead, then tossed away */
		gift(x, by - 21 - (1024 - k) * 46 / 1024 - wob((int)move_t * 360 / 700, 2), 16);
	}
	if (cm == MASCOT_NEEDS_YOU && (clock_ms / 360) % 3) {
		add(MASCOT_W - 14, 34, 6, 15, GOLD, false);
		add(MASCOT_W - 14, 52, 6, 6, GOLD, false);
	}
	if (spark_t < 1100) {				/* the numbers just moved */
		int r = 14 + 38 * (int)spark_t / 1100, s = 6 - 4 * (int)spark_t / 1100;

		for (int k = 0; k < 8; k++) {
			add(CX + wob(k * 45 + 90, r), 60 + wob(k * 45, r), s, s,
			    k % 3 == 0 ? GOLD : k % 3 == 1 ? p->g1 : p->g2, false);
		}
	}
}

static void snowfall(void)
{
	for (int i = 0; i < FLAKES; i++) {
		flake[i].y16 = (int16_t)(flake[i].y16 + flake[i].v);
		if (flake[i].v == 0 || flake[i].y16 / 16 > GROUND - 2) {
			bool first = flake[i].v == 0;

			flake[i].x = (int16_t)(4 + rnd(MASCOT_W - 10));
			flake[i].y16 = (int16_t)(16 * (12 + (first ? rnd(85) : 0)));
			flake[i].v = (uint8_t)(12 + rnd(18));
			flake[i].r = (uint8_t)(2 + rnd(3));
		}
	}
}

static void draw_cb(lv_event_t *e)
{
	lv_layer_t *l = lv_event_get_layer(e);
	const lv_area_t was = l->_clip_area;
	lv_area_t clip;
	lv_draw_rect_dsc_t d;
	lv_area_t o, a;

	lv_obj_get_coords(obj, &o);
	/* A visitor walks in from outside: nothing may paint past the stage. */
	clip.x1 = LV_MAX(was.x1, o.x1); clip.y1 = LV_MAX(was.y1, o.y1);
	clip.x2 = LV_MIN(was.x2, o.x2); clip.y2 = LV_MIN(was.y2, o.y2);
	if (clip.x1 > clip.x2 || clip.y1 > clip.y2) {
		return;
	}
	l->_clip_area = clip;
	lv_draw_rect_dsc_init(&d);
	for (int i = 0; i < nbox; i++) {
		a.x1 = o.x1 + box[i].x;
		a.y1 = o.y1 + box[i].y;
		a.x2 = a.x1 + box[i].w - 1;
		a.y2 = a.y1 + box[i].h - 1;
		/* Not in this strip: do not spend a draw task on it. */
		if (a.x2 < clip.x1 || a.x1 > clip.x2 || a.y2 < clip.y1 || a.y1 > clip.y2) {
			continue;
		}
		d.bg_color = lv_color_hex(box[i].rgb);
		d.radius = box[i].round ? LV_RADIUS_CIRCLE : 0;
		lv_draw_rect(l, &d, &a);
	}
	l->_clip_area = was;
}

/* Firmware only. Settings covers the screen without replacing it; the clock
 * says which day of the year it is, or -1 while nobody has told it. */
extern bool ui_settings_busy(void) __attribute__((weak));

static void season(void)
{
	int64_t now = local_now();
	int mo, d;

	if (now < 0) {
		return;			/* as it was, until somebody says the date */
	}
	month_day(now, &mo, &d);
	enum season was = sea;

	sea = me.bday_m == mo + 1 && me.bday_d == d ? S_BDAY
	    : (mo == 11 && d == 31) || (mo == 0 && d == 1) ? S_NEWYEAR
	    : mo == 11 || (mo == 0 && d <= 5) ? S_XMAS
	    : mo == 1 && d >= 10 && d <= 14 ? S_LOVE
	    : mo == 2 && d == 17 ? S_PATRICK
	    : mo == 9 && d >= 24 ? S_SPOOKY : S_NONE;
	xmas = sea == S_XMAS;
	if (sea != was && !xmas && move == M_GIFT) {
		move = M_REST;
		move_t = 0;
	}
}

/* ---- the light ---------------------------------------------------------- */
static uint8_t led_now[3];
static int led_try = -1;		/* a bench test: one pin at a time */
static uint32_t led_try_t0;

static void led_put(int r, int g, int b)
{
	/* Which pin is which colour differs between batches of this board. */
	uint8_t v[3] = { (uint8_t)r, (uint8_t)g, (uint8_t)b };

	if (me.led_order == 1) {
		v[0] = (uint8_t)g; v[1] = (uint8_t)b; v[2] = (uint8_t)r;
	}
	if (led_try >= 0) {
		if (clock_real - led_try_t0 > 6000) {
			led_try = -1;
		} else {
			for (int i = 0; i < 3; i++) {
				v[i] = i == led_try ? 200 : 0;
			}
		}
	}
	if (memcmp(v, led_now, 3) != 0) {
		memcpy(led_now, v, 3);
		if (crab_hw_led != 0) {
			crab_hw_led(v);
		}
	}
}

static int breathe(uint32_t period, int top)
{
	int w = 512 + wob((int)(clock_real % period * 360 / period), 512);

	return top * w / 1024 * w / 1024;
}

static void light(void)
{
	if (done_lit && clock_real - done_t0 > 6000) {
		done_lit = false;
	}
	if (level_lit && clock_real - level_t0 > 5000) {
		level_lit = false;
	}
	if (paused || me.light_off || (crab_hw_quiet != 0 && crab_hw_quiet())) {
		led_put(0, 0, 0);
	} else if (level_lit) {
		int a = (int)(clock_real % 1200 * 360 / 1200);

		led_put(80 + wob(a, 80), 80 + wob(a + 120, 80), 80 + wob(a + 240, 80));
	} else if (mood == MASCOT_NEEDS_YOU) {
		uint32_t w = clock_real - wait_t0;	/* pressing, then resigned */
		int v = breathe(w < 120000 ? 1700 : w < 300000 ? 1100 : w < 1800000 ? 650 : 3500,
				w < 1800000 ? 220 : 110);

		led_put(v, v * 2 / 5, 0);
	} else if (mood == MASCOT_FAILED) {
		led_put(breathe(2200, 200), 0, 0);
	} else if (done_lit) {
		led_put(0, 200 - (int)((clock_real - done_t0) * 200 / 6000), 0);
	} else if (use_s >= 90) {
		led_put(breathe(4500, 90), 0, 0);
	} else {
		led_put(0, 0, 0);
	}
}

/* ---- petting ------------------------------------------------------------ */
static lv_point_t press_at;
static bool still(void)			/* a tap or a hold, not the start of a swipe */
{
	lv_indev_t *in = lv_indev_active();
	lv_point_t p;

	if (in == NULL) {
		return true;
	}
	lv_indev_get_point(in, &p);
	return LV_ABS(p.x - press_at.x) <= 12 && LV_ABS(p.y - press_at.y) <= 12;
}

static void pet(void)
{
	static uint32_t first;
	static int taps;

	if (skin != SKIN_CRAB) {
		static const char *const b[] = { "Beep boop!", "01101000 01101001", "Friend found!", "+1 morale" };
		static const char *const l[] = { "Ptooey!", "Soft, huh?", "Llama love", "Hrmmph!" };

		move = M_LOVE;
		move_t = 0;
		said_fact = true;
		say(skin == SKIN_BOT ? PICK(b) : PICK(l), PINK);
		return;
	}

	if (clock_real - first > 5000) {
		first = clock_real;
		taps = 0;
	}
	if (move == M_DIZZY) {
		return;
	}
	move = ++taps >= 7 ? M_DIZZY : M_LOVE;
	move_t = 0;
	if (move == M_DIZZY) {
		taps = 0;
		tell("Whoa, dizzy!", theme_pal()->mid);
		next_word();
	} else if (taps == 1) {
		static const char *const w[] = { "Hehe!", "Aww!", "That tickles!", "Best human!" };

		tell(w[rnd(4)], PINK);
		next_word();
	}
}

static void next_outfit(void)
{
	static const char *const nm[O_COUNT] = { "No hat", "Sunglasses", "Party hat", "Cowboy hat",
						 "Wizard hat", "Top hat", "Crown" };
	int lv = crab_level(me.xp), o = me.outfit;	/* 0 auto, 1 none, 2... */

	o = o + 1 > O_COUNT || lv < crab_unlock_level((enum outfit)o) ? 0 : o + 1;
	me.outfit = (uint8_t)o;
	wearing = false;
	tell(o ? nm[o - 1] : "Auto outfit", theme_pal()->g2);
	next_word();
	save_me();
}

static void crab_ev(lv_event_t *e)
{
	switch (lv_event_get_code(e)) {
	case LV_EVENT_PRESSED:
		if (lv_indev_active() != NULL) {
			lv_indev_get_point(lv_indev_active(), &press_at);
		}
		break;
	case LV_EVENT_SHORT_CLICKED:
		if (still() && (skin != SKIN_CRAB || !catch_visitor())) {
			pet();
		}
		break;
	case LV_EVENT_LONG_PRESSED:
		if (still() && skin == SKIN_CRAB) {
			next_outfit();
		}
		break;
	default:
		break;
	}
}

static void word_ev(lv_event_t *e)
{
	if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
		crab_ev(e);
	} else if (lv_event_get_code(e) == LV_EVENT_LONG_PRESSED && still() && skin == SKIN_CRAB) {
		me.light_off = !me.light_off;
		tell(me.light_off ? "Light off" : "Light on", theme_pal()->g2);
		next_word();
		save_me();
	}
}

/* ---- finishing a task ---------------------------------------------------- */
static void task_finished(uint32_t secs)
{
	const struct palette *p = theme_pal();
	char b[24];
	int was = crab_level(me.xp);

	crab_task_done(&me, secs, local_now());
	/* Most tasks take seconds. Those count, but only a wait is worth a fuss. */
	if (secs >= 60) {
		if (secs < 3600) {
			snprintf(b, sizeof(b), "Done in %u min!", (unsigned)(secs / 60));
		} else {
			hours(b, "Done in", secs / 60, "!");
		}
		tell(b, p->low);
		done_lit = true;
		done_t0 = clock_real;
		if (secs >= 600) {
			move = M_STRETCH;
			move_t = 0;
		}
	}
	int ms = crab_milestone(me.tasks);

	if (ms) {
		snprintf(b, sizeof(b), "%d prompts!", ms);
		tell(b, GOLD);
		fire = level_lit = true;
		fire_t0 = level_t0 = clock_real;
	}
	levelled(was);
	save_me();
}

static void levelled(int was)
{
	int lv = crab_level(me.xp);
	char b[24];

	if (lv <= was) {
		return;
	}
	level_lit = true;
	level_t0 = clock_real;
	spark_t = 0;
	snprintf(b, sizeof(b), "Level %d!", lv);
	tell(b, theme_pal()->g2);
	if (crab_best_outfit(lv) != crab_best_outfit(was)) {
		wearing = true;
		wear = crab_best_outfit(lv);
		wear_t0 = clock_real;
		tell("New outfit!", theme_pal()->g2);
	}
	dirty = true;
}

/* ---- the present --------------------------------------------------------- */
#define PX 160
#define PY 176				/* the present's bottom edge */
static void gift_draw(lv_event_t *e)
{
	lv_layer_t *l = lv_event_get_layer(e);
	uint32_t t = clock_real - gift_t0;

	nbox = 0;
	for (int i = 0; i < 26; i++) {		/* snow; confetti once open */
		static const uint32_t c[4] = { RED, GOLD, GREEN, BLUE };
		int x = (i * 73 + 20) % 316 + wob((int)(t / 9) + i * 50, 5);
		int y = (int)((t / (18 + i % 5 * 6) + (uint32_t)i * 41) % 250) - 6;
		int s = 2 + i % 3;

		if (gift_open && t > 1500 && y > 14 && y < 222 && x > 14 && x < 302) {
			continue;	/* let the note be read */
		}
		add(x, y, gift_open ? s + 2 : s, gift_open ? s + 2 : s, gift_open ? c[i & 3] : SNOW, !gift_open);
	}
	if (!gift_open) {
		int x = PX + (t % 2200 < 500 ? wob((int)(t % 2200) * 360 / 125, 4) : 0);

		add(x - 42, PY - 62, 84, 62, RED, false);
		add(x - 8, PY - 62, 16, 62, GOLD, false);
		add(x - 47, PY - 78, 94, 18, 0xB01E32, false);
		add(x - 8, PY - 78, 16, 18, GOLD, false);
		add(x - 27, PY - 94, 22, 16, GOLD, false);
		add(x + 5, PY - 94, 22, 16, GOLD, false);
		add(x - 21, PY - 89, 10, 7, 0xB98A20, false);
		add(x + 11, PY - 89, 10, 7, 0xB98A20, false);
		add(x - 6, PY - 88, 12, 12, 0xE0A92E, false);
	}
	lv_draw_rect_dsc_t d;

	lv_draw_rect_dsc_init(&d);
	for (int i = 0; i < nbox; i++) {
		lv_area_t a = { box[i].x, box[i].y, box[i].x + box[i].w - 1, box[i].y + box[i].h - 1 };

		if (a.x2 < l->_clip_area.x1 || a.x1 > l->_clip_area.x2 ||
		    a.y2 < l->_clip_area.y1 || a.y1 > l->_clip_area.y2) {
			continue;
		}
		d.bg_color = lv_color_hex(box[i].rgb);
		d.radius = box[i].round ? LV_RADIUS_CIRCLE : 0;
		lv_draw_rect(l, &d, &a);
	}
}

static void gift_ev(lv_event_t *e)
{
	if (lv_event_get_code(e) == LV_EVENT_PRESSED) {
		crab_ev(e);
		return;
	}
	if (!still() || clock_real - gift_t0 < 700) {
		return;				/* not a second tap by accident */
	}
	if (!gift_open) {
		gift_open = true;
		gift_t0 = clock_real;
		level_lit = true;
		level_t0 = clock_real;
		lv_label_set_text(gift_title, "Merry Christmas!");
		lv_label_set_text(gift_text, me.msg);
		lv_label_set_text(gift_hint, "Tap to meet your crab");
		lv_obj_invalidate(gift_o);
		return;
	}
	me.opened = 1;
	save_me();
	lv_obj_delete_async(gift_o);
	gift_o = NULL;
	move = M_LOVE;
	move_t = 0;
	tell("Hi! I'm yours!", PINK);
}

static lv_obj_t *gift_label(const lv_font_t *f, int y, int w, uint32_t rgb)
{
	lv_obj_t *l = lv_label_create(gift_o);

	lv_obj_set_width(l, w);
	lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
	lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_font(l, f, 0);
	lv_obj_set_style_text_color(l, lv_color_hex(rgb), 0);
	lv_obj_align(l, LV_ALIGN_TOP_MID, 0, y);
	return l;
}

static void gift_service(void)
{
	if (gift_o != NULL) {
		lv_obj_invalidate(gift_o);
		return;
	}
	if (!me.armed || me.opened || me.msg[0] == 0 || use_s < 0 || !shown ||
	    skin != SKIN_CRAB || place != AT_STAGE) {
		return;
	}
	char b[48];

	gift_open = false;
	gift_t0 = clock_real;
	gift_o = lv_obj_create(lv_obj_get_screen(obj));
	lv_obj_remove_style_all(gift_o);
	lv_obj_set_size(gift_o, 320, 240);
	lv_obj_set_style_bg_opa(gift_o, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(gift_o, lv_color_hex(0x0A1622), 0);
	lv_obj_clear_flag(gift_o, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_add_flag(gift_o, LV_OBJ_FLAG_GESTURE_BUBBLE);
	lv_obj_add_event_cb(gift_o, gift_draw, LV_EVENT_DRAW_MAIN, NULL);
	lv_obj_add_event_cb(gift_o, gift_ev, LV_EVENT_PRESSED, NULL);
	lv_obj_add_event_cb(gift_o, gift_ev, LV_EVENT_SHORT_CLICKED, NULL);
	snprintf(b, sizeof(b), me.name[0] ? "For %s" : "For you", me.name);
	gift_title = gift_label(&lv_font_montserrat_20, 22, 300, GOLD);
	lv_label_set_text(gift_title, b);
	gift_text = gift_label(&lv_font_montserrat_16, 62, 284, SNOW);
	lv_label_set_text(gift_text, "");
	gift_hint = gift_label(&lv_font_montserrat_14, 208, 300, 0x9FB3C8);
	lv_label_set_text(gift_hint, "Tap to open");
}

void mascot_setup(const char *name, const char *msg, int bday, int led_order, bool arm, bool reset)
{
	if (reset) {			/* a fresh start for whoever gets it */
		me.xp = me.tasks = 0;
		me.day = 0;
		me.today = me.streak = me.best = 0;
		me.outfit = 0;
		me.seen = 0;
		me.work_s = 0;
		me.work_pct = 0;
		me.bud_day = 0;
		visitor = -1;
		wearing = false;
	}
	if (name != NULL) {
		snprintf(me.name, sizeof(me.name), "%s", name);
	}
	if (msg != NULL) {
		snprintf(me.msg, sizeof(me.msg), "%s", msg);
	}
	if (bday >= 0) {
		me.bday_m = (uint8_t)(bday / 100);
		me.bday_d = (uint8_t)(bday % 100);
	}
	if (led_order >= 0) {
		me.led_order = (uint8_t)led_order;
	}
	if (arm) {
		me.armed = 1;
		me.opened = 0;
	}
	if (gift_o != NULL) {		/* built from the old words */
		lv_obj_delete(gift_o);
		gift_o = NULL;
	}
	save_me();
}

/* 0-2 light one pin; 3 a finished task; 4 a level; 5 pet; 6 dizzy; 7 next outfit;
 * 8 the hundredth task; 9 tap the visitor; 20-31 send a visitor. */
void mascot_test(int what)
{
	if (what >= 0 && what <= 2) {
		led_try = what;
		led_try_t0 = clock_real;
	} else if (what == 3) {
		task_finished(840);
		next_word();
	} else if (what == 4) {
		me.xp = crab_level_xp(crab_level(me.xp) + 1) - 1;
		task_finished(60);
		next_word();
	} else if (what == 5) {
		pet();
	} else if (what == 6) {
		move = M_DIZZY;
		move_t = 0;
	} else if (what == 7) {
		next_outfit();
	} else if (what == 8) {
		me.tasks = 99;
		task_finished(700);
		next_word();
	} else if (what == 9) {
		catch_visitor();
	} else if (what >= 20 && what < 20 + V_COUNT) {
		visit(what - 20);
	}
}

static void tick(lv_timer_t *t)
{
	(void)t;
	clock_real = lv_tick_get();
	light();
	if (fire && clock_real - fire_t0 > 9000) {
		fire = false;
	}
	if (wearing && clock_real - wear_t0 > 25000) {
		wearing = false;
	}
	if (obj == NULL || !shown || paused || lv_obj_has_flag(obj, LV_OBJ_FLAG_HIDDEN) ||
	    lv_obj_get_screen(obj) != lv_screen_active() ||
	    (ui_settings_busy != NULL && ui_settings_busy())) {
		return;
	}
	lv_color_t want = lv_color_hex(theme_pal()->text);

	if (!lv_color_eq(lv_obj_get_style_text_color(at_s, 0), want)) {	/* new theme */
		lv_obj_set_style_text_color(at_s, want, 0);
		lv_obj_set_style_text_color(at_w, want, 0);
	}
	if (skin == SKIN_LLAMA) {	/* it says what it is doing now */
		static enum local_state was;

		if (local_page_state() != was) {
			was = local_page_state();
			said_fact = true;
			next_word();
		}
	}
	clock_ms += FRAME_MS;
	move_t += FRAME_MS;
	word_t += FRAME_MS;
	if (spark_t < 100000) {
		spark_t += FRAME_MS;
	}
	if (move_t >= move_ms(move)) {
		next_move();
	}
	if (word_t >= 4200) {
		season();
		next_word();
	}
	gift_service();
	if (gift_o != NULL) {
		return;			/* the present covers it all */
	}
	visitors();
	snowfall();
	compose();
	lv_obj_invalidate(obj);
}

static lv_obj_t *tick_build(lv_obj_t *parent)
{
	lv_obj_t *o = lv_obj_create(parent);

	lv_obj_remove_style_all(o);
	lv_obj_set_size(o, 21, 21);
	lv_obj_clear_flag(o, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_event_cb(o, tick_draw, LV_EVENT_DRAW_MAIN, NULL);
	return o;
}

static lv_obj_t *reset_build(lv_obj_t *parent, int cx)
{
	lv_obj_t *l = lv_label_create(parent);

	lv_obj_set_width(l, 112);
	lv_label_set_text(l, "");
	lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_align(l, LV_ALIGN_TOP_MID, cx, MASCOT_RESET_Y);
	lv_obj_add_flag(l, LV_OBJ_FLAG_HIDDEN);
	return l;
}

void mascot_build(lv_obj_t *parent)
{
	static lv_timer_t *timer;

	obj = lv_obj_create(parent);
	lv_obj_remove_style_all(obj);
	lv_obj_set_size(obj, MASCOT_W, MASCOT_H_PX);
	lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, MASCOT_Y);
	lv_obj_add_event_cb(obj, crab_ev, LV_EVENT_PRESSED, NULL);
	lv_obj_add_event_cb(obj, crab_ev, LV_EVENT_SHORT_CLICKED, NULL);
	lv_obj_add_event_cb(obj, crab_ev, LV_EVENT_LONG_PRESSED, NULL);
	lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_add_flag(obj, LV_OBJ_FLAG_GESTURE_BUBBLE);
	lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, NULL);

	word = lv_label_create(parent);
	lv_obj_set_width(word, MASCOT_W + 20);
	lv_obj_set_height(word, 16);
	lv_label_set_long_mode(word, LV_LABEL_LONG_CLIP);
	lv_obj_set_style_text_align(word, LV_TEXT_ALIGN_CENTER, 0);
	lv_obj_set_style_text_color(word, lv_color_hex(CLAY), 0);
	lv_obj_align(word, LV_ALIGN_TOP_MID, 0, MASCOT_Y + MASCOT_H_PX + 12);
	lv_obj_add_flag(word, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_flag(word, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_flag(word, LV_OBJ_FLAG_GESTURE_BUBBLE);
	lv_obj_set_ext_click_area(word, 6);
	lv_obj_add_event_cb(word, word_ev, LV_EVENT_PRESSED, NULL);
	lv_obj_add_event_cb(word, word_ev, LV_EVENT_LONG_PRESSED, NULL);
	tick_s = tick_build(parent);
	tick_w = tick_build(parent);
	if (!me_loaded) {
		me_loaded = true;
		if (crab_hw_load != 0) {
			crab_hw_load(&me);
			seed ^= (me.seq + 1) * 2654435761u ^ lv_tick_get();	/* not the same day twice */
			seed = seed ? seed : 1;
		}
		if (crab_hw_led != 0) {
			crab_hw_led(led_now);	/* lit until told otherwise */
		}
	}
	at_s = reset_build(parent, -MASCOT_RESET_CX);
	at_w = reset_build(parent, MASCOT_RESET_CX);
	said_fact = true;
	next_word();
	snowfall();
	compose();
	if (timer == NULL) {
		timer = lv_timer_create(tick, FRAME_MS, NULL);
	}
}

void mascot_gone(void)
{
	obj = word = at_s = at_w = tick_s = tick_w = gift_o = NULL;
	shown = false;
}

static void vis(lv_obj_t *o, bool on)
{
	if (on) {
		lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
	} else {
		lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
	}
}

void mascot_show(enum mascot_skin who, enum mascot_place where)
{
	if (obj == NULL || (who == skin && where == place && shown == (where != AT_NONE))) {
		return;
	}
	bool fresh = who != skin;

	skin = who;
	place = where;
	shown = where != AT_NONE;
	vis(obj, shown);
	vis(word, where == AT_STAGE || where == AT_LEFT);
	vis(at_s, where == AT_STAGE);
	vis(at_w, where == AT_STAGE);
	if (where != AT_STAGE) {
		vis(tick_s, false);
		vis(tick_w, false);
	}
	lv_obj_align(obj, LV_ALIGN_TOP_MID, where == AT_LEFT ? MASCOT_LEFT_CX - 160 : 0, MASCOT_Y);
	lv_obj_align(word, LV_ALIGN_TOP_MID, where == AT_LEFT ? MASCOT_LEFT_CX - 160 : 0,
		     where == AT_LEFT ? MASCOT_Y + MASCOT_H_PX - 1 : MASCOT_Y + MASCOT_H_PX + 12);
	if (fresh && shown) {
		move = M_REST;
		move_t = 0;
		said_fact = true;	/* itself first, then a fact */
		next_word();
		compose();
	}
}

void mascot_bot_mood(enum mascot_mood m)
{
	if (m == bot_mood) {
		return;
	}
	bot_mood = m;
	if (skin == SKIN_BOT) {
		said_fact = true;
		move = M_REST;
		move_t = 0;
		if (word != NULL) {
			next_word();
		}
	}
}

void mascot_box(int x, int y, int w, int h, uint32_t rgb, bool round) { add(x, y, w, h, rgb, round); }
int32_t mascot_wob(int32_t deg, int32_t amp) { return wob(deg, amp); }
void mascot_hat(int x, int y, int lean, int turn) { hat(x, y, lean, turn); }

void mascot_mood(enum mascot_mood m)
{
	if (m == mood) {
		return;
	}
	mood = m;
	clock_real = lv_tick_get();
	timer_said = skin == SKIN_CRAB;
	if (m == MASCOT_WORKING) {
		if (!task_on) {
			task_on = true;
			task_t0 = clock_real;
		}
		done_lit = false;
	} else if (m != MASCOT_NEEDS_YOU) {	/* an answer is still the same task */
		if (task_on && m == MASCOT_READY && clock_real - task_t0 >= 3000) {
			task_finished((clock_real - task_t0) / 1000);
		}
		task_on = false;
	}
	if (m == MASCOT_NEEDS_YOU) {
		wait_t0 = clock_real;
	}
	if (skin != SKIN_CRAB) {
		return;			/* somebody else is on the screen */
	}
	said_fact = true;		/* the mood speaks first */
	move = M_REST;
	move_t = 0;
	if (word != NULL) {
		next_word();
	}
}

void mascot_pause(bool p)
{
	paused = p;
	if (p) {			/* a doze may stop the timer that would do it */
		led_put(0, 0, 0);
	}
}
void mascot_sparkle(void) { spark_t = 0; }
