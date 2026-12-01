/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the TrimUI Brick's charge limit: axp2202_limit_hold,
 * axp2202_limit_let_go and axp2202_limit_check, with
 * AXP2202_CHARGE_LIMIT_GAP and AXP2202_IIN_HOLD, taken out of the kernel
 * patch as they stand (linux/patches/0047-AXP2202-a-charge-limit.patch) into
 * brick-rule.c, and run here against a PMIC of registers. plastron's
 * `make charge-limit-check` builds it with the Pixel 2's; no Docker, no
 * kernel, no device. Every check states the rule it holds, so a failure
 * says which one broke.
 */
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

/* The registers the rule reads and writes, as the kernel's axp2101.h has
 * them, and the driver's own numbers */
#define AXP2202_COMM_STAT0      0x00
#define AXP2202_IIN_LIM         0x17
#define AXP2202_GAUGE_SOC       0xa4
#define AXP2202_MASK_VBUS_STATE (1u << 5)
#define AXP2202_SOC_MAX         100
#define GENMASK(h, l)           (((~0u) << (l)) & (~0u >> (31 - (h))))
#define READ_ONCE(x)            (x)
#define pr_info(...)            ((void)0)

struct regmap { unsigned int reg[256]; int writes; };
struct mutex { int held; };
struct axp2202_state { int bat_stat; int bat_full; int bat_read; int usb_connect; };
struct axp2202_device_info {
	struct regmap *regmap;
	void *bat;
	struct axp2202_state stat;
	struct mutex limit_lock;
	int limit_end;
	int limit_start;
	bool limit_held;
	unsigned int iin_saved;
};

static int fails, checks, changes;

static int regmap_read(struct regmap *m, unsigned int reg, unsigned int *v)
{
	*v = m->reg[reg & 0xff];
	return 0;
}

static int regmap_update_bits(struct regmap *m, unsigned int reg, unsigned int mask, unsigned int v)
{
	m->reg[reg & 0xff] = (m->reg[reg & 0xff] & ~mask) | (v & mask);
	m->writes++;
	return 0;
}

static void mutex_lock(struct mutex *l)
{
	if (l->held) { fails++; printf("FAIL: limit_lock taken twice\n"); }
	l->held = 1;
}

static void mutex_unlock(struct mutex *l) { l->held = 0; }
static void power_supply_changed(void *ps) { (void)ps; changes++; }

#include "brick-rule.c"

#ifndef ZYPEROS_CHARGE_LIMIT_GAP
#error "ZyperOS's CHARGE_LIMIT_GAP (src/device/brick.c) was not found"
#endif

#define CHECK(cond, ...) do { \
	checks++; \
	if (!(cond)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } \
} while (0)

static struct regmap pmic;
static struct axp2202_device_info di;

/* A Brick on a charger whose input limit the PMIC set to `iin` (bits 5:0,
 * 100 mA plus 50 a step), its gauge at `soc`, a limit of `end` (start 2
 * under it, as the end's file sets it) */
static void brick(unsigned int iin, int soc, int end)
{
	memset(&pmic, 0, sizeof pmic);
	memset(&di, 0, sizeof di);
	di.regmap = &pmic;
	di.stat.bat_stat = 1;
	di.stat.bat_read = 1;
	di.limit_end = end;
	di.limit_start = end > AXP2202_CHARGE_LIMIT_GAP ? end - AXP2202_CHARGE_LIMIT_GAP : 0;
	pmic.reg[AXP2202_COMM_STAT0] = AXP2202_MASK_VBUS_STATE;
	pmic.reg[AXP2202_IIN_LIM] = iin;
	pmic.reg[AXP2202_GAUGE_SOC] = (unsigned int)soc;
	changes = 0;
}

static void at(int soc)
{
	pmic.reg[AXP2202_GAUGE_SOC] = (unsigned int)soc;
	axp2202_limit_check(&di);
}

static unsigned int iin(void) { return pmic.reg[AXP2202_IIN_LIM] & GENMASK(5, 0); }

int main(void)
{
	CHECK(AXP2202_CHARGE_LIMIT_GAP == ZYPEROS_CHARGE_LIMIT_GAP,
	      "the launcher writes the start the driver puts (%d and %d under the end)",
	      ZYPEROS_CHARGE_LIMIT_GAP, AXP2202_CHARGE_LIMIT_GAP);
	CHECK(AXP2202_IIN_HOLD == 0, "held, the input at its least, 100 mA");

	brick(38, 100, 100);
	at(100);
	CHECK(!di.limit_held && iin() == 38 && pmic.writes == 0, "no limit: never held, the input as the PMIC set it, nothing written");

	brick(38, 70, 80);
	for (int s = 70; s < 80; s++) at(s);
	CHECK(!di.limit_held && iin() == 38 && pmic.writes == 0, "under the limit: charging, nothing written");
	at(80);
	CHECK(di.limit_held && iin() == 0 && di.iin_saved == 38 && changes == 1,
	      "at the limit: held, the input at 100 mA, the cable's 2000 mA kept, the class told once");
	at(80);
	at(79);
	CHECK(di.limit_held && iin() == 0 && changes == 1 && pmic.writes == 1,
	      "held from the end down to the start, nothing written again");
	at(78);
	CHECK(!di.limit_held && iin() == 38 && changes == 2, "at the start: let go, the cable's limit back");
	at(79);
	CHECK(!di.limit_held && iin() == 38, "charging again up to the end");
	at(80);
	CHECK(di.limit_held && iin() == 0, "and held again at it: 78 to 80%% at 80%%");

	pmic.reg[AXP2202_COMM_STAT0] = 0;
	at(80);
	CHECK(!di.limit_held && iin() == 38, "the cable out: let go, the input as it was");
	pmic.reg[AXP2202_COMM_STAT0] = AXP2202_MASK_VBUS_STATE;
	pmic.reg[AXP2202_IIN_LIM] = 58;
	at(80);
	CHECK(di.limit_held && iin() == 0 && di.iin_saved == 58, "a 3 A cable at the limit: held, its 3000 mA kept");

	pmic.reg[AXP2202_IIN_LIM] = (pmic.reg[AXP2202_IIN_LIM] & ~GENMASK(5, 0)) | 8;
	at(79);
	CHECK(di.limit_held && iin() == 0 && di.iin_saved == 8,
	      "the PMIC set the input again while held (a Type-C attach): held still, its new limit kept");
	at(78);
	CHECK(!di.limit_held && iin() == 8, "and that limit back at the start");

	brick(38 | 0x80, 90, 80);
	at(90);
	CHECK(di.limit_held && iin() == 0 && (pmic.reg[AXP2202_IIN_LIM] & 0x80), "over the limit at once: held; the register's bit 7 left alone");
	at(85);
	CHECK(di.limit_held, "over the limit, falling: held until the start");
	di.limit_end = 100;
	axp2202_limit_check(&di);
	CHECK(!di.limit_held && iin() == 38 && (pmic.reg[AXP2202_IIN_LIM] & 0x80), "the limit taken away: let go at once");

	brick(38, 85, 80);
	di.stat.bat_read = 0;
	at(85);
	CHECK(!di.limit_held && pmic.writes == 0, "the gauge not read yet: nothing done");
	di.stat.bat_read = 1;
	at(85);
	CHECK(di.limit_held, "and held once it is");
	di.stat.bat_stat = 0;
	at(85);
	CHECK(!di.limit_held && iin() == 38, "no battery: let go");

	brick(38, 250, 80);
	at(250);
	CHECK(di.limit_held, "a gauge past 100 is 100: held");

	brick(38, 80, 80);
	at(80);
	di.limit_end = 100;
	di.limit_start = 98;
	axp2202_limit_let_go(&di);
	CHECK(!di.limit_held && iin() == 38, "at shutdown: let go, so a Brick that is off charges full");
	CHECK(!di.limit_lock.held, "the lock let go every time");

	printf("brick charge-limit-check: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
