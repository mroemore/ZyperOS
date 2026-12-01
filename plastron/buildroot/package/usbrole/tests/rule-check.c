/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * usbrole's rule (src/rule.h), replayed. The nine plugs of a Mac that
 * usbrole's data build traced on 2026-11-10, as the readings came: never host
 * unanswered. The quick swap of that day (the Mac's cable out, the TP-Link in
 * a second later) and a plug made during a game: asked about, and host on
 * the answer. Power Automatically: host after the settle. And never with
 * power in, a charger detection, a failed reading or a computer on the bus.
 */
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../src/rule.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

typedef struct { unsigned at; ur_sense in; } step;

#define S(p, v, c, k) { (p), (v), (c), (k) }

/* Readings from t0 to `end`, the rule asked at each change and every 50 ms
 * (usbrole asks at each event; asking more often must change nothing).
 * `grant_all`: the launcher says USB Accessory the moment it may be asked, as a
 * player who presses A at once would. Returns how many times it went host;
 * every decision held to the safety rule. */
static int run(const char *what, const step *st, int n, unsigned end, int grant_all,
               int auto_mode, unsigned *asked_at)
{
	ur_state s;
	unsigned now, again;
	int i = 0, role = UR_DEVICE, hosts = 0;

	memset(&s, 0, sizeof s);
	s.auto_mode = auto_mode;
	if (asked_at) *asked_at = 0;
	for (now = st[0].at; now <= end; now += 10) {
		const ur_sense *in;
		int was = role;

		while (i < n && st[i].at <= now) i++;
		in = &st[i - 1].in;
		role = ur_decide(&s, in, now, &again);
		if (s.can_ask && asked_at && !*asked_at) *asked_at = now;
		if (s.can_ask && grant_all) {
			ur_grant(&s, s.plug);
			role = ur_decide(&s, in, now, &again);
		}
		if (role == UR_HOST && was == UR_DEVICE) {
			hosts++;
			CHECK(in->pin == 1 && in->vbus == 0 && !in->charger && !in->computer,
			      "%s: host at %u with pin %d power %d detection %d computer %d",
			      what, now, in->pin, in->vbus, in->charger, in->computer);
			CHECK(s.granted == s.plug, "%s: host at %u without an answer for plug %u", what, now, s.plug);
		}
	}
	return hosts;
}

/* The data build's trace, 2026-11-10 (times in ms of uptime): the Mac on
 * the cable from boot; then Tarik's plugs in the order he made them. The
 * port is never host and the launcher would ask about one plug only, the
 * seventh, where the Mac's port sat on the sink side after the cable had
 * been out for half a minute. */
static const step MAC[] = {
	{ 1115,     S(0, 1, 0, 0) },        /* booted with the Mac giving power */
	{ 2330,     S(0, 1, 1, 0) },        /* SDP */
	{ 31920225, S(0, 0, 1, 0) },        /* out */
	{ 31921330, S(0, 0, 0, 0) },
	{ 31945071, S(0, 1, 0, 0) },        /* plug 1, side A: power at once */
	{ 31945166, S(0, 1, 1, 0) },        /* CDP */
	{ 31955720, S(0, 0, 1, 0) },        /* out */
	{ 31955887, S(0, 0, 0, 0) },
	{ 31962090, S(0, 1, 0, 0) },        /* plug 2, side B */
	{ 31962179, S(0, 1, 1, 0) },
	{ 31969184, S(0, 0, 1, 0) },        /* out */
	{ 31970608, S(0, 0, 0, 0) },
	{ 31971407, S(1, 0, 0, 0) },        /* plug 3, side A: the Mac waits, 16.1 s */
	{ 31987526, S(0, 0, 0, 0) },        /* out */
	{ 31989092, S(1, 0, 0, 0) },        /* plug 4, side A: waits, 10.3 s */
	{ 31999346, S(0, 0, 0, 0) },        /* out */
	{ 32001438, S(0, 1, 0, 0) },        /* plug 5, side A: power */
	{ 32001732, S(0, 1, 1, 0) },
	{ 32010984, S(0, 0, 1, 0) },        /* out */
	{ 32012421, S(0, 0, 0, 0) },
	{ 32013342, S(0, 1, 0, 0) },        /* plug 6, side B: power */
	{ 32013436, S(0, 1, 1, 0) },
	{ 32026789, S(0, 0, 1, 0) },        /* out */
	{ 32028420, S(0, 0, 0, 0) },
	{ 32055817, S(1, 0, 0, 0) },        /* plug 7, back in: the Mac waits */
	{ 32107539, S(0, 0, 0, 0) },        /* it turns to the source side by itself */
	{ 32109030, S(0, 1, 0, 0) },
	{ 32109892, S(0, 1, 1, 0) },        /* CDP: the link */
};

static void mac_replugs(void)
{
	int n = (int)(sizeof MAC / sizeof MAC[0]);
	unsigned asked;

	/* Nobody answers: never host. Every plug where the Mac waited may be
	 * asked about, the first at plug 3, once its detection had cleared:
	 * no plug inherits the last one's power (2026-11-10) */
	CHECK(!run("the Mac, nobody answers", MAC, n, 32115000, 0, 0, &asked), "the Mac's plugs: host");
	CHECK(asked >= 31971407 && asked < 31971407 + 20, "the Mac's plugs: first asked at %u, not plug 3", asked);
	/* Answered at every chance: host only under the safety rule (run holds
	 * every one), never while the Mac gives power */
	run("the Mac, answered at every chance", MAC, n, 32115000, 1, 0, NULL);
}

/* 2026-11-10, in Crazy Taxi 2: the Mac cable out, the TP-Link in a second
 * later, while the detection (CDP) still lingered. Not asked about while it
 * lingers; asked once it clears; host on the answer */
static void quick_swap(void)
{
	static const step st[] = {
		{ 0,     S(0, 1, 1, 0) },        /* the Mac giving power, CDP */
		{ 20000, S(0, 0, 1, 0) },        /* out: power gone, CDP lingers */
		{ 21000, S(1, 0, 1, 0) },        /* the adapter in */
		{ 21500, S(1, 0, 0, 0) },        /* the detection clears */
	};
	unsigned asked;

	CHECK(!run("the swap, nobody answers", st, 4, 60000, 0, 0, &asked), "the swap went host unasked");
	CHECK(asked == 21500, "the swap: asked at %u, not when the detection cleared", asked);
	CHECK(run("the swap, USB Accessory", st, 4, 60000, 1, 0, NULL) == 1, "the swap: not host on the answer");
}

/* An adapter plugged in during a game: it waits, unpowered, for as long as
 * the game lasts, and is powered on the answer the shelf gets after it */
static void plugged_in_a_game(void)
{
	static const step st[] = { { 0, S(0, 0, 0, 0) }, { 40000, S(1, 0, 0, 0) } };
	ur_state s;
	unsigned again, t;
	int i = 0;

	memset(&s, 0, sizeof s);
	for (t = 0; t <= 100000; t += 10) {
		while (i < 2 && st[i].at <= t) i++;
		CHECK(ur_decide(&s, &st[i - 1].in, t, &again) == UR_DEVICE, "the game's plug went host unasked at %u", t);
	}
	CHECK(s.can_ask && ur_grant(&s, s.plug), "the game's plug, back on the shelf: refused");
	CHECK(ur_decide(&s, &st[1].in, 100010, &again) == UR_HOST, "the game's plug: not host on the answer");
}

/* USB Accessory by mistake on the Mac's waiting plug: the Mac shows up on
 * the bus and the port goes back to device for the rest of the plug */
static void mac_power_it_by_mistake(void)
{
	static const step st[] = {
		{ 0,     S(0, 0, 0, 0) },
		{ 40000, S(1, 0, 0, 0) },        /* the Mac waits */
		{ 42500, S(1, 0, 0, 1) },        /* fed: "Product: Mac" on the bus */
		{ 42600, S(1, 0, 0, 0) },
		{ 60000, S(0, 0, 0, 0) },
		{ 61500, S(0, 1, 1, 0) },        /* it gives power: the link */
	};
	ur_state s;
	unsigned again, t;
	int i = 0, role, hosts = 0, was = UR_DEVICE;

	memset(&s, 0, sizeof s);
	for (t = 0; t <= 70000; t += 10) {
		while (i < 6 && st[i].at <= t) i++;
		if (t == 41000) CHECK(ur_grant(&s, s.plug), "USB Accessory on the Mac's plug was refused");
		role = ur_decide(&s, &st[i - 1].in, t, &again);
		if (t > 42600 && t < 60000) CHECK(!ur_grant(&s, s.plug), "the Mac's plug granted again at %u", t);
		if (role == UR_HOST && was == UR_DEVICE) hosts++;
		if (t >= 42500) CHECK(role == UR_DEVICE, "the Mac on the bus: host at %u", t);
		was = role;
	}
	CHECK(hosts == 1, "USB Accessory by mistake: host %d times", hosts);
}

/* A USB-C DAC a minute after boot: asked about after the grace, host the
 * moment USB Accessory comes for its plug, and back to device when it goes */
static void dac(void)
{
	static const step st[] = {
		{ 0,     S(0, 0, 0, 0) },
		{ 60000, S(1, 0, 0, 0) },
		{ 90000, S(0, 0, 0, 0) },       /* out */
		{ 91000, S(1, 0, 0, 0) },       /* in again, a second later */
	};
	ur_state s;
	unsigned again, t, first = 0;
	int i = 0, role;

	memset(&s, 0, sizeof s);
	for (t = 0; t <= 95000; t += 10) {
		while (i < 4 && st[i].at <= t) i++;
		role = ur_decide(&s, &st[i - 1].in, t, &again);
		if (t == 59990) CHECK(!ur_grant(&s, 1), "an answer before anything wanted power was kept");
		if (t == 60000) {
			first = s.plug;
			CHECK(s.can_ask, "the DAC: not asked about");
			CHECK(role == UR_DEVICE, "the DAC: host before the answer");
			CHECK(!ur_grant(&s, first + 1), "an answer for another plug was kept");
			CHECK(ur_grant(&s, first), "the answer for the DAC's plug was refused");
		}
		if (t == 60010) CHECK(role == UR_HOST, "the DAC: not host after the answer");
		if (t > 60010 && t < 90000) CHECK(role == UR_HOST, "the DAC: host ended at %u", t);
		if (t >= 90000) CHECK(role == UR_DEVICE, "the DAC out, or in again unasked: host at %u", t);
		if (t == 91000) {
			CHECK(s.plug == first + 1, "in again: the same plug number");
			CHECK(s.can_ask, "in again a second later: not asked about");
		}
	}
}

/* At boot: not asked about in the grace */
static void dac_at_boot(void)
{
	static const step st[] = { { 1000, S(1, 0, 0, 0) } };
	unsigned asked;

	CHECK(!run("DAC at boot", st, 1, 1000 + UR_GRACE_MS + 5000, 0, 0, &asked), "DAC at boot: host unasked");
	CHECK(asked == 1000 + UR_GRACE_MS, "DAC at boot: asked at %u", asked);
	CHECK(run("DAC at boot, answered", st, 1, 1000 + UR_GRACE_MS + 5000, 1, 0, NULL) == 1,
	      "DAC at boot: not host after the answer");
}

/* Power Automatically: a DAC is host after its settle with no answer; the
 * Mac waiting is too, shows up on the bus, and goes back to device for the
 * rest of its plug; a charger and failed readings never */
static void automatic(void)
{
	static const step dac_st[] = { { 0, S(0, 0, 0, 0) }, { 10000, S(1, 0, 0, 0) } };
	static const step mac_st[] = {
		{ 0,     S(0, 0, 0, 0) },
		{ 10000, S(1, 0, 0, 0) },                          /* the Mac waits */
		{ 10000 + UR_SETTLE_MS + 1900, S(1, 0, 0, 1) },    /* fed, on the bus */
		{ 10000 + UR_SETTLE_MS + 2000, S(1, 0, 0, 0) },    /* still waiting */
	};
	static const step charger[] = { { 0, S(0, 1, 1, 0) }, { 5000, S(1, 1, 1, 0) } };
	static const step no_power_reading[] = { { 0, S(1, -1, 0, 0) } };
	unsigned asked;
	int h;

	/* The settle: device until it has passed, host the moment it has */
	{
		ur_state a;
		unsigned again;
		ur_sense none = S(0, 0, 0, 0), want = S(1, 0, 0, 0);

		memset(&a, 0, sizeof a);
		a.auto_mode = 1;
		ur_decide(&a, &none, 0, &again);
		CHECK(ur_decide(&a, &want, 10000, &again) == UR_DEVICE && again == UR_SETTLE_MS,
		      "auto: host before the settle, or no time to look again (%u)", again);
		CHECK(ur_decide(&a, &want, 10000 + UR_SETTLE_MS - 1, &again) == UR_DEVICE, "auto: host 1 ms early");
		CHECK(ur_decide(&a, &want, 10000 + UR_SETTLE_MS, &again) == UR_HOST, "auto: not host after the settle");
	}
	h = run("auto, a DAC", dac_st, 2, 30000, 0, 1, &asked);
	CHECK(h == 1, "auto: the DAC host %d times", h);
	h = run("auto, the Mac", mac_st, 4, 60000, 0, 1, NULL);
	CHECK(h == 1, "auto: the Mac fed %d times in one plug", h);
	CHECK(!run("auto, a charger", charger, 2, 30000, 0, 1, NULL), "auto: a charger went host");
	CHECK(!run("auto, no power reading", no_power_reading, 1, 30000, 0, 1, NULL), "auto: a failed reading went host");
}

/* The Mac fed by mistake shows up on the bus; the cable out, a DAC in: the
 * DAC's plug knows nothing of the Mac's, and is asked about */
static void computer_then_dac(void)
{
	ur_state s;
	unsigned again;
	ur_sense want = S(1, 0, 0, 0), mac = S(1, 0, 0, 1), none = S(0, 0, 0, 0);

	memset(&s, 0, sizeof s);
	ur_decide(&s, &none, 0, &again);
	ur_decide(&s, &want, 10000, &again);
	CHECK(ur_grant(&s, s.plug), "the first plug refused");
	CHECK(ur_decide(&s, &want, 10010, &again) == UR_HOST, "the first plug not host");
	CHECK(ur_decide(&s, &mac, 12000, &again) == UR_DEVICE, "the Mac on the bus stayed host");
	CHECK(!s.can_ask, "the Mac's plug may still be asked about");
	ur_decide(&s, &none, 13000, &again);
	ur_decide(&s, &want, 13500, &again);
	CHECK(s.can_ask, "the DAC after the Mac: not asked about");
}

/* 2026-11-10 on the device, Automatic: the Mac on its sink side. Fed after
 * its settle, it shows up on the bus 1.9 s later; the port goes back to
 * device, the Mac's port drops with the power and comes back half a second
 * later as a new plug, and again, every 4.5 s until unplugged. A model of
 * that Mac, against the rule: fed at most once. And its plugs after that
 * are asked about, so an accessory swapped in is one press away; and once
 * the port has rested empty, Automatic is back. */
static void automatic_mac_loop(void)
{
	ur_state s;
	unsigned again, t, host_at = 0, gone_at = 0, asked = 0;
	int role = UR_DEVICE, hosts = 0, was = UR_DEVICE, pin = 0, seen = 0;
	ur_sense in;

	memset(&s, 0, sizeof s);
	s.auto_mode = 1;
	for (t = 0; t <= 120000; t += 10) {
		/* The Mac: plugged at 10 s, out at 100 s */
		if (t == 10000) pin = 1;
		if (role == UR_HOST && !host_at) host_at = t;
		if (role != UR_HOST) host_at = 0;
		seen = host_at && t - host_at >= 1900;
		/* Fed and then let go: its port drops for half a second */
		if (was == UR_HOST && role == UR_DEVICE && t < 100000) { pin = 0; gone_at = t; }
		if (gone_at && t - gone_at >= 500 && t < 100000) { pin = 1; gone_at = 0; }
		if (t == 100000) { pin = 0; gone_at = 0; }
		in = (ur_sense)S(pin, 0, 0, seen);
		was = role;
		role = ur_decide(&s, &in, t, &again);
		if (role == UR_HOST && was == UR_DEVICE) hosts++;
		if (t > 20000 && t < 100000 && s.can_ask && !asked) asked = t;
	}
	CHECK(hosts == 1, "Automatic and the Mac's dropping port: fed %d times", hosts);
	CHECK(asked, "the Mac's plug after the pause: not asked about");
	CHECK(!s.paused, "the pause outlived 20 s of an empty port");

	/* The pause: a quick swap to an adapter is asked about, granted with one
	 * press, and that answer ends the pause */
	{
		ur_sense want = S(1, 0, 0, 0), none = S(0, 0, 0, 0);

		memset(&s, 0, sizeof s);
		s.auto_mode = 1;
		ur_decide(&s, &none, 0, &again);
		ur_decide(&s, &want, 10000, &again);
		CHECK(ur_decide(&s, &want, 10000 + UR_SETTLE_MS, &again) == UR_HOST, "auto: not host");
		CHECK(ur_decide(&s, &(ur_sense)S(1, 0, 0, 1), 13900, &again) == UR_DEVICE, "the Mac seen: still host");
		CHECK(s.paused, "the Mac seen: Automatic not paused");
		ur_decide(&s, &none, 14000, &again);
		CHECK(again && again <= UR_REST_MS, "paused and empty: no time to look again (%u)", again);
		ur_decide(&s, &want, 15000, &again);        /* the adapter, a second later */
		CHECK(ur_decide(&s, &want, 15000 + UR_SETTLE_MS + 10, &again) == UR_DEVICE,
		      "paused: the next plug powered with no answer");
		CHECK(s.can_ask && ur_grant(&s, s.plug), "paused: the next plug not asked about");
		CHECK(ur_decide(&s, &want, 17100, &again) == UR_HOST, "paused: not host on the answer");
		CHECK(!s.paused, "the answer did not end the pause");
		/* An empty port 2.9 s keeps the pause, 3 s ends it */
		memset(&s, 0, sizeof s);
		s.auto_mode = 1;
		s.paused = 1;
		ur_decide(&s, &none, 10000, &again);
		ur_decide(&s, &none, 10000 + UR_REST_MS - 10, &again);
		CHECK(s.paused, "the pause ended before the port rested");
		ur_decide(&s, &want, 10000 + UR_REST_MS - 5, &again);
		ur_decide(&s, &none, 10000 + UR_REST_MS, &again);
		CHECK(s.paused, "a plug in the rest did not start it again");
		ur_decide(&s, &none, 10000 + 2 * UR_REST_MS, &again);
		CHECK(!s.paused, "a rested port kept the pause");
	}
}

/* Answered, then power comes in before the role changes: device */
static void power_after_grant(void)
{
	ur_state s;
	unsigned again;
	ur_sense dac = S(1, 0, 0, 0), powered = S(1, 1, 0, 0);

	memset(&s, 0, sizeof s);
	ur_decide(&s, &dac, 0, &again);
	ur_decide(&s, &dac, UR_GRACE_MS, &again);
	CHECK(ur_grant(&s, s.plug), "the answer refused");
	CHECK(ur_decide(&s, &powered, UR_GRACE_MS + 10, &again) == UR_DEVICE, "host with power in");
	CHECK(ur_decide(&s, &dac, UR_GRACE_MS + 20, &again) == UR_DEVICE,
	      "a plug went host on an answer from before the power came");
}

/* A computer or a charger, and failed readings, answered at every chance:
 * never host */
static void never(void)
{
	static const step computer[] = {
		{ 0,    S(0, 1, 0, 0) }, { 100, S(1, 1, 0, 0) }, { 300, S(1, 1, 1, 0) },
		{ 4000, S(1, 1, 1, 0) }, { 4300, S(0, 1, 1, 0) },
	};
	static const step no_power_reading[] = { { 0, S(1, -1, 0, 0) } };
	static const step no_pin_reading[] = { { 0, S(-1, 0, 0, 0) } };

	CHECK(!run("computer", computer, 5, 30000, 1, 0, NULL), "a computer went host");
	CHECK(!run("no power reading", no_power_reading, 1, 30000, 1, 0, NULL), "a failed power reading went host");
	CHECK(!run("no pin reading", no_pin_reading, 1, 30000, 1, 0, NULL), "a failed pin reading went host");
}

/* /etc/default/usbrole's one role for good, and the facts' lines (rule.c) */
static void fixed_and_facts(void)
{
	char text[4096], out[400];
	FILE *f;
	size_t got;

	CHECK(!ur_fixed_role(""), "no file's text is no role");
	CHECK(!ur_fixed_role("# ROLE=host in a comment\n"), "a comment is no role");
	CHECK(!ur_fixed_role("ROLE=hosted\n"), "ROLE=hosted is no role");
	CHECK(ur_fixed_role("# why\nROLE=device\n") && !strcmp(ur_fixed_role("# why\nROLE=device\n"), "device"),
	      "ROLE=device after a comment");
	CHECK(ur_fixed_role("ROLE=host") && !strcmp(ur_fixed_role("ROLE=host"), "host"), "ROLE=host at the end");
	/* The R36S's own: a host for good, as ArkOS has it (a Wi-Fi adapter, a
	 * pad, a drive at once), a device only while File Transfer holds it */
	f = fopen("plastron/buildroot/board/r36s/rootfs-overlay/etc/default/usbrole", "r");
	CHECK(f != NULL, "the R36S's /etc/default/usbrole is there (run from the repository's top)");
	if (f) {
		got = fread(text, 1, sizeof text - 1, f);
		fclose(f);
		text[got] = '\0';
		CHECK(ur_fixed_role(text) && !strcmp(ur_fixed_role(text), "host"), "the R36S's port is a host for good");
		CHECK(got < sizeof text - 1, "the R36S's file fits usbrole's room for it");
		CHECK(ur_default(text, "FACTS_REGULATORS", out, sizeof out) && !strcmp(out, "vcc_host usb_midu otg_switch"),
		      "the R36S's facts name its port's regulators: '%s'", out);
		CHECK(ur_default(text, "FACTS_PX30_USB2PHY", out, sizeof out) && !strcmp(out, "0xff2c0000"),
		      "the R36S's facts name its USB2 PHY's GRF: '%s'", out);
	}
	ur_uevent_line("POWER_SUPPLY_NAME=rk817-charger\nPOWER_SUPPLY_TYPE=USB\nPOWER_SUPPLY_ONLINE=1\n"
	               "POWER_SUPPLY_VOLTAGE_NOW=5012000\nPOWER_SUPPLY_USB_TYPE=[SDP] DCP\n", out, sizeof out);
	CHECK(!strcmp(out, "NAME=rk817-charger TYPE=USB ONLINE=1 USB_TYPE=[SDP] DCP"),
	      "a charger's uevent one line, its moving voltage left out: '%s'", out);
	ur_uevent_line("POWER_SUPPLY_STATUS=Charging\nPOWER_SUPPLY_CAPACITY=63\nPOWER_SUPPLY_TEMP=250\n"
	               "POWER_SUPPLY_CURRENT_NOW=-120000\nPOWER_SUPPLY_CHARGE_FULL=3380000\n", out, sizeof out);
	CHECK(!strcmp(out, "STATUS=Charging"), "a battery's line its status alone: '%s'", out);
	ur_uevent_line("POWER_SUPPLY_NAME=abcdefghijklmnopqrstuvwxyz\n", out, 10);
	CHECK(strlen(out) == 9 && !strncmp(out, "NAME=abcd", 9), "cut to its room, ended: '%s'", out);
	ur_uevent_line("", out, sizeof out);
	CHECK(out[0] == '\0', "nothing is an empty line");
}

/* The R36S's controller as test.3 logged it (2026-11-28): the driver's
 * override holding the B session, the device role forced, the pull-up on,
 * suspended with D+ high; and the same registers a second later with the
 * mode mismatch a debugfs read of HPRT0 raises, and a frame number moved,
 * the same line. VUSB in words. */
static void r36s_facts(void)
{
	static const char *const t3 =
		"GOTGCTL = 0x000980dc\nGOTGINT = 0x00000000\nGUSBCFG = 0x4000140f\n"
		"GINTSTS = 0x04008020\nDCTL = 0x00000000\nDSTS = 0x00400003\nHPRT0 = 0x00000400\n";
	static const char *const t3b =
		"GOTGCTL = 0x000980dc\nGUSBCFG = 0x4000140f\nGINTSTS = 0x04008022\n"
		"DCTL = 0x00000000\nDSTS = 0x0047f103\nHPRT0 = 0x00000400\n";
	char a[700], b[700];

	ur_dwc2_line(t3, a, sizeof a);
	CHECK(!strcmp(a, "device mode; B session 1 (the driver's override, 1), A session 0, ID B; "
	                 "forced device; pull-up on; device side suspended 1, speed full, lines D+ 1 D- 0; "
	                 "host port power 0, connected 0, enabled 0, lines D+ 1 D- 0"),
	      "test.3's registers in words: '%s'", a);
	ur_dwc2_line(t3b, b, sizeof b);
	CHECK(!strcmp(a, b), "a mode mismatch and a frame number are no change: '%s' / '%s'", a, b);
	ur_dwc2_line("GOTGCTL = 0x000c0000\nGINTSTS = 0x00000001\nGUSBCFG = 0x2000140f\n"
	             "DCTL = 0x00000002\nHPRT0 = 0x00001005\n", a, sizeof a);
	CHECK(!strcmp(a, "host mode; B session 1, A session 1, ID A; forced host; pull-up off; "
	                 "host port power 1, connected 1, enabled 1, lines D+ 0 D- 0"),
	      "a host with a device on its port, no override: '%s'", a);
	ur_dwc2_line("", a, sizeof a);
	CHECK(!strcmp(a, "-"), "no registers: '%s'", a);
	ur_dwc2_line(t3, a, 20);
	CHECK(strlen(a) == 19, "cut to its room, ended: '%s'", a);
	CHECK(!strcmp(ur_vbus_words(0), "0 V") && !strcmp(ur_vbus_words(20000), "0 V") &&
	      !strcmp(ur_vbus_words(3000000), "some, under 4 V") &&
	      !strcmp(ur_vbus_words(5007000), "5 V") && !strcmp(ur_vbus_words(-1), "-"),
	      "VUSB in words");
}

/* A port that is a host for good (ROLE=host) and the launcher's hold
 * (/run/usbrole/device): a device only while File Transfer holds it, and
 * after while a computer's session is on the cable; a host again when it
 * ends, and when the launcher that held it is gone (its request's process
 * dead: usbrole drops the request, so asked is 0, the restart path). The
 * 5 V off before the device role is the controller driver's own order on
 * the role write (dwc2_conn_id_status_change); usbrole writes the role and
 * nothing else. */
static void host_for_good(void)
{
	const char *why = NULL;

	/* boot and normal use: host, whatever the gadget controller says */
	CHECK(!strcmp(ur_fixed_want("host", 0, "host", "not attached", &why), "host") && why,
	      "the boot's port a host");
	CHECK(!strcmp(ur_fixed_want("host", 0, "host", "configured", NULL), "host"),
	      "a host with no hold stays a host, even with a stale controller state");
	/* File Transfer opens: held, a device; the computer takes the gadget */
	CHECK(!strcmp(ur_fixed_want("host", 1, "host", "not attached", NULL), "device"),
	      "File Transfer's hold made no device");
	CHECK(!strcmp(ur_fixed_want("host", 1, "device", "configured", NULL), "device"),
	      "a held port with a computer left device");
	/* File Transfer closes with the computer's cable in: a device until the
	 * session ends, so the port never feeds the computer's own 5 V */
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "configured", &why), "device") &&
	      strstr(why, "session"), "let go with a computer on the cable: host at once");
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "addressed", NULL), "device") &&
	      !strcmp(ur_fixed_want("host", 0, "device", "default", NULL), "device"),
	      "a computer's reset or address after the hold: host at once");
	/* the cable out (the bus idle) or nothing came: host again */
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "suspended", NULL), "host"),
	      "the cable out, still a device");
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "not attached", NULL), "host"),
	      "nobody came, still a device");
	CHECK(!strcmp(ur_fixed_want("host", 0, "device", "", NULL), "host"),
	      "an unreadable controller, still a device");
	/* ROLE=device stays a device, held or not */
	CHECK(!strcmp(ur_fixed_want("device", 0, "device", "not attached", NULL), "device") &&
	      !strcmp(ur_fixed_want("device", 1, "host", "configured", NULL), "device"),
	      "ROLE=device moved");
	/* the request's text: the process id, or none */
	CHECK(ur_request_pid("145\n") == 145 && ur_request_pid("145") == 145, "a process id not read");
	CHECK(!ur_request_pid("") && !ur_request_pid("abc") && !ur_request_pid("-3\n") &&
	      !ur_request_pid("12x") && !ur_request_pid(NULL), "a junk request read as a process id");
	/* the restart path: a request whose launcher lives holds the port; one
	 * whose launcher is gone (a crash, a restart) does not, so the port is
	 * a host again */
	{
		char text[32];
		pid_t child = fork();

		snprintf(text, sizeof text, "%ld\n", (long)getpid());
		CHECK(ur_request_held(text), "a living launcher's hold not held");
		if (child == 0) _exit(0);
		if (child > 0) {
			waitpid(child, NULL, 0);
			snprintf(text, sizeof text, "%ld\n", (long)child);
			CHECK(!ur_request_held(text), "a gone launcher's hold still held");
			CHECK(!strcmp(ur_fixed_want("host", ur_request_held(text), "device", "suspended", NULL), "host"),
			      "after a crash the port did not come back to host");
		}
		CHECK(!ur_request_held("junk"), "a junk request held the port");
	}
}

/* The R36S's diagnostics for test.6 (its etc/default/usbrole names them):
 * the regulators the OTG port's 5 V comes through, and its PHY's OTG port as
 * the PHY's registers say it, which no driver reads while the device tree
 * leaves that port disabled */
static void diag_facts(void)
{
	const char *def = "# a comment\nROLE=host\nFACTS_REGULATORS=\"otg_switch usb_midu\"\n"
	                  "FACTS_PX30_USB2PHY=0xff2c0000\nEMPTY=\n";
	char v[64], a[300];

	CHECK(ur_default(def, "FACTS_REGULATORS", v, sizeof v) && !strcmp(v, "otg_switch usb_midu"),
	      "a quoted value: '%s'", v);
	CHECK(ur_default(def, "FACTS_PX30_USB2PHY", v, sizeof v) && !strcmp(v, "0xff2c0000"),
	      "a plain value: '%s'", v);
	CHECK(!ur_default(def, "EMPTY", v, sizeof v) && !v[0], "an empty value is none");
	CHECK(!ur_default(def, "FACTS", v, sizeof v) && !ur_default(def, "ROLE=host", v, sizeof v),
	      "a key's start or a whole line is no key");
	CHECK(ur_default("K='x y'", "K", v, sizeof v) && !strcmp(v, "x y"), "single quotes: '%s'", v);
	CHECK(ur_default(def, "FACTS_REGULATORS", v, 6) && !strcmp(v, "otg_s"), "cut to its room: '%s'", v);

	ur_regulator_line("enabled", "5000000", "1", a, sizeof a);
	CHECK(!strcmp(a, "enabled, 5000000 uV, 1 user"), "a regulator in words: '%s'", a);
	ur_regulator_line("disabled", NULL, "0", a, sizeof a);
	CHECK(!strcmp(a, "disabled, 0 users"), "a switch, no voltage: '%s'", a);
	ur_regulator_line(NULL, NULL, NULL, a, sizeof a);
	CHECK(!strcmp(a, "-"), "nothing read: '%s'", a);

	ur_usb2phy_line(0x240, 0, a, sizeof a);
	CHECK(!strcmp(a, "ID high (B), B-valid 1, A-valid 0, lines D+ 0 D- 0 (status 0x00000240); "
	                 "control 0x0000 (the controller's own)"), "a B device with 5 V on: '%s'", a);
	ur_usb2phy_line(0x410, 0xffff01d1, a, sizeof a);
	CHECK(!strcmp(a, "ID grounded (A), B-valid 0, A-valid 1, lines D+ 1 D- 0 (status 0x00000410); "
	                 "control 0x01d1 (suspended by the PHY's driver)"), "an A device, suspended: '%s'", a);
	ur_usb2phy_line(-1, 0x12, a, sizeof a);
	CHECK(!strcmp(a, "status unread; control 0x0012"), "unread status, other control: '%s'", a);
	ur_usb2phy_line(0x240, -1, a, 20);
	CHECK(strlen(a) == 19, "cut to its room, ended: '%s'", a);
}

int main(void)
{
	fixed_and_facts();
	host_for_good();
	r36s_facts();
	diag_facts();
	mac_replugs();
	quick_swap();
	plugged_in_a_game();
	mac_power_it_by_mistake();
	dac();
	dac_at_boot();
	automatic();
	computer_then_dac();
	automatic_mac_loop();
	power_after_grant();
	never();
	if (fails) {
		fprintf(stderr, "usbrole rule-check: %d failed\n", fails);
		return 1;
	}
	printf("usbrole rule-check: the Mac's plugs of 2026-11-10 never host unanswered; the quick swap and a "
	       "game's plug asked and powered on the answer; Power Automatically after its settle, fed to the Mac's dropping port at most once; never with "
	       "power in, a detection, a failed reading or a computer on the bus; a port that is a host for good a device only while the launcher holds it or a computer's session lasts, and a host again when its launcher is gone; the facts one line each, the R36S's regulators and PHY in words\n");
	return 0;
}
