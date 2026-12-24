/*
 * The XPT2046, in place of Zephyr's driver for it. What that one did here:
 *
 *  - read once for each edge of the chip's interrupt line, and none in
 *    between, so a finger held or sliding could go unreported for a while;
 *  - averaged everything, the readings of a finger still landing or already
 *    lifting too, so the first and last positions of a tap were off;
 *  - said "up" 100 ms after the last edge;
 *  - switched its interrupt back on after a reading, and lost a finger that
 *    had landed just before that.
 *
 * This one reads every 10 ms from the first edge until the finger is gone,
 * takes the middle of twelve readings, throws away a set that disagrees with
 * itself, believes a finger once two sets agree on where it is, and puts the
 * result through this board's own map (touch_cal.c).
 *
 * It reports as the old one did: ABS_X is the screen's y and ABS_Y its x,
 * which is what the LVGL glue and ui_swipe.c expect.
 */
#define DT_DRV_COMPAT xptek_xpt2046

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/input/input.h>
#include <zephyr/kernel.h>
#include "touch_cyd.h"

#define ROUNDS 14
#define SKIP 2			/* the plates are still charging */
#define KEEP (ROUNDS - SKIP)
#define POLL_MS 10
#define Z_DOWN DT_INST_PROP(0, z_threshold)
#define Z_UP (Z_DOWN * 5 / 8)
#define SPREAD_MAX 90		/* about 7 px */
#define AGREE_PX 10
#define LAND_TRIES 4		/* a fast swipe never agrees with itself */
#define UP_POLLS 4
#define ROUGH_POLLS 3		/* a noisy panel is still better than a deaf one */
#define QUIET_POLLS 5
#define SAY_MS 40		/* a finger held still is still there */

static const struct spi_dt_spec bus =
	SPI_DT_SPEC_INST_GET(0, SPI_OP_MODE_MASTER | SPI_TRANSFER_MSB | SPI_WORD_SET(8));
static const struct gpio_dt_spec irq = GPIO_DT_SPEC_INST_GET(0, int_gpios);
static const struct device *self;
static struct gpio_callback irq_cb;
static void poll(struct k_work *work);
static K_WORK_DELAYABLE_DEFINE(poll_work, poll);

static struct touch_map map;
static struct k_spinlock lock;
static bool setup, down, said_down;
static int rough, seen_z, seen_dx, seen_dy;
static int tries, low, quiet, cx, cy, sx, sy, raw_x, raw_y;
static unsigned raw_seq;
static int64_t said_at;

#define CMD(ch, on) (BIT(7) | ((ch) << 4) | ((on) ? 3 : 0))
#define U16(b, i) ((((b)[i] & 0x7f) << 5) | ((b)[(i) + 1] >> 3))

/* Pressure, and the position when the readings agree on one. */
static int sample(int *rx, int *ry, bool *steady)
{
	/* Z1, Z2, X, Y, each asked for while the one before comes in. */
	static const uint8_t ask[9] = { [0] = CMD(3, 1), [2] = CMD(4, 1), [4] = CMD(5, 1), [6] = CMD(1, 0) };
	uint8_t got[9];
	const struct spi_buf t = { .buf = (void *)ask, .len = sizeof(ask) }, r = { .buf = got, .len = sizeof(got) };
	const struct spi_buf_set ts = { &t, 1 }, rs = { &r, 1 };
	int x[KEEP], y[KEEP], z = 0, dx, dy;

	*steady = false;
	for (int i = 0; i < ROUNDS; i++) {
		if (spi_transceive_dt(&bus, &ts, &rs) < 0) {
			return 0;
		}
		if (i >= SKIP) {
			z += U16(got, 1) + 4096 - U16(got, 3);
			x[i - SKIP] = U16(got, 5);
			y[i - SKIP] = U16(got, 7);
		}
	}
	*rx = touch_middle(x, KEEP, &dx);
	*ry = touch_middle(y, KEEP, &dy);
	*steady = dx <= SPREAD_MAX && dy <= SPREAD_MAX;
	seen_dx = dx;
	seen_dy = dy;
	return z / KEEP;
}

static void say(bool on)
{
	if (on) {
		sx = cx;
		sy = cy;
		said_at = k_uptime_get();
		input_report_abs(self, INPUT_ABS_X, sy, false, K_FOREVER);
		input_report_abs(self, INPUT_ABS_Y, sx, false, K_FOREVER);
	}
	said_down = on;
	input_report_key(self, INPUT_BTN_TOUCH, on, true, K_FOREVER);
}

static void listen(void)
{
	(void)gpio_add_callback(irq.port, &irq_cb);
	if (gpio_pin_get_dt(&irq) > 0) {	/* it landed while we were deaf */
		(void)gpio_remove_callback(irq.port, &irq_cb);
		k_work_reschedule(&poll_work, K_MSEC(POLL_MS));
	}
}

static void poll(struct k_work *work)
{
	int rx = 0, ry = 0, x, y;
	bool steady;
	int z = sample(&rx, &ry, &steady);

	ARG_UNUSED(work);
	if (z > (down ? Z_UP : Z_DOWN)) {
		low = quiet = 0;
		seen_z = z;
		rough = steady ? 0 : rough + 1;
		if (steady || rough >= ROUGH_POLLS) {
			touch_map_at(&map, rx, ry, &x, &y);
			bool near = tries > 0 && abs(x - cx) <= AGREE_PX && abs(y - cy) <= AGREE_PX;

			cx = x;
			cy = y;
			if (!down && (near || ++tries >= LAND_TRIES)) {
				down = true;
			}
			if (down) {
				k_spinlock_key_t k = k_spin_lock(&lock);

				raw_x = rx;
				raw_y = ry;
				raw_seq++;
				k_spin_unlock(&lock, k);
			}
			if (down && !setup && (!said_down || abs(cx - sx) >= 2 || abs(cy - sy) >= 2 ||
					       k_uptime_get() - said_at >= SAY_MS)) {
				say(true);
			}
		}
	} else if (down) {
		if (++low >= UP_POLLS) {
			down = false;
			tries = low = 0;
		}
	} else {
		tries = rough = 0;
		quiet++;
	}
	if (said_down && (!down || setup)) {
		say(false);
	}
	if (quiet >= QUIET_POLLS) {
		quiet = 0;
		listen();
		return;
	}
	k_work_reschedule(&poll_work, K_MSEC(POLL_MS));
}

static void landed(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(pins);
	(void)gpio_remove_callback(dev, cb);	/* it chatters while the chip is read */
	k_work_reschedule(&poll_work, K_NO_WAIT);
}

void touch_default_map(struct touch_map *t)
{
	int32_t kx = (240 << 16) / (DT_INST_PROP(0, max_x) - DT_INST_PROP(0, min_x));
	int32_t ky = (320 << 16) / (DT_INST_PROP(0, max_y) - DT_INST_PROP(0, min_y));

	*t = (struct touch_map){ { 0, ky, -ky * DT_INST_PROP(0, min_y), kx, 0, -kx * DT_INST_PROP(0, min_x) } };
}

void touch_set_map(const struct touch_map *t)
{
	unsigned int k = irq_lock();

	map = *t;
	irq_unlock(k);
}

void touch_setup_mode(bool on) { setup = on; }

bool touch_raw(int *rx, int *ry, unsigned *seq)
{
	k_spinlock_key_t k = k_spin_lock(&lock);

	*rx = raw_x;
	*ry = raw_y;
	*seq = raw_seq;
	k_spin_unlock(&lock, k);
	return down;
}

static int init(const struct device *dev)
{
	self = dev;
	touch_default_map(&map);
	if (!spi_is_ready_dt(&bus) || !gpio_is_ready_dt(&irq) ||
	    gpio_pin_configure_dt(&irq, GPIO_INPUT) < 0 ||
	    gpio_pin_interrupt_configure_dt(&irq, GPIO_INT_EDGE_TO_ACTIVE) < 0) {
		return -ENODEV;
	}
	gpio_init_callback(&irq_cb, landed, BIT(irq.pin));
	return gpio_add_callback(irq.port, &irq_cb);
}
DEVICE_DT_INST_DEFINE(0, init, NULL, NULL, NULL, POST_KERNEL, CONFIG_INPUT_INIT_PRIORITY, NULL);

/* For the setup's log: how hard and how noisy the last touch was. */
void touch_seen(int *z, int *dx, int *dy)
{
	*z = seen_z;
	*dx = seen_dx;
	*dy = seen_dy;
}
