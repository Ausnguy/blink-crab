/* The pictures in the README: single screens by name, and the frames of demo.gif.
 * crab/tests/shots.py turns them into crab/img. Every figure here is made up. */
#define main orig_main
#include "render_main.c"
#undef main
#include <time.h>
#include "mascot.h"
#include "local_page.h"
#include "token_line.h"
#include "msg_parse.h"
static int64_t fake; int64_t net_time_local_s(void) { return fake; }
static const char *dir; static int frame; static bool rec;
static void date(int y, int mo, int d, int h, int mi)
{
	struct tm t = { .tm_year = y - 1900, .tm_mon = mo - 1, .tm_mday = d, .tm_hour = h, .tm_min = mi };
	fake = timegm(&t); usage_view_set_clock(h, mi);
}
static void run(int ms)
{
	static int c;
	char p[200];
	for (int i = 0; i < ms / 10; i++) {
		lv_tick_inc(10); lv_timer_handler();
		if (++c % 100 == 0) {
			fake++; usage_view_tick_1s();
			if (fake % 60 == 0) usage_view_set_clock(fake / 3600 % 24, fake / 60 % 60);
		}
		if (rec && c % 10 == 0) { snprintf(p, 200, "%s/demo-%04d.ppm", dir, frame++); write_ppm(p); }
	}
}
static void shot(const char *name) { char p[200]; usage_view_set_ages(0, 0); run(1000); snprintf(p, 200, "%s/%s.ppm", dir, name); write_ppm(p); }
static bool on_screen(lv_obj_t *o, const char *s)
{
	if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
	if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), s)) return true;
	for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) if (on_screen(lv_obj_get_child(o, i), s)) return true;
	return false;
}
/* Run until the crab says it, so a picture shows the line it is about. */
static void until(const char *s)
{
	for (int t = 0; t < 1200; t++) { if (on_screen(lv_screen_active(), s)) { run(700); return; } run(300); }
	printf("NEVER SAID %s\n", s);
}
static void tok(const char *p, double a, double b, double y, int mo, int yr)
{
	char m[200];
	snprintf(m, 200, "{\"t\":\"tok\",\"p\":\"%s\",\"d\":%.0f,\"m\":%.0f,\"y\":%.0f,\"mo\":%d,\"yr\":%d,\"part\":0}", p, a, b, y, mo, yr);
	token_line_msg(m); usage_view_tokens();
}
static void rows(char pv, int k)
{
	struct msg_srow r = { .i = 0, .n = 1, .tot = 1, .pg = 0, .pv = pv, .cx = 40, .k = k };
	usage_view_set_srow(&r, 0);
}
static void fresh(void) { usage_view_update(38, 9000, 52, 250000); usage_view_set_provider2("codex", 21, 64, 11000, 300000, false); }
static void local(double tps, int td)
{
	char m[400];
	snprintf(m, 400, "{\"st\":\"gen\",\"src\":\"Ollama\",\"m\":\"qwen3-coder 30b\",\"p\":\"30B\",\"q\":\"Q4_K_M\",\"cx\":32768,\"td\":%d,\"tps\":%.1f,\"pk\":48.2,"
		 "\"og\":100,\"more\":0,\"vu\":13441,\"vt\":16303,\"gu\":94,\"gt\":61,\"gw\":213}", td, tps);
	local_page_line(m);
}
int main(int c, char **v)
{
	static uint8_t buf[SCR_W * 40 * 2];
	struct theme_custom t = { .c = { 0x0A1622, 0xFFF8EC, 0x2FBF71, 0xFFC94D, 0x2FBF71, 0xFFC94D, 0xFF4D4D }, .w = THEME_W_THICK, .flat = false, .dot = true, .by_gauge = true };
	(void)c; dir = v[1]; lv_init();
	lv_display_t *d = lv_display_create(SCR_W, SCR_H);
	lv_display_set_flush_cb(d, flush_cb); lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
	theme_select_custom(&t); usage_view_set_focus(false, false); usage_view_init(); settle();
	usage_view_set_status(USAGE_STATUS_OK); usage_view_set_provider1("claude");
	date(2026, 12, 25, 17, 22); fresh(); usage_view_set_activity(1);
	tok("claude", 3120456, 84210333, 1310447120, 12, 2026); tok("codex", 412000, 8123450, 61234567, 12, 2026);
	run(6000);

	/* demo.gif: a prompt from start to finish, then the other two pages */
	rec = true; run(2500); usage_view_set_activity(2); run(5000);
	usage_view_set_activity(1); mascot_test(3); run(4000);
	rows('x', FMT_SROW_WORK); usage_view_page_step(1); run(4500);
	for (int i = 0; i < 40; i++) local(44 + i * 7 % 5, 12400 + i * 44);
	usage_view_page_step(1);
	for (int i = 0; i < 5; i++) { local(44 + i * 3 % 5, 14200 + i * 47); run(1000); }
	rec = false;

	/* the three pages */
	for (int i = 0; i < 40; i++) { local(43 + i * 7 % 6, 14400 + i * 44); run(2000); }
	shot("local");
	usage_view_page_step(-1); fresh(); run(7000); shot("codex");
	rows('x', FMT_SROW_IDLE); usage_view_page_step(-1); date(2026, 12, 25, 17, 22); fresh(); until("Xmas"); shot("claude");

	/* what it tells you */
	usage_view_clear_srows();
	usage_view_set_activity(2);
	for (int i = 0; i < 16; i++) { usage_view_update(38 + i / 2, 9000 - 90 * i, 52 + i / 4, 250000); run(90000); }
	date(2026, 12, 25, 17, 46); usage_view_update(45, 7560, 55, 248560); until("Fuel"); shot("fuel");
	usage_view_set_activity(3); run(420000); date(2026, 12, 25, 17, 54); usage_view_update(45, 7080, 55, 248080); until(" min"); shot("waiting");
	usage_view_set_activity(1); run(3000); date(2026, 12, 25, 18, 2); usage_view_update(47, 6600, 55, 247600); mascot_test(3); run(1500); shot("done");

	/* the rest of the year */
	for (int i = 0; i < 9; i++) { mascot_test(4); run(500); }
	run(60000);
	static const struct { const char *n; int y, mo, d, h; const char *say; } day[] = {
		{ "newyear", 2026, 12, 31, 21, "New Year" }, { "valentine", 2027, 2, 14, 14, NULL }, { "summer", 2027, 7, 14, 14, NULL }, { "halloween", 2027, 10, 31, 19, "Halloween" } };
	for (int i = 0; i < 4; i++) {
		date(day[i].y, day[i].mo, day[i].d, day[i].h, 15); fresh();
		tok("claude", 3120456, 84210333, 1310447120, day[i].mo, day[i].y); run(40000);
		date(day[i].y, day[i].mo, day[i].d, day[i].h, 15); fresh(); if (day[i].say) until(day[i].say); shot(day[i].n);
	}
	printf("%d frames\n", frame);
	return 0;
}
