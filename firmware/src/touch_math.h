#ifndef TOUCH_MATH_H
#define TOUCH_MATH_H
#include <stdbool.h>
#include <stdint.h>
/*
 * Raw touch readings to pixels, as pure functions (crab/tests/touch_test.c).
 *
 *   x = (m[0] * rx + m[1] * ry + m[2]) / 65536        and y from m[3..5]
 *
 * Six numbers rather than four, so that a panel glued on a little crooked,
 * or wired the other way round, comes out straight too.
 */
struct touch_map {
	int32_t m[6];
};

static inline void touch_map_at(const struct touch_map *t, int rx, int ry, int *x, int *y)
{
	int64_t a = (int64_t)t->m[0] * rx + (int64_t)t->m[1] * ry + t->m[2];
	int64_t b = (int64_t)t->m[3] * rx + (int64_t)t->m[4] * ry + t->m[5];

	a = (a + 32768) >> 16;
	b = (b + 32768) >> 16;
	*x = a < 0 ? 0 : a > 319 ? 319 : (int)a;
	*y = b < 0 ? 0 : b > 239 ? 239 : (int)b;
}

/* A map no real panel has is a bad save or taps in the wrong places. */
static inline bool touch_map_sane(const struct touch_map *t)
{
	/* 240 and 320 px over about 3300 counts: 0.07 and 0.1 px each */
	int64_t det = (int64_t)t->m[0] * t->m[4] - (int64_t)t->m[1] * t->m[3];
	int64_t d = det < 0 ? -det : det;

	for (int i = 0; i < 6; i++) {
		if (i % 3 != 2 && (t->m[i] > 16000 || t->m[i] < -16000)) {
			return false;
		}
	}
	return d > 4000000 && d < 130000000;	/* 0.03^2 and 0.17^2 in 16.16 squared */
}

/* Best fit through n taps. Returns how far the worst one is off, in tenths of
 * a pixel, or -1 when no fit makes sense. */
static inline int touch_fit(const int (*raw)[2], const int (*px)[2], int n, struct touch_map *out)
{
	double mx = 0, my = 0, sxx = 0, syy = 0, sxy = 0, worst = 0, c[6];

	for (int i = 0; i < n; i++) {
		mx += raw[i][0];
		my += raw[i][1];
	}
	mx /= n;
	my /= n;
	for (int i = 0; i < n; i++) {
		double x = raw[i][0] - mx, y = raw[i][1] - my;

		sxx += x * x;
		syy += y * y;
		sxy += x * y;
	}
	double det = sxx * syy - sxy * sxy;

	if (n < 3 || det < 1e9) {
		return -1;
	}
	for (int k = 0; k < 2; k++) {
		double p = 0, sxp = 0, syp = 0;

		for (int i = 0; i < n; i++) {
			p += px[i][k];
			sxp += (raw[i][0] - mx) * px[i][k];
			syp += (raw[i][1] - my) * px[i][k];
		}
		c[3 * k] = (sxp * syy - syp * sxy) / det;
		c[3 * k + 1] = (syp * sxx - sxp * sxy) / det;
		c[3 * k + 2] = p / n - c[3 * k] * mx - c[3 * k + 1] * my;
	}
	for (int i = 0; i < 6; i++) {
		double v = c[i] * 65536;

		if (v > 2e9 || v < -2e9) {
			return -1;
		}
		out->m[i] = (int32_t)(v + (v < 0 ? -0.5 : 0.5));
	}
	for (int i = 0; i < n; i++) {
		for (int k = 0; k < 2; k++) {
			double e = c[3 * k] * raw[i][0] + c[3 * k + 1] * raw[i][1] + c[3 * k + 2] - px[i][k];

			e = e < 0 ? -e : e;
			worst = e > worst ? e : worst;
		}
	}
	return touch_map_sane(out) ? (int)(worst * 10 + 0.5) : -1;
}

/* The middle of n readings, and in `spread` how far apart the middle half
 * lies: a finger landing or lifting, or half on the panel, scatters them. */
static inline int touch_middle(int *v, int n, int *spread)
{
	for (int i = 1; i < n; i++) {
		int k = v[i], j = i;

		for (; j > 0 && v[j - 1] > k; j--) {
			v[j] = v[j - 1];
		}
		v[j] = k;
	}
	int sum = 0, from = n / 4, to = n - n / 4;

	for (int i = from; i < to; i++) {
		sum += v[i];
	}
	*spread = v[to - 1] - v[from];
	return sum / (to - from);
}
#endif
