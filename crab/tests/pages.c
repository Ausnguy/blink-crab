/* The Codex and Local pages, in every state they have. */
#define main orig_main
#include "render_main.c"
#undef main
#include "mascot.h"
#include "local_page.h"
#include "token_line.h"
#include "msg_parse.h"
static int64_t fake = 1798046520; int64_t net_time_local_s(void) { return fake; }
static void run(int ms) { static int c; for (int i = 0; i < ms / 10; i++) { lv_tick_inc(10); lv_timer_handler(); if (++c % 100 == 0) { fake++; usage_view_tick_1s(); } } }
static int n; static const char *dir;
static void shot(void) { char p[200]; snprintf(p, 200, "%s/%03d.ppm", dir, n++); write_ppm(p); }
static void rows(char k) {
	struct msg_srow r = { .i = 0, .n = 1, .tot = 1, .pg = 0, .pv = 'x', .cx = 40 };
	r.k = k == 'w' ? FMT_SROW_WORK : k == 'q' ? FMT_SROW_WAIT : k == 'f' ? FMT_SROW_FAIL : FMT_SROW_IDLE;
	usage_view_set_srow(&r, 0);
}
static void tok(const char *p, double a, double b, double y, int part) { char m[200]; snprintf(m, 200, "{\"t\":\"tok\",\"p\":\"%s\",\"d\":%.0f,\"m\":%.0f,\"y\":%.0f,\"mo\":12,\"yr\":2026,\"part\":%d}", p, a, b, y, part); token_line_msg(m); usage_view_tokens(); }
static void codex(void) { usage_view_set_provider2("codex", 21, 64, 11000, 300000, false); }
#define GPU "\"vu\":13441,\"vt\":16303,\"gu\":94,\"gt\":61,\"gw\":213}"
#define MOD "\"src\":\"Ollama\",\"m\":\"qwen3-coder-next 80b-32k\",\"p\":\"80B\",\"q\":\"Q4_K_M\",\"cx\":32768,"
int main(int c, char **v)
{
	static uint8_t buf[SCR_W * 40 * 2];
	struct theme_custom t = { .c = { 0x0A1622, 0xFFF8EC, 0x2FBF71, 0xFFC94D, 0x2FBF71, 0xFFC94D, 0xFF4D4D }, .w = THEME_W_THICK, .flat = false, .dot = true, .by_gauge = true };
	(void)c; dir = v[1]; lv_init();
	lv_display_t *d = lv_display_create(SCR_W, SCR_H);
	lv_display_set_flush_cb(d, flush_cb); lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
	theme_select_custom(&t); usage_view_set_focus(false, false); usage_view_init(); settle();
	usage_view_set_status(USAGE_STATUS_OK); usage_view_set_provider1("claude");
	usage_view_update(38, 9000, 52, 250000); usage_view_set_activity(1); usage_view_set_clock(17, 22); run(1500); shot();
	tok("claude", 3120456, 84210333, 1310447120, 1); run(1500); shot();
	usage_view_page_step(1); run(2500); shot();			/* no Codex */
	codex(); run(3000); shot();					/* it arrives */
	tok("codex", 0, 812345, 61234567, 0); run(1000); shot();
	tok("codex", 999949999, 999949999999, 888888888888, 1);	/* as wide as it gets */
	rows('w'); run(5000); shot(); run(4300); shot(); rows('q'); run(1300); shot();
	rows('f'); run(900); shot(); rows('i'); run(1500); shot();
	usage_view_page_step(1); run(1500); shot();			/* never heard */
	local_page_line("{\"t\":\"local\",\"st\":\"none\"}"); run(1000); shot();
	local_page_line("{\"st\":\"empty\",\"src\":\"Ollama\",\"td\":12400,\"n\":5,\"vu\":6268,\"vt\":16303,\"gu\":4,\"gt\":43,\"gw\":32}"); run(5000); shot();
	local_page_line("{\"st\":\"wake\",\"src\":\"Ollama\",\"td\":12400,\"n\":5,\"vu\":9268,\"vt\":16303,\"gu\":14,\"gt\":43,\"gw\":62}"); run(1000); shot();
	char m[512];
	for (int i = 0; i < 40; i++) {
		snprintf(m, sizeof m, "{\"st\":\"gen\"," MOD "\"td\":%d,\"tps\":%d.%d,\"pk\":24.1,\"og\":71,\"more\":0," GPU, 12400 + i * 44, 20 + (i * 7) % 4, (i * 3) % 10);
		local_page_line(m); run(2000);
		if (i == 2 || i == 39) shot();
	}
	local_page_line("{\"st\":\"load\"," MOD "\"td\":14100,\"tps\":21.9,\"pk\":24.1,\"og\":100,\"un\":245,\"more\":0,\"vu\":13000,\"vt\":16303,\"gu\":3,\"gt\":47,\"gw\":40}"); run(3000); shot(); run(4300); shot();
	local_page_line("{\"st\":\"load\",\"src\":\"LM Studio\",\"m\":\"Gemma 4 26B\",\"p\":\"26B-A4B\",\"q\":\"Q4_K_XL\",\"cx\":131072,\"more\":2,\"td\":0,\"sz\":15900,\"um\":1,\"vu\":41000,\"vt\":65536,\"gu\":2}"); run(3000); shot();
	local_page_line("{\"st\":\"gen\",\"src\":\"llama.cpp\",\"m\":\"llama-4-tiny\",\"cx\":8192,\"more\":0,\"td\":999999,\"tps\":7.4,\"pk\":7.1,\"sz\":900}"); run(3000); shot();
	local_page_line("{\"st\":\"gen\",\"src\":\"vLLM\",\"m\":\"mistral-small-4-instruct-awq\",\"cx\":262144,\"more\":0,\"td\":3140000,\"tps\":1843.2,\"pk\":2100,\"vu\":47500,\"vt\":49140,\"gu\":100,\"gt\":86,\"gw\":575}"); run(3000); shot();
	fake += 40 * 86400; run(6000); shot();				/* no Christmas */
	usage_view_page_step(-1); run(2500); shot(); usage_view_page_step(-1); run(2500); shot();
	usage_view_set_provider2("", 0, 0, 0, 0, false); usage_view_page_step(1); run(2500); shot();
	return 0;
}
