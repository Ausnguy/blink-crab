#ifndef MASCOT_DRAW_H
#define MASCOT_DRAW_H
#include "mascot.h"
/* What mascot.c lends the other two characters (friends.c). */
struct pose {
	int dx, dy, lean, la, ra, look;	/* px: moved, hopped, tipped, arms up, eyes */
	uint32_t ms;			/* the scene's clock */
	bool shut, xmas;		/* eyes; dressed for it */
	bool happy;			/* just petted */
	enum mascot_mood mood;
};
void mascot_box(int x, int y, int w, int h, uint32_t rgb, bool round);
int32_t mascot_wob(int32_t deg, int32_t amp);
void mascot_hat(int x, int y, int lean, int turn);
void bot_draw(const struct pose *p);
void llama_draw(const struct pose *p);
#define MASCOT_CX (MASCOT_W / 2)
#define MASCOT_GROUND 104
#endif
