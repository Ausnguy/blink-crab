#ifndef CRAB_H
#define CRAB_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
/* What the crab remembers across power cuts: one 256-byte record. */
struct crab_save {
	uint32_t magic, seq, xp, tasks;
	int32_t day;			/* local days since 1970 of the last task */
	uint16_t today, streak, best;
	uint8_t opened, bday_m, bday_d;	/* month 1-12; 0 = none */
	uint8_t outfit;			/* 0 auto, else 1 + enum outfit */
	uint8_t light_off, led_order, armed, spare;
	char name[24];
	char msg[160];
	uint16_t seen;			/* visitors met, one bit each */
	int32_t bud_day;		/* the day bud_w0 was read */
	uint32_t work_s;		/* time at work, and what it used of the */
	uint16_t work_pct;		/* five hours: together, a rate */
	uint8_t bud_w0, spare2;		/* weekly percent as that day began */
	uint8_t pad[20];
	uint32_t crc;
};
enum outfit { O_NONE, O_SHADES, O_PARTY, O_COWBOY, O_WIZARD, O_TOPHAT, O_CROWN, O_COUNT, O_SANTA };
#define CRAB_MAGIC 0x43524142u
int crab_level(uint32_t xp);
uint32_t crab_level_xp(int level);		/* XP at which it starts */
int crab_unlock_level(enum outfit o);
enum outfit crab_best_outfit(int level);
/* A task of `secs` finished at local second `now` (-1 unknown). True on a new level. */
bool crab_task_done(struct crab_save *s, uint32_t secs, int64_t now);
int crab_streak(const struct crab_save *s, int64_t now);	/* 0 once broken */
int crab_today(const struct crab_save *s, int64_t now);
/* Once a second. `prev` and `s` are the five-hour percent before and now, -1
 * unknown. True when the save should be written soon. */
bool crab_second(struct crab_save *c, int prev, int s, int w, bool working, int64_t now);
int crab_fuel_min(const struct crab_save *c, int s);	/* minutes of work left, -1 */
bool crab_budget(const struct crab_save *c, int w, int32_t in_w, int64_t now, int *used, int *of);
int crab_milestone(uint32_t tasks);			/* this count, if it is one */
uint32_t crab_crc(const struct crab_save *s);
bool crab_valid(const struct crab_save *s);
/* Storage over any flash: 2 sectors of 16 records. */
struct crab_flash {
	int (*read)(uint32_t off, void *b, size_t n);
	int (*write)(uint32_t off, const void *b, size_t n);
	int (*erase)(uint32_t off);		/* one 4 KB sector */
};
bool crab_load(const struct crab_flash *f, struct crab_save *out, int *slot);
bool crab_store(const struct crab_flash *f, struct crab_save *s, int *slot);
#endif
