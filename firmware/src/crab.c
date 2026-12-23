#include "crab.h"
#include <string.h>
#define SECTOR 4096
#define REC 256
#define SLOTS (2 * SECTOR / REC)
_Static_assert(sizeof(struct crab_save) == REC, "crab record size");

uint32_t crab_level_xp(int l) { return 30u * (uint32_t)l * (uint32_t)(l - 1) * (uint32_t)(l - 1); }
int crab_level(uint32_t xp)
{
	int l = 1;

	while (l < 99 && xp >= crab_level_xp(l + 1)) {
		l++;
	}
	return l;
}
int crab_unlock_level(enum outfit o)
{
	static const uint8_t at[O_COUNT] = { 1, 2, 3, 4, 6, 8, 10 };

	return o < O_COUNT ? at[o] : 1;
}
enum outfit crab_best_outfit(int level)
{
	int o = O_COUNT - 1;

	while (o > 0 && level < crab_unlock_level((enum outfit)o)) {
		o--;
	}
	return (enum outfit)o;
}
bool crab_task_done(struct crab_save *s, uint32_t secs, int64_t now)
{
	int was = crab_level(s->xp);
	uint32_t mins = secs / 60;

	s->xp += 10 + 2 * (mins > 30 ? 30 : mins);
	s->tasks++;
	if (now >= 0) {
		int32_t day = (int32_t)(now / 86400);

		if (day != s->day) {
			s->streak = day > s->day && day <= s->day + 3 && s->streak ? s->streak + 1 : 1;	/* a weekend off is fine */
			s->day = day;
			s->today = 0;
		}
		s->today++;
		if (s->streak > s->best) {
			s->best = s->streak;
		}
	}
	return crab_level(s->xp) > was;
}
int crab_streak(const struct crab_save *s, int64_t now)
{
	int32_t d = (int32_t)(now / 86400);

	return now >= 0 && d >= s->day && d <= s->day + 3 ? s->streak : 0;
}
int crab_today(const struct crab_save *s, int64_t now)
{
	return now >= 0 && now / 86400 == s->day ? s->today : 0;
}
bool crab_second(struct crab_save *c, int prev, int s, int w, bool working, int64_t now)
{
	bool dirty = false;

	if (working) {
		c->work_s++;
	}
	if (prev >= 0 && s > prev) {
		int d = s - prev;

		c->xp += 3u * (uint32_t)d;
		dirty = true;
		if (d < 30) {		/* a jump is a gap in the news, not a rate */
			c->work_pct += (uint16_t)d;
		}
	}
	if (c->work_s > 4 * 3600) {	/* lean on the recent past */
		c->work_s /= 2;
		c->work_pct /= 2;
	}
	if (now >= 0 && w >= 0) {
		int32_t day = (int32_t)(now / 86400);

		if (day != c->bud_day || w < c->bud_w0) {	/* new day, or a new week */
			c->bud_day = day;
			c->bud_w0 = (uint8_t)w;
			dirty = true;
		}
	}
	return dirty;
}
int crab_fuel_min(const struct crab_save *c, int s)
{
	if (s < 0 || c->work_s < 1200 || c->work_pct < 5) {
		return -1;
	}
	return (int)((uint64_t)(100 - s) * c->work_s / c->work_pct / 60);
}
bool crab_budget(const struct crab_save *c, int w, int32_t in_w, int64_t now, int *used, int *of)
{
	if (now < 0 || w < 0 || in_w <= 0 || c->bud_day != (int32_t)(now / 86400) || w < c->bud_w0) {
		return false;
	}
	/* Days from this morning to the reset, today and the last one included. */
	int days = (int)((in_w + now % 86400 + 86399) / 86400);

	*used = w - c->bud_w0;
	*of = (100 - c->bud_w0) / (days < 1 ? 1 : days);
	return true;
}
int crab_milestone(uint32_t n)
{
	return n == 10 || n == 50 || n == 100 || n == 250 || n == 500 || (n && n % 1000 == 0) ? (int)n : 0;
}
uint32_t crab_crc(const struct crab_save *s)
{
	const uint8_t *b = (const uint8_t *)s;
	uint32_t c = ~0u;

	for (size_t i = 0; i < offsetof(struct crab_save, crc); i++) {
		c ^= b[i];
		for (int k = 0; k < 8; k++) {
			c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
		}
	}
	return ~c;
}
bool crab_valid(const struct crab_save *s) { return s->magic == CRAB_MAGIC && s->crc == crab_crc(s); }

bool crab_load(const struct crab_flash *f, struct crab_save *out, int *slot)
{
	static struct crab_save r;	/* off the stack: 256 bytes */
	bool any = false;

	*slot = -1;
	for (int i = 0; i < SLOTS; i++) {
		if (f->read((uint32_t)i * REC, &r, REC) == 0 && crab_valid(&r) &&
		    (!any || r.seq > out->seq)) {
			*out = r;
			*slot = i;
			any = true;
		}
	}
	if (!any) {
		memset(out, 0, sizeof(*out));
	}
	return any;
}
/* The newest record stays until the next one has been read back, so a power
 * cut at any point costs at most the change being saved. */
bool crab_store(const struct crab_flash *f, struct crab_save *s, int *slot)
{
	static struct crab_save r;

	s->magic = CRAB_MAGIC;
	s->seq++;
	s->crc = crab_crc(s);
	for (int tries = 0; tries < SLOTS / 2 + 1; tries++) {
		int n = (*slot + 1) % SLOTS;

		*slot = n;
		if (n % (SLOTS / 2) == 0 && f->erase((uint32_t)n * REC) != 0) {
			return false;
		}
		if (f->write((uint32_t)n * REC, s, REC) == 0 &&
		    f->read((uint32_t)n * REC, &r, REC) == 0 && memcmp(&r, s, REC) == 0) {
			return true;
		}
	}
	return false;
}
