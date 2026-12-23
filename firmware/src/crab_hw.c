/* The crab's own corner of the board: two flash sectors at the end of the
 * settings partition (cfg_store.c uses its first two) and the RGB light. */
#include <zephyr/kernel.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/printk.h>
#include "backlight.h"
#include "cfg_store.h"
#include "crab.h"
#include "net_time.h"

#define BASE (FIXED_PARTITION_SIZE(storage_partition) - 2 * 4096)
static const struct flash_area *fa;
static int slot = -1;
static int rd(uint32_t o, void *b, size_t n) { return flash_area_read(fa, BASE + o, b, n); }
static int wr(uint32_t o, const void *b, size_t n) { return flash_area_write(fa, BASE + o, b, n); }
static int er(uint32_t o) { return flash_area_erase(fa, BASE + o, 4096); }
static const struct crab_flash fl = { rd, wr, er };

void crab_hw_load(struct crab_save *s)
{
	if (fa == NULL && flash_area_open(FIXED_PARTITION_ID(storage_partition), &fa) != 0) {
		fa = NULL;
		return;
	}
	printk("[crab] save %s\n", crab_load(&fl, s, &slot) ? "loaded" : "empty");
}
void crab_hw_save(struct crab_save *s)
{
	if (fa != NULL && !crab_store(&fl, s, &slot)) {
		printk("[crab] could not save\n");
	}
}

static const struct pwm_dt_spec ch[3] = {
	PWM_DT_SPEC_GET(DT_NODELABEL(crab_led_a)),
	PWM_DT_SPEC_GET(DT_NODELABEL(crab_led_b)),
	PWM_DT_SPEC_GET(DT_NODELABEL(crab_led_c)),
};
/* 0-255 each, for the pins in order 4, 16, 17. The light is lit by a LOW pin. */
void crab_hw_led(const uint8_t v[3])
{
	for (int i = 0; i < 3; i++) {
		if (pwm_is_ready_dt(&ch[i])) {
			pwm_set_pulse_dt(&ch[i], ch[i].period / 255 * (255 - v[i]) +
					 (v[i] == 0 ? ch[i].period % 255 : 0));
		}
	}
}
bool crab_hw_quiet(void)
{
	uint8_t on;
	uint16_t from, until;
	int h = 0, m = 0;
	bool have = net_time_local(&h, &m);

	cfg_get_quiet(&on, &from, &until);
	return backlight_quiet_now(on != 0, from, until, have, h * 60 + m);
}
