/* tools/zychord.h: MENU+START held a second fires once, in either order,
 * and again only after both are let go; and each handheld zyhome runs on
 * has its MENU and START from its own input table */
#include <stdio.h>
#include "zychord.h"
#include "../src/device/pixel2_input.h"
#include "../src/device/brick_input.h"
#include "../src/device/r36s_input.h"

static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL: %s\n", m); fails++; } } while (0)

/* The table's MENU and START are the codes it maps to them, and nothing
 * else it sends is either */
static void table(const char *name, const dev_input *in, int menu, int start)
{
	char m[96];
	int i, others = 0;

	snprintf(m, sizeof m, "%s: MENU is its table's code", name);
	CHECK(zychord_btn_of(in, menu) == ZC_MENU, m);
	snprintf(m, sizeof m, "%s: START is its table's code", name);
	CHECK(zychord_btn_of(in, start) == ZC_START, m);
	for (i = 0; i < in->n_keys; i++)
		if (in->keys[i].code != menu && in->keys[i].code != start &&
		    zychord_btn_of(in, in->keys[i].code) != ZC_NONE) others++;
	snprintf(m, sizeof m, "%s: no other key is MENU or START", name);
	CHECK(!others, m);
}

int main(void)
{
	zychord c;
	const dev_input px2 = PIXEL2_INPUT, brick = BRICK_INPUT, r36s = R36S_INPUT;

	/* FUNCTION on the Pixel 2; MENU on the Brick and FN on the R36S, both
	 * BTN_MODE; START is BTN_START on all three */
	table("pixel2", &px2, EVC_BTN_TRIGGER_HAPPY1, EVC_BTN_START);
	table("brick", &brick, EVC_BTN_MODE, EVC_BTN_START);
	table("r36s", &r36s, EVC_BTN_MODE, EVC_BTN_START);
	CHECK(zychord_btn_of(&brick, EVC_BTN_THUMBL) == ZC_NONE && zychord_btn_of(&brick, EVC_BTN_SELECT) == ZC_NONE,
	      "brick: F1 and SELECT are neither");
	CHECK(zychord_btn_of(&px2, EVC_BTN_MODE) == ZC_NONE, "pixel2: BTN_MODE is not its MENU");

	zychord_init(&c);
	CHECK(!zychord_due(&c, 0), "nothing held");
	zychord_key(&c, true, true, 0);
	CHECK(!zychord_due(&c, 5000), "MENU alone never fires");
	CHECK(zychord_wait(&c, 5000) == -1, "MENU alone: no deadline");
	zychord_key(&c, false, true, 5000);
	CHECK(zychord_wait(&c, 5000) == ZYCHORD_HOLD_MS, "the deadline is a full hold away");
	CHECK(!zychord_due(&c, 5999), "not before a second");
	CHECK(zychord_due(&c, 6000), "fires at a second");
	CHECK(!zychord_due(&c, 9000), "once per hold");
	zychord_key(&c, false, false, 9100);
	zychord_key(&c, false, true, 9200);
	CHECK(!zychord_due(&c, 12000), "START let go and pressed again, MENU still held: no second fire");
	zychord_key(&c, false, false, 12100);
	zychord_key(&c, true, false, 12200);

	/* START first, then MENU */
	zychord_key(&c, false, true, 20000);
	zychord_key(&c, true, true, 20300);
	CHECK(!zychord_due(&c, 21200), "the hold counts from both down");
	CHECK(zychord_due(&c, 21300), "START then MENU fires");
	zychord_key(&c, true, false, 21400);
	zychord_key(&c, false, false, 21500);

	/* A quick press of both is a game's, not the way out */
	zychord_key(&c, true, true, 30000);
	zychord_key(&c, false, true, 30000);
	zychord_key(&c, false, false, 30400);
	CHECK(!zychord_due(&c, 32000), "a tap of both does nothing");
	zychord_key(&c, true, false, 30500);

	if (fails) return 1;
	printf("zyhome: chord ok\n");
	return 0;
}
