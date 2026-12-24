/* The touch maths, against made-up panels. */
#include <stdio.h>
#include <stdlib.h>
#include "touch_math.h"
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static const int at[5][2] = { { 26, 26 }, { 294, 26 }, { 294, 214 }, { 26, 214 }, { 160, 120 } };
int main(void)
{
	srand(7);
	int worst = 0;
	for (int k = 0; k < 20000; k++) {
		/* a panel: own gains, own edges, a little crooked, maybe mirrored */
		double gx = (11.5 + rand() % 300 / 100.0) * (rand() & 1 ? 1 : -1), gy = (9 + rand() % 250 / 100.0) * (rand() & 1 ? 1 : -1);
		double sk = (rand() % 100 - 50) / 100.0;
		double ox = gx > 0 ? 400 + rand() % 200 : 3600, oy = gy > 0 ? 200 + rand() % 200 : 3700;
		int raw[5][2]; struct touch_map m;
		#define RX(x, y) (ox + gx * (y) + sk * (x))
		#define RY(x, y) (oy + gy * (x) + sk * (y))
		for (int i = 0; i < 5; i++) {	/* a tap lands within 1 px or so */
			raw[i][0] = RX(at[i][0], at[i][1]) + rand() % 21 - 10;
			raw[i][1] = RY(at[i][0], at[i][1]) + rand() % 21 - 10;
		}
		int off = touch_fit(raw, at, 5, &m);
		CHECK(off >= 0 && off < 20);
		for (int x = 0; x < 320; x += 53) for (int y = 0; y < 240; y += 47) {
			int px, py; touch_map_at(&m, RX(x, y), RY(x, y), &px, &py);
			int e = abs(px - x) > abs(py - y) ? abs(px - x) : abs(py - y);
			if (e > worst) worst = e;
		}
		/* two dots tapped the wrong way round */
		int t = raw[1][0], u = raw[1][1]; raw[1][0] = raw[2][0]; raw[1][1] = raw[2][1]; raw[2][0] = t; raw[2][1] = u;
		off = touch_fit(raw, at, 5, &m);
		CHECK(off < 0 || off > 80);
	}
	CHECK(worst <= 3);
	int same[5][2] = { { 5, 5 }, { 5, 5 }, { 5, 5 }, { 5, 5 }, { 5, 5 } }; struct touch_map m = { { 0 } };
	CHECK(touch_fit(same, at, 5, &m) == -1 && !touch_map_sane(&m));
	/* the map in the devicetree */
	struct touch_map d = { { 0, 6345, -6345 * 321, 4826, 0, -4826 * 559 } }; int x, y;
	CHECK(touch_map_sane(&d));
	touch_map_at(&d, 559, 321, &x, &y); CHECK(x == 0 && y == 0);
	touch_map_at(&d, 3818, 3626, &x, &y); CHECK(x == 319 && y == 239);
	touch_map_at(&d, 0, 4095, &x, &y); CHECK(x == 319 && y == 0);
	int v[12] = { 2000, 2003, 1, 2001, 4095, 2002, 1999, 2000, 2004, 2001, 2000, 0 }, s;
	int mid = touch_middle(v, 12, &s); CHECK(mid >= 1999 && mid <= 2002 && s < 10);
	int w[12] = { 100, 900, 200, 800, 300, 700, 400, 600, 500, 1000, 1100, 1200 };
	touch_middle(w, 12, &s); CHECK(s > 90);
	printf("touch: 20000 panels, never more than %d px off; bad taps refused\n", worst);
	return 0;
}
