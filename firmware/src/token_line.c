#include "token_line.h"
#include "local_page.h"
#include "msg_parse.h"
#include "theme.h"
#include <stdio.h>
#include <string.h>

#define F (&lv_font_montserrat_14)
#define GAP 18

int64_t net_time_local_s(void) __attribute__((weak));	/* no clock in the touch harness */
static int64_t today(void) { return net_time_local_s != 0 ? net_time_local_s() / 86400 : 0; }

static struct tok {
	char tag[8];
	double d, m, y;
	int mo, yr;
	bool part;
	int64_t day;		/* whose "today" it is */
} tok[2];
static lv_obj_t *line;
static const struct tok *cur;
static lv_opa_t opa = LV_OPA_COVER;

static struct tok *find(const char *tag)
{
	for (int i = 0; tag != NULL && tag[0] && i < 2; i++) {
		if (strcmp(tok[i].tag, tag) == 0) {
			return &tok[i];
		}
	}
	return NULL;
}

void token_line_msg(const char *json)
{
	char tag[8] = "";
	double d, m, y, mo, yr, part = 0;

	if (!msg_get_str(json, "p", tag, sizeof(tag)) ||
	    (strcmp(tag, "claude") != 0 && strcmp(tag, "codex") != 0) ||
	    !msg_get_double(json, "d", &d) || !(d >= 0 && d < 1e15) ||
	    !msg_get_double(json, "m", &m) || !(m >= 0 && m < 1e15) ||
	    !msg_get_double(json, "y", &y) || !(y >= 0 && y < 1e15) ||
	    !msg_get_double(json, "mo", &mo) || !(mo >= 1 && mo <= 12) ||
	    !msg_get_double(json, "yr", &yr) || !(yr >= 2020 && yr <= 9999)) {
		return;
	}
	struct tok *t = &tok[strcmp(tag, "codex") == 0];

	msg_get_double(json, "part", &part);
	strcpy(t->tag, tag);
	t->d = d;
	t->m = m;
	t->y = y;
	t->mo = (int)mo;
	t->yr = (int)yr;
	t->part = part > 0;
	t->day = today();
	if (line != NULL && cur == t) {
		lv_obj_invalidate(line);
	}
}

bool token_line_has(const char *tag) { return find(tag) != NULL; }

static int put(lv_layer_t *l, const char *s, int x, int y, uint32_t rgb)
{
	lv_draw_label_dsc_t t;
	lv_point_t z;

	lv_text_get_size(&z, s, F, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
	if (l != NULL) {
		lv_draw_label_dsc_init(&t);
		t.font = F;
		t.color = lv_color_hex(rgb);
		t.opa = opa;
		t.text = s;
		t.text_local = 1;
		lv_area_t a = { x, y, x + z.x + 1, y + lv_font_get_line_height(F) - 1 };

		lv_draw_label(l, &t, &a);
	}
	return x + z.x;
}

/* Laid out from x, drawn unless l is NULL. Returns where it ends. */
static int lay(lv_layer_t *l, int x, int y)
{
	static const char mon[12][4] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
					 "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
	const struct palette *p = theme_pal();
	/* With the computer off past midnight, today has seen none. */
	bool same = today() == cur->day;
	double v[3] = { same ? cur->d : 0, cur->m, cur->y };
	char name[8], num[16];

	for (int i = 0; i < 3; i++) {
		if (i == 2) {
			snprintf(name, sizeof(name), "%d", cur->yr % 10000);
		} else {
			snprintf(name, sizeof(name), "%s", i ? mon[cur->mo - 1] : "Today");
		}
		local_page_count(num, sizeof(num) - 1, v[i]);
		if (i == 2 && cur->part) {
			strcat(num, "+");
		}
		if (i > 0) {
			if (l != NULL) {
				lv_draw_rect_dsc_t r;
				lv_area_t a = { x + 7, y + 7, x + 10, y + 10 };

				lv_draw_rect_dsc_init(&r);
				r.bg_color = lv_color_hex(p->grey);
				r.bg_opa = opa;
				r.radius = 2;
				lv_draw_rect(l, &r, &a);
			}
			x += GAP;
		}
		x = put(l, name, x, y, p->dim) + 4;
		x = put(l, num, x, y, p->text);
	}
	return x;
}

static void draw_cb(lv_event_t *e)
{
	if (cur != NULL) {
		lv_draw_rect_dsc_t r;
		lv_area_t a = { 20, TOKEN_LINE_Y - 5, 299, TOKEN_LINE_Y - 5 };

		lv_draw_rect_dsc_init(&r);
		r.bg_color = lv_color_hex(theme_pal()->track);
		lv_draw_rect(lv_event_get_layer(e), &r, &a);
		lay(lv_event_get_layer(e), (320 - lay(NULL, 0, 0)) / 2, TOKEN_LINE_Y);
	}
}

void token_line_build(lv_obj_t *parent)
{
	line = lv_obj_create(parent);
	lv_obj_remove_style_all(line);
	lv_obj_set_pos(line, 0, TOKEN_LINE_Y - 5);
	lv_obj_set_size(line, 320, 21);
	lv_obj_clear_flag(line, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_clear_flag(line, LV_OBJ_FLAG_CLICKABLE);
	lv_obj_add_flag(line, LV_OBJ_FLAG_HIDDEN);
	lv_obj_add_event_cb(line, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
	cur = NULL;
	opa = LV_OPA_COVER;
}

void token_line_gone(void)
{
	line = NULL;
	cur = NULL;
}

void token_line_show(const char *tag)
{
	const struct tok *t = find(tag);

	if (line == NULL || t == cur) {
		return;
	}
	cur = t;
	if (t == NULL) {
		lv_obj_add_flag(line, LV_OBJ_FLAG_HIDDEN);
	} else {
		lv_obj_clear_flag(line, LV_OBJ_FLAG_HIDDEN);
		lv_obj_invalidate(line);
	}
}

void token_line_opa(lv_opa_t o)
{
	if (o != opa) {
		opa = o;
		if (line != NULL && cur != NULL) {
			lv_obj_invalidate(line);
		}
	}
}
