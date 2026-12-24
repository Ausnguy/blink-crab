#include "touch_cal.h"
#include "touch_cyd.h"
#include "theme.h"
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/crc.h>
#include <zephyr/sys/printk.h>

#define N 5
#define TICK_MS 20
#define TAKES 24		/* readings of one tap */
#define TAKE_MIN 5
#define OFF_MAX 80		/* tenths of a pixel: worse is a tap in the wrong place */
#define GIVE_UP_MS 45000
#define TRY_MS 6000
static const int at[N][2] = { { 26, 26 }, { 294, 26 }, { 294, 214 }, { 26, 214 }, { 160, 120 } };

/* Its own sector, under the crab's two (crab_hw.c). */
#define PLACE (FIXED_PARTITION_SIZE(storage_partition) - 3 * 4096)
BUILD_ASSERT(FIXED_PARTITION_SIZE(storage_partition) >= 6 * 4096);
struct save {
	uint32_t magic;
	struct touch_map map;
	uint32_t crc;
};
BUILD_ASSERT(sizeof(struct save) == 32);
#define MAGIC 0x31434354	/* "TCC1" */

static lv_obj_t *cover;
static enum { TAP, AGAIN, TRY } step;
static int n, raw[N][2], tx[TAKES], ty[TAKES], got, dot_x, dot_y, off;
static bool was_down, dot;
static unsigned seq;
static int64_t heard;
static const struct gpio_dt_spec boot = { .port = DEVICE_DT_GET(DT_NODELABEL(gpio0)), .pin = 0,
					  .dt_flags = GPIO_ACTIVE_LOW };

static uint32_t sum(const struct save *s) { return crc32_ieee((const uint8_t *)s, offsetof(struct save, crc)); }

static bool load(struct touch_map *m)
{
	const struct flash_area *fa;
	struct save s;
	bool ok;

	if (flash_area_open(FIXED_PARTITION_ID(storage_partition), &fa) != 0) {
		return false;
	}
	ok = flash_area_read(fa, PLACE, &s, sizeof(s)) == 0 && s.magic == MAGIC && s.crc == sum(&s) &&
	     touch_map_sane(&s.map);
	flash_area_close(fa);
	if (ok) {
		*m = s.map;
	}
	return ok;
}

static bool store(const struct touch_map *m)
{
	const struct flash_area *fa;
	struct save s = { .magic = MAGIC, .map = *m };
	struct touch_map back;
	bool ok;

	s.crc = sum(&s);
	if (flash_area_open(FIXED_PARTITION_ID(storage_partition), &fa) != 0) {
		return false;
	}
	ok = flash_area_erase(fa, PLACE, 4096) == 0 && flash_area_write(fa, PLACE, &s, sizeof(s)) == 0;
	flash_area_close(fa);
	return ok && load(&back) && memcmp(&back, m, sizeof(back)) == 0;
}

static void ring(lv_layer_t *l, int x, int y, int r, int w, uint32_t rgb)
{
	lv_draw_arc_dsc_t d;

	lv_draw_arc_dsc_init(&d);
	d.center.x = x;
	d.center.y = y;
	d.radius = r;
	d.width = w;
	d.start_angle = 0;
	d.end_angle = 360;
	d.color = lv_color_hex(rgb);
	lv_draw_arc(l, &d);
}

static void words(lv_layer_t *l, const char *s, const lv_font_t *f, int y, uint32_t rgb)
{
	lv_draw_label_dsc_t d;
	lv_area_t a = { 10, y, 309, y + lv_font_get_line_height(f) - 1 };

	lv_draw_label_dsc_init(&d);
	d.font = f;
	d.color = lv_color_hex(rgb);
	d.align = LV_TEXT_ALIGN_CENTER;
	d.text = s;
	d.text_local = 1;
	lv_draw_label(l, &d, &a);
}

static void draw(lv_event_t *e)
{
	lv_layer_t *l = lv_event_get_layer(e);
	const struct palette *p = theme_pal();
	char b[40];

	if (step == TRY) {
		words(l, "All set!", &lv_font_montserrat_20, 62, p->low);
		words(l, "Try it: tap or draw anywhere.", &lv_font_montserrat_14, 92, p->text);
		words(l, "This closes by itself.", &lv_font_montserrat_14, 110, p->dim);
		if (dot) {
			ring(l, dot_x, dot_y, 12, 2, p->text);
			ring(l, dot_x, dot_y, 3, 3, p->low);
		}
		return;
	}
	words(l, step == AGAIN ? "That didn't line up" : "Touch setup", &lv_font_montserrat_20, 62,
	      step == AGAIN ? p->mid : p->text);
	words(l, step == AGAIN ? "Once more, right on each dot." : "Tap the middle of each ring",
	      &lv_font_montserrat_14, 150, p->text);
	snprintf(b, sizeof(b), "with a fingernail or a pen cap. %d of %d", n + 1, N);
	words(l, b, &lv_font_montserrat_14, 168, p->dim);
	uint32_t c = got >= TAKE_MIN ? p->low : p->mid;	/* green: got it, let go */

	ring(l, at[n][0], at[n][1], 16, 2, c);
	ring(l, at[n][0], at[n][1], 4, 4, c);
}

static void finish(void)
{
	touch_setup_mode(false);
	if (cover != NULL) {
		lv_obj_delete(cover);
		cover = NULL;
	}
}

static void taken(void)
{
	int a, b, z, dx, dy;

	touch_seen(&z, &dx, &dy);
	printk("[touch] dot %d: %d readings, z %d, noise %d %d\n", n + 1, got, z, dx, dy);

	raw[n][0] = touch_middle(tx, got, &a);
	raw[n][1] = touch_middle(ty, got, &b);
	if (a > 250 || b > 250) {	/* it slid */
		return;
	}
	if (++n < N) {
		return;
	}
	struct touch_map m;

	n = 0;
	off = touch_fit(raw, at, N, &m);
	if (off < 0 || off > OFF_MAX) {
		printk("[touch] setup did not line up (%d)\n", off);
		step = AGAIN;
		return;
	}
	touch_set_map(&m);
	printk("[touch] setup done, off by %d.%d px at worst, %s\n", off / 10, off % 10,
	       store(&m) ? "saved" : "NOT saved");
	step = TRY;
	dot = false;
}

static void tick(lv_timer_t *t)
{
	static int held;
	static bool idle_seen;

	ARG_UNUSED(t);
	/* A press of a second or so, once let go. A cable that holds the pin
	 * low from the start, or for good, is not one. */
	if (gpio_pin_get_dt(&boot) == 1) {
		held += held < 60000 ? TICK_MS : 0;
	} else {
		if (idle_seen && held >= 800 && held < 8000 && cover == NULL) {
			touch_cal_start();
		}
		idle_seen = true;
		held = 0;
	}
	if (cover == NULL) {
		return;
	}
	int rx, ry;
	unsigned s;
	int64_t now = k_uptime_get();
	bool on = touch_raw(&rx, &ry, &s);

	if (on) {
		heard = now;
	}
	if (step == TRY) {
		if (on && s != seq) {
			struct touch_map m;

			if (!load(&m)) {
				(void)touch_fit(raw, at, N, &m);
			}
			touch_map_at(&m, rx, ry, &dot_x, &dot_y);
			dot = true;
			lv_obj_invalidate(cover);
		}
		seq = s;
		if (now - heard > TRY_MS) {
			finish();
		}
		return;
	}
	if (on && s != seq && got < TAKES) {
		tx[got] = rx;
		ty[got++] = ry;
		if (got == TAKE_MIN) {
			lv_obj_invalidate(cover);
		}
	}
	seq = s;
	if (!on && was_down) {
		if (got >= TAKE_MIN) {
			taken();
		}
		got = 0;
		lv_obj_invalidate(cover);
	}
	was_down = on;
	if (now - heard > GIVE_UP_MS) {
		printk("[touch] setup left unfinished\n");
		finish();
	}
}

void touch_cal_start(void)
{
	if (cover != NULL) {
		return;
	}
	touch_setup_mode(true);
	n = got = 0;
	step = TAP;
	heard = k_uptime_get();
	/* The tap that opened this is not the first dot's. */
	was_down = false;
	cover = lv_obj_create(lv_layer_top());
	lv_obj_remove_style_all(cover);
	lv_obj_set_size(cover, 320, 240);
	lv_obj_set_style_bg_opa(cover, LV_OPA_COVER, 0);
	lv_obj_set_style_bg_color(cover, lv_color_hex(theme_pal()->bg), 0);
	lv_obj_clear_flag(cover, LV_OBJ_FLAG_SCROLLABLE);
	lv_obj_clear_flag(cover, LV_OBJ_FLAG_GESTURE_BUBBLE);
	lv_obj_add_event_cb(cover, draw, LV_EVENT_DRAW_MAIN, NULL);
	printk("[touch] setup started\n");
}

void touch_cal_init(void)
{
	struct touch_map m;

	if (load(&m)) {
		touch_set_map(&m);
		printk("[touch] this board's own map\n");
	} else {
		printk("[touch] no setup yet, the usual map\n");
	}
	(void)gpio_pin_configure_dt(&boot, GPIO_INPUT | GPIO_PULL_UP);
	lv_timer_create(tick, TICK_MS, NULL);
}
