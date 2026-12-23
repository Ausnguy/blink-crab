/*
 * The crab's two friends: a little robot on the Codex page, and a llama on
 * the Local page. Boxes only, like the crab; mascot.c owns the scene.
 */
#include "mascot_draw.h"
#include "local_page.h"

#define B mascot_box
#define INK 0x0B1220
#define STEEL 0xC9D3E3
#define STEEL_D 0x8A97AD
#define GLOW 0x5FE3C0
#define AMBER 0xFFC94D
#define ROSE 0xFF6B6B
#define SCARF 0x4DA3FF
#define SNOW 0xFFFFFF

/* A monitor for a head, a prompt for a face. */
void bot_draw(const struct pose *p)
{
	int x = MASCOT_CX + p->dx, g = MASCOT_GROUND + p->dy;
	int top = g - 62;				/* the head's top edge */
	int hx = x + p->lean / 2;
	bool blink = (p->ms / 400) & 1;
	uint32_t ink = p->mood == MASCOT_FAILED ? ROSE : p->mood == MASCOT_NEEDS_YOU ? AMBER : GLOW;

	/* feet, legs, body */
	B(x - 16, g - 5, 12, 5, STEEL_D, false); B(x + 4, g - 5, 12, 5, STEEL_D, false);
	B(x - 12, g - 10, 5, 6, STEEL_D, false); B(x + 7, g - 10, 5, 6, STEEL_D, false);
	B(x - 17, g - 25, 34, 16, STEEL, false);
	B(x - 4, g - 19, 8, 5, p->mood == MASCOT_WORKING && blink ? GLOW : STEEL_D, false);
	/* arms */
	for (int s = -1; s <= 1; s += 2) {
		int up = s < 0 ? p->la : p->ra;

		B(x + (s < 0 ? -24 : 18), g - 23 - up, 6, 13, STEEL_D, false);
		B(x + (s < 0 ? -26 : 16), g - (up > 8 ? 28 : 13) - up, 10, 6, STEEL, false);
	}
	/* head: a case with a dark screen in it, and an ear each side */
	B(hx - 30, top + 12, 4, 12, STEEL_D, false); B(hx + 26, top + 12, 4, 12, STEEL_D, false);
	B(hx - 26, top, 52, 36, STEEL, false);
	B(hx - 22, top + 4, 44, 28, INK, false);
	int ex = hx + p->look, ey = top + 11;

	if (p->mood == MASCOT_FAILED) {			/* x x */
		for (int s = -1; s <= 1; s += 2) {
			int c = ex + s * 10;

			B(c - 4, ey, 3, 3, ink, false); B(c + 2, ey, 3, 3, ink, false);
			B(c - 1, ey + 3, 3, 3, ink, false);
			B(c - 4, ey + 6, 3, 3, ink, false); B(c + 2, ey + 6, 3, 3, ink, false);
		}
	} else if (p->mood == MASCOT_WORKING && !p->happy) {
		/* typing at a prompt: a line grows, then a new one starts */
		int k = (int)(p->ms / 160) % 18, row = (int)(p->ms / 2880) % 3;

		for (int i = 0; i < 3; i++) {
			int w = i < row ? 14 + (i * 7 + (int)(p->ms / 8640) * 5) % 14 : i == row ? 2 * LV_MIN(k, 14) : 0;

			B(hx - 18, top + 8 + i * 8, 3, 4, AMBER, false);
			B(hx - 12, top + 8 + i * 8, w, 4, ink, false);
			if (i == row && blink) {
				B(hx - 11 + w, top + 7 + i * 8, 4, 6, SNOW, false);
			}
		}
	} else if (p->happy || (p->mood == MASCOT_READY && !p->shut)) {	/* ^ ^ */
		for (int s = -1; s <= 1; s += 2) {
			int c = ex + s * 10;

			B(c - 5, ey + 5, 4, 3, ink, false); B(c + 1, ey + 5, 4, 3, ink, false);
			B(c - 3, ey + 2, 6, 3, ink, false);
		}
		B(ex - 4, ey + 13, 8, 2, ink, false);
	} else {					/* two cursors for eyes */
		int h = p->shut ? 2 : 11, y = p->shut ? ey + 6 : ey;

		B(ex - 12, y, 6, h, ink, false); B(ex + 6, y, 6, h, ink, false);
	}
	if (p->xmas) {
		B(x - 18, g - 27, 36, 5, SCARF, false);
		B(x - 13, g - 27, 5, 5, SNOW, false); B(x + 1, g - 27, 5, 5, SNOW, false);
		B(x + 8, g - 23, 7, 10, SCARF, false); B(x + 8, g - 15, 7, 2, SNOW, false);
		mascot_hat(hx, top + 2, p->lean, 1024);
	} else {
		B(hx - 1, top - 9, 3, 9, STEEL_D, false);
		B(hx - 3 + p->lean / 3, top - 14, 8, 7, blink ? ink : STEEL_D, true);
	}
}

#define WOOL 0xF4E7D0
#define WOOL_D 0xD8C3A0
#define FACE 0xE9D3B0
#define HOOF 0x7A5C3E
#define BLANKET 0xD7263D

static void zed(int x, int y, int s, uint32_t c)
{
	B(x, y, 4 * s, s, c, false); B(x + 2 * s, y + s, s, s, c, false);
	B(x + s, y + 2 * s, s, s, c, false); B(x, y + 3 * s, 4 * s, s, c, false);
}

/* Facing the speed it is making. It trots and spits tokens while a model
 * answers, stands and chews with one loaded, and sleeps with none. */
void llama_draw(const struct pose *p)
{
	enum local_state st = local_page_state();
	bool gen = st == LOCAL_GEN, bed = st == LOCAL_EMPTY || st == LOCAL_NONE;
	int tps = local_page_tps();
	int beat = tps >= 60 ? 80 : tps >= 20 ? 120 : 180;	/* faster model, faster legs */
	int f = gen ? (int)(p->ms / beat) & 3 : 0;
	int g = MASCOT_GROUND, x = MASCOT_CX - 8 + (gen ? 0 : p->dx / 2);
	int hop = gen ? -(f & 1) * 2 : p->dy;
	int low = bed ? 16 : 0;				/* legs folded under */
	int by = g - 42 + low + hop;			/* the back */
	int chew = !gen && !bed ? (int)(p->ms / 260) & 1 : 0;
	int nod = bed ? 18 : st == LOCAL_WAKE ? 6 + mascot_wob((int)p->ms / 5, 6) : p->lean / 2;

	if (!bed) {					/* legs, in diagonal pairs */
		static const int8_t lx[4] = { -23, -13, 7, 16 };

		for (int i = 0; i < 4; i++) {
			int up = gen && ((i & 1) ^ (f >> 1)) ? 5 : 0, sw = gen ? ((i & 1) ^ (f >> 1) ? 2 : -2) : 0;

			B(x + lx[i] + sw, by + 23, 7, g - by - 26 - up, WOOL_D, false);
			B(x + lx[i] + sw, g - 4 - up, 7, 4, HOOF, false);
		}
	} else {
		B(x - 24, g - 5, 14, 5, WOOL_D, false); B(x + 6, g - 5, 16, 5, WOOL_D, false);
	}
	/* tail, body, blanket */
	B(x - 32, by + 2 + (gen ? mascot_wob((int)p->ms, 2) : 0), 8, 9, WOOL, false);
	B(x - 27, by, 52, 25, WOOL, false);
	B(x - 24, by - 2, 46, 4, WOOL, false);
	B(x - 24, by + 22, 46, 4, WOOL_D, false);
	B(x - 14, by - 2, 24, 18, BLANKET, false);
	for (int i = 0; i < 3; i++) {
		B(x - 12 + i * 8, by + 5, 4, 4, i & 1 ? SNOW : AMBER, false);
	}
	B(x - 14, by + 14, 24, 3, AMBER, false);
	/* neck and head */
	int nx = x + 16, ny = by - 24 + nod;

	B(nx, ny + 8, 13, by + 14 - ny - 8, WOOL, false);
	if (p->xmas) {
		B(nx - 1, by - 6 + nod / 3, 15, 5, 0x2FBF71, false);
		B(nx + 2, by - 6 + nod / 3, 4, 5, SNOW, false);
	}
	B(nx - 1, ny - 7, 4, 9, WOOL, false); B(nx + 7, ny - 7, 4, 9, WOOL, false);
	B(nx - 2, ny, 18, 14, WOOL, false);
	B(nx + 11, ny + 5, 13, 8 + (gen && f == 0 ? 1 : 0), FACE, false);
	B(nx + 20, ny + 6, 3, 2, HOOF, false);
	if (gen && (f & 1)) {
		B(nx + 19, ny + 11, 5, 3, HOOF, false);		/* mouth open */
	} else {
		B(nx + 15 + chew * 2, ny + 11, 7, 1, HOOF, false);
	}
	if (p->happy) {
		B(nx + 6, ny + 5, 6, 2, INK, false); B(nx + 7, ny + 4, 4, 2, INK, false);
	} else {
		bool shut = p->shut || bed;

		B(nx + 7, shut ? ny + 7 : ny + 4, 4, shut ? 1 : 5, INK, false);
	}
	if (p->xmas) {
		mascot_hat(nx + 5, ny + 2, p->lean, 560);
	}
	if (gen) {				/* tokens, on their way to the number */
		static const uint32_t c[4] = { GLOW, AMBER, SCARF, ROSE };

		for (int i = 0; i < 5; i++) {
			int t = (int)(p->ms / (tps >= 60 ? 2 : 4) + (uint32_t)i * 205) % 1024;
			int d = t * (MASCOT_W - nx - 22) / 1024;

			B(nx + 24 + d, ny + 9 - mascot_wob(t * 180 / 1024, 7), 5, 5, c[i & 3], false);
		}
	} else if (bed) {
		for (int i = 0; i < 3; i++) {
			int t = (int)(p->ms / 4 + (uint32_t)i * 341) % 1024;

			if (t < 900) {
				zed(nx + 16 + t * 14 / 1024 + i, ny - 8 - t * 26 / 1024, 1 + (t > 420), STEEL_D);
			}
		}
	}
}
