#include "local_page.h"
#include "msg_parse.h"
#include "theme.h"
#include <stdio.h>
#include <string.h>

LV_FONT_DECLARE(font_hero_40);

#define TOP 44			/* under the header */
#define BOTTOM 224		/* over the page marks */
#define COL_X 128
#define COL_R 303		/* clear of the chevron */
#define HIST 43
#define STALE_MS 90000

static lv_obj_t *pane;
static enum local_show showing;
static char who[12] = "Codex";
static struct {
	enum local_state st;
	bool heard, unified;
	uint32_t at;		/* when it was heard */
	char m[42], p[10], q[14], src[14];
	double tps, best, today;
	int more, n, og, un, vu, vt, gu, gt, gw, sz, cx;
} d = { .best = -1, .tps = -1 };
static bool worked;		/* a model has answered since we started */
static uint32_t worked_at;
static uint16_t hist[HIST];
static int n_hist;
static bool tail;		/* showing the end of a long name */

/* A figure, or `none` when it is missing or no sane size. */
static double get(const char *json, const char *key, double none, double hi)
{
	double v;

	return msg_get_double(json, key, &v) && v >= 0 && v <= hi ? v : none;
}

void local_page_line(const char *json)
{
	char st[8] = "";

	if (!msg_get_str(json, "st", st, sizeof(st))) {
		return;
	}
	char old[sizeof(d.m)];

	memcpy(old, d.m, sizeof(old));
	memset(&d, 0, sizeof(d));
	d.st = strcmp(st, "gen") == 0 ? LOCAL_GEN : strcmp(st, "load") == 0 ? LOCAL_LOAD
	     : strcmp(st, "wake") == 0 ? LOCAL_WAKE : strcmp(st, "empty") == 0 ? LOCAL_EMPTY : LOCAL_NONE;
	d.heard = true;
	d.at = lv_tick_get();
	msg_get_str(json, "m", d.m, sizeof(d.m));
	msg_get_str(json, "p", d.p, sizeof(d.p));
	msg_get_str(json, "q", d.q, sizeof(d.q));
	msg_get_str(json, "src", d.src, sizeof(d.src));
	d.tps = get(json, "tps", -1, 99999);
	d.best = get(json, "pk", -1, 99999);
	d.today = get(json, "td", 0, 1e9);
	d.more = (int)get(json, "more", 0, 99);
	d.n = (int)get(json, "n", -1, 999);
	d.og = (int)get(json, "og", -1, 100);
	d.un = (int)get(json, "un", -1, 999999);
	d.vu = (int)get(json, "vu", -1, 1e8);
	d.vt = (int)get(json, "vt", -1, 1e8);
	d.gu = (int)get(json, "gu", -1, 100);
	d.gt = (int)get(json, "gt", -1, 200);
	d.gw = (int)get(json, "gw", -1, 9999);
	d.sz = (int)get(json, "sz", -1, 1e8);
	d.cx = (int)get(json, "cx", -1, 1e8);
	d.unified = get(json, "um", 0, 1) > 0;
	if (strcmp(old, d.m) != 0 && d.m[0]) {
		n_hist = 0;			/* another model's speed is another graph */
	}
	if (d.st == LOCAL_GEN) {
		worked = true;
		worked_at = d.at;
	}
	if (d.st == LOCAL_GEN && d.tps > 0) {
		if (n_hist == HIST) {
			memmove(&hist[0], &hist[1], sizeof(hist) - sizeof(hist[0]));
			n_hist--;
		}
		hist[n_hist++] = (uint16_t)LV_MIN(d.tps * 10, 65535);
	}
	local_page_repaint();
}

enum local_state local_page_state(void)
{
	return d.heard && lv_tick_elaps(d.at) < STALE_MS ? d.st : LOCAL_NONE;
}

int32_t local_page_awake_s(int32_t age)
{
	if (age < 0 || !worked) {
		return age;
	}
	return LV_MIN(age, (int32_t)(lv_tick_elaps(worked_at) / 1000));
}

int local_page_tps(void) { return d.tps > 0 ? (int)(d.tps + 0.5) : 0; }

/* 950, 12.4k, 3.1M */
static void count(char *b, size_t n, double v)
{
	if (v < 1000) {
		snprintf(b, n, "%d", (int)v);
	} else {
		double u = v < 999950 ? v / 1000 : v / 1e6;
		int t = (int)(u * 10 + 0.5);

		const char *s = v < 999950 ? "k" : "M";

		if (t >= 1000) {
			snprintf(b, n, "%d%s", t / 10, s);
		} else {
			snprintf(b, n, "%d.%d%s", t / 10, t % 10, s);
		}
	}
}

bool local_page_fact(int i, char *b, size_t n)
{
	char c[12];

	if (local_page_state() == LOCAL_NONE) {
		return false;
	}
	if (i & 1) {
		if (d.today < 1) {
			return false;
		}
		count(c, sizeof(c), d.today);
		snprintf(b, n, "%s today", c);
		return true;
	}
	if (d.best <= 0) {
		return false;
	}
	snprintf(b, n, "Best: %d tok/s", (int)(d.best + 0.5));
	return true;
}

/* ---- drawing -------------------------------------------------------------- */
static lv_layer_t *layer;

static bool off(int x1, int y1, int x2, int y2)
{
	const lv_area_t *c = &layer->_clip_area;

	return x2 < c->x1 || x1 > c->x2 || y2 < c->y1 || y1 > c->y2;
}

static int text_w(const char *s, const lv_font_t *f)
{
	lv_point_t z;

	lv_text_get_size(&z, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
	return z.x;
}

enum { LEFT, MID, RIGHT };
/* One line; `w` is what it may take, and what does not fit ends in "..". */
static void text(const char *s, const lv_font_t *f, int x, int y, int w, int al, uint32_t rgb)
{
	char b[64];
	int tw, h = lv_font_get_line_height(f);
	lv_draw_label_dsc_t t;

	if (off(x, y, x + w, y + h)) {
		return;
	}
	tw = text_w(s, f);
	snprintf(b, sizeof(b), "%s", s);
	for (size_t n = strlen(b); tw > w && n > 3; tw = text_w(b, f)) {
		n--;
		b[n - 2] = b[n - 1] = '.';
		b[n] = 0;
	}
	x += al == MID ? (w - tw) / 2 : al == RIGHT ? w - tw : 0;
	lv_draw_label_dsc_init(&t);
	t.font = f;
	t.color = lv_color_hex(rgb);
	t.text = b;
	t.text_local = 1;
	lv_area_t a = { x, y, x + tw + 1, y + h - 1 };

	lv_draw_label(layer, &t, &a);
}

static void rect(int x, int y, int w, int h, uint32_t rgb, int r)
{
	lv_draw_rect_dsc_t t;

	if (w <= 0 || h <= 0 || off(x, y, x + w - 1, y + h - 1)) {
		return;
	}
	lv_draw_rect_dsc_init(&t);
	t.bg_color = lv_color_hex(rgb);
	t.radius = r;
	lv_area_t a = { x, y, x + w - 1, y + h - 1 };

	lv_draw_rect(layer, &t, &a);
}

#define F14 (&lv_font_montserrat_14)
#define F16 (&lv_font_montserrat_16)

static void meter(int y, const char *name, int pct, const char *val, uint32_t rgb)
{
	const struct palette *p = theme_pal();

	text(name, F14, 12, y, 46, LEFT, p->dim);
	text(val, F14, 178, y, 130, RIGHT, p->text);
	if (pct >= 0) {
		int w = 118 * LV_MIN(pct, 100) / 100;

		rect(58, y + 4, 118, 8, p->track, 4);
		rect(58, y + 4, w && w < 8 ? 8 : w, 8, rgb, 4);
	}
}

static void mins(char *b, size_t n, int s)
{
	snprintf(b, n, s >= 3600 ? "%dh %dm" : s >= 60 ? "%dm" : "%ds",
		 s >= 3600 ? s / 3600 : s >= 60 ? (s + 30) / 60 : s, s % 3600 / 60);
}

static void draw_page(void)
{
	const struct palette *p = theme_pal();
	enum local_state st = local_page_state();
	const int w = COL_R - COL_X;
	char b[64] = "", c[32], num[16] = "", unit[24] = "";
	uint32_t hot = p->low;

	if (st == LOCAL_NONE) {
		bool heard = d.heard && lv_tick_elaps(d.at) < STALE_MS;
		static const char *const none[] = { "Start one in Ollama,", "LM Studio, llama.cpp,",
						    "KoboldCpp or vLLM and", "it shows up here." };
		static const char *const mute[] = { "Waiting for the app", "on your computer to", "say what it runs." };

		text("No local models", F16, COL_X, 62, w, LEFT, p->text);
		for (int i = 0; i < (heard ? 4 : 3); i++) {
			text(heard ? none[i] : mute[i], F14, COL_X, 88 + i * 18, w, LEFT, p->dim);
		}
		return;
	}
	/* what is loaded */
	if (st == LOCAL_EMPTY || st == LOCAL_WAKE) {
		text(st == LOCAL_WAKE ? "Loading a model" : "No model loaded", F14, COL_X, 48, w, LEFT, p->text);
		if (d.n > 0) {
			snprintf(b, sizeof(b), "%d ready in %s", d.n, d.src);
		} else {
			snprintf(b, sizeof(b), "%s is running", d.src);
		}
	} else {
		const char *m = d.m;

		/* Too long: its start, then its end, which is what tells one
		 * build of a model from the next. */
		if (tail && text_w(m, F14) > w) {
			while (*m && text_w(m, F14) > w - 10) {
				m++;
			}
			snprintf(b, sizeof(b), "..%s", m);
			m = b;
		}
		text(m, F14, COL_X, 48, w, LEFT, p->text);
		snprintf(b, sizeof(b), "%s%s%s", d.p, d.p[0] && d.q[0] ? "  " : "", d.q);
		if (d.cx > 0) {
			size_t n = strlen(b);

			snprintf(b + n, sizeof(b) - n, "%s%dk context", n ? "  " : "",
				 (d.cx + 512) / 1024);
			if (text_w(b, F14) > w) {	/* the quant matters more */
				snprintf(b + n, sizeof(b) - n, "%s%dk", n ? "  " : "", (d.cx + 512) / 1024);
			}
		}
	}
	text(b, F14, COL_X, 65, w, LEFT, p->dim);

	/* the one number */
	snprintf(c, sizeof(c), "%s", "");
	if (d.tps > 0 && (st == LOCAL_GEN || st == LOCAL_LOAD)) {
		int t = (int)(d.tps * 10 + 0.5);

		hot = st == LOCAL_GEN ? p->low : p->dim;
		snprintf(num, sizeof(num), t < 100 ? "%d.%d" : "%d", t < 100 ? t / 10 : (t + 5) / 10, t % 10);
		snprintf(unit, sizeof(unit), "tok/s");
		if (st == LOCAL_GEN && d.best > 0 && d.tps > d.best) {
			snprintf(c, sizeof(c), "new best!");
		} else if (d.best > 0) {
			snprintf(c, sizeof(c), "best %d", (int)(d.best + 0.5));
		}
	} else if (st == LOCAL_GEN || st == LOCAL_LOAD) {
		/* No speed to show, and no other figure passed off as one. */
		text(st == LOCAL_GEN ? "Thinking..." : "Ready", &lv_font_montserrat_20, COL_X, 88, w, LEFT,
		     st == LOCAL_GEN ? p->low : p->text);
		snprintf(b, sizeof(b), "%s doesn't", d.src);
		if (strcmp(d.src, "LM Studio") == 0) {
			text(b, F14, COL_X, 116, w, LEFT, p->dim);
			text("share its speed.", F14, COL_X, 133, w, LEFT, p->dim);
		} else if (st == LOCAL_LOAD) {
			text("Ask it something.", F14, COL_X, 116, w, LEFT, p->dim);
		}
	} else {
		count(num, sizeof(num), d.today);
		hot = d.today > 0 ? p->text : p->dim;
		snprintf(unit, sizeof(unit), "tokens");
		snprintf(c, sizeof(c), "today");
	}
	if (num[0]) {
		int nw = text_w(num, &font_hero_40);

		text(num, &font_hero_40, COL_X - 1, 87, nw + 2, LEFT, hot);
		text(st >= LOCAL_LOAD ? c : unit, F14, COL_X + nw + 7, 85, w - nw - 7, LEFT, st >= LOCAL_LOAD ? p->dim : p->text);
		text(st >= LOCAL_LOAD ? unit : c, F14, COL_X + nw + 7, 102, w - nw - 7, LEFT, st >= LOCAL_LOAD ? p->text : p->dim);
	}

	/* The speed lately, as a line between its own low and high, so that a
	 * slowdown shows. Never for a model that is no longer there. */
	if (n_hist > 1 && st >= LOCAL_LOAD) {
		int lo = 65535, hi = 0, prev = 0;

		for (int i = 0; i < n_hist; i++) {
			lo = LV_MIN(lo, hist[i]);
			hi = LV_MAX(hi, hist[i]);
		}
		int mid = (lo + hi) / 2, half = LV_MAX((hi - lo) / 2, LV_MAX(mid / 8, 5));

		for (int i = 0; i < n_hist; i++) {
			int x = COL_X + i * 4, y = 138 - (hist[i] - mid) * 11 / half;

			if (i > 0) {		/* a riser, then a run */
				rect(x, LV_MIN(y, prev), 2, LV_ABS(y - prev) + 2, st == LOCAL_GEN ? p->low : p->grey, 0);
			}
			rect(x, y, 5, 2, st == LOCAL_GEN ? p->low : p->grey, 0);
			prev = y;
		}
		if (st == LOCAL_GEN) {
			rect(COL_X + n_hist * 4 - 1, prev - 2, 6, 6, p->text, 3);
		}
	}

	/* the card */
	if (d.vt > 0 && d.vu >= 0) {
		int pct = (int)((int64_t)100 * d.vu / d.vt), u = (int)((int64_t)d.vu * 10 / 1024);

		snprintf(b, sizeof(b), "%d.%d of %d GB", u / 10, u % 10, (d.vt + 512) / 1024);
		meter(174, d.unified ? "RAM" : "VRAM", pct, b, pct >= 97 ? p->high : pct >= 88 ? p->mid : p->low);
	} else if (d.sz > 0) {
		int u = (int)((int64_t)d.sz * 10 / 1024);

		snprintf(b, sizeof(b), "%d.%d GB", u / 10, u % 10);
		meter(174, "Model", -1, b, 0);
	}
	if (d.gu >= 0) {
		int n = snprintf(b, sizeof(b), "%d%%", d.gu);

		if (d.gt >= 0) {
			n += snprintf(b + n, sizeof(b) - n, "  %d\xC2\xB0""C", d.gt);
		}
		if (d.gw >= 0) {
			snprintf(b + n, sizeof(b) - n, "  %dW", d.gw);
		}
		meter(190, "GPU", d.gu, b, d.gt >= 85 ? p->high : p->g1);
	}

	/* and the small print: where it runs, and how long it stays */
	struct { char t[24]; uint32_t c; } part[3];
	int n = 0, tw = 0;
	int left = d.un >= 0 ? LV_MAX(0, d.un - (int)(lv_tick_elaps(d.at) / 1000)) : -1;

	snprintf(part[n].t, sizeof(part[0].t), "%s", d.src);
	part[n++].c = p->dim;
	if (st >= LOCAL_LOAD && d.og >= 0) {
		if (d.og < 98) {		/* the usual reason it is slow */
			snprintf(part[n].t, sizeof(part[0].t), "%d%% on CPU", 100 - d.og);
		} else {
			snprintf(part[n].t, sizeof(part[0].t), "all on GPU");
		}
		part[n++].c = d.og < 98 ? p->mid : p->dim;
	}
	if (st >= LOCAL_LOAD && d.more > 0) {
		snprintf(part[n].t, sizeof(part[0].t), "+%d more", d.more);
		part[n++].c = p->dim;
	} else if (st == LOCAL_LOAD && left >= 0) {
		mins(c, sizeof(c), left);
		snprintf(part[n].t, sizeof(part[0].t), "unloads in %s", c);
		part[n++].c = left < 60 ? p->mid : p->dim;
	} else if (st >= LOCAL_LOAD && d.today >= 1) {
		count(c, sizeof(c), d.today);
		snprintf(part[n].t, sizeof(part[0].t), "%s today", c);
		part[n++].c = p->dim;
	}
	for (int i = 0; i < n; i++) {
		tw += text_w(part[i].t, F14) + (i ? 18 : 0);
	}
	for (int i = 0, x = (320 - tw) / 2; i < n; i++) {
		int pw = text_w(part[i].t, F14);

		text(part[i].t, F14, x, 206, pw, LEFT, part[i].c);
		x += pw + 18;
		if (i + 1 < n) {
			rect(x - 11, 213, 4, 4, p->grey, 2);
		}
	}
}

static void draw_cb(lv_event_t *e)
{
	const struct palette *p = theme_pal();
	char b[40];

	layer = lv_event_get_layer(e);
	if (showing == LOCAL_PAGE && layer->_clip_area.x2 < COL_X - 1 && layer->_clip_area.y2 < 174) {
		return;		/* the llama's corner, sixteen times a second */
	}
	if (showing == LOCAL_PAGE) {
		draw_page();
	} else if (showing == LOCAL_NO_OTHER) {
		snprintf(b, sizeof(b), "No %s here yet", who);
		text(b, F16, 20, 168, 280, MID, p->text);
		snprintf(b, sizeof(b), "Use %s on this computer and", who);
		text(b, F14, 20, 188, 280, MID, p->dim);
		text("its limits show up on this page.", F14, 20, 205, 280, MID, p->dim);
	}
}

void local_page_repaint(void)
{
	if (pane != NULL) {
		lv_obj_set_style_bg_color(pane, lv_color_hex(theme_pal()->bg), 0);
		if (showing != LOCAL_HIDE) {
			lv_obj_invalidate(pane);
		}
	}
}

void local_page_tick(void)
{
	static enum local_state was;
	static int secs;

	if (showing == LOCAL_PAGE && pane != NULL && ++secs % 4 == 0) {
		lv_area_t a = { COL_X, 48, COL_R, 64 };

		tail = !tail;
		if (text_w(d.m, F14) > COL_R - COL_X) {
			lv_obj_invalidate_area(pane, &a);
		}
	}
	if (showing == LOCAL_PAGE && pane != NULL &&
	    (local_page_state() != was || (d.st == LOCAL_LOAD && d.un >= 0))) {
		was = local_page_state();
		lv_area_t a = { 0, 204, 319, BOTTOM - 1 };

		if (d.st == LOCAL_LOAD && was == LOCAL_LOAD) {
			lv_obj_invalidate_area(pane, &a);	/* only the countdown */
		} else {
			lv_obj_invalidate(pane);
		}
	}
}

void local_page_build(lv_obj_t *parent)
{
	pane = lv_obj_create(parent);
	lv_obj_remove_style_all(pane);
	lv_obj_set_pos(pane, 0, TOP);
	lv_obj_set_size(pane, 320, BOTTOM - TOP);
	lv_obj_set_style_bg_opa(pane, LV_OPA_COVER, 0);
	lv_obj_clear_flag(pane, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_clear_flag(pane, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_flag(pane, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_event_cb(pane, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
	showing = LOCAL_HIDE;
	local_page_repaint();
}

void local_page_gone(void)
{
	pane = NULL;
	showing = LOCAL_HIDE;
}

void local_page_show(enum local_show s, const char *name)
{
	if (name != NULL) {
		snprintf(who, sizeof(who), "%s", name);
	}
	if (pane == NULL || s == showing) {
		return;
	}
	showing = s;
	if (s == LOCAL_HIDE) {
		lv_obj_add_flag(pane, LV_OBJ_FLAG_HIDDEN);
	} else {
		lv_obj_clear_flag(pane, LV_OBJ_FLAG_HIDDEN);
		lv_obj_invalidate(pane);
	}
}
