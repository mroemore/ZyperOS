/* SPDX-License-Identifier: GPL-3.0-only */
/* A port that is a USB host by default, held for a computer by File Transfer
 * (src/usbport.h): the whole switch, the launcher's side and usbrole's.
 *
 *     make check-usbhold
 *
 * The launcher's code is the real one (src/usblink.c, src/usbport.c,
 * src/udcpeer.c), and so is usbrole's rule (package/usbrole/src/rule.c:
 * ur_fixed_want, ur_request_held). Played here: usbrole's loop (a child
 * process that reads the hold and the gadget controller's state and writes
 * the role, as usbrole.c's follow_pin does with ROLE=host), the kernel's role
 * switch, the gadget's link (asked for and done later, as gadget.h's is) and
 * the computer. The kernel's order is dwc2's (drivers/usb/dwc2/hcd.c,
 * dwc2_conn_id_status_change): to device, its vbus-supply let go first, then
 * the device mode; to host, the host mode and then its vbus-supply on
 * (_dwc2_hcd_start). What makes that order the R36S's is checked from the
 * repository: the R36S's tree gives the controller its 5 V as vbus-supply
 * (vcc_host, the OTG port's own switch on GPIO0_B7), that regulator is not
 * always on, no PWM takes its pin back, and no kernel patch touches
 * dwc2 but the one that keeps its vbus-supply's enable and disable paired
 * (2-rk3326-010-dwc2-track-vbus-supply-state.patch).
 *
 * What must hold, each from the events' order in one log both sides write:
 *   - boot and normal use: a host, its 5 V on, no question at a plug and no
 *     link bound;
 *   - File Transfer opens: 5 V off, then the device role, then the link;
 *   - it closes with the computer still on the cable: the link off, then the
 *     hold, and the port a device until the link is off, then a host and its
 *     5 V on;
 *   - a crash with no computer: a host again at once; a crash with the
 *     computer's session on: a device until the next launcher's start lets
 *     the link go, then a host;
 *   - a hold whose launcher lives survives usbrole's own restart.
 */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../src/usblink.h"
#include "../src/usbpeer.h"
#include "../src/usbport.h"
#include "../plastron/buildroot/package/usbrole/src/rule.h"

static int failures;

#define CHECK(cond, ...)                                                      \
	do {                                                                      \
		if (!(cond)) {                                                        \
			printf("  FAIL: ");                                               \
			printf(__VA_ARGS__);                                              \
			printf("\n        at %s:%d: %s\n", __FILE__, __LINE__, #cond);    \
			failures++;                                                       \
		}                                                                     \
	} while (0)

static char g_dir[64], g_run[128], g_roles[128], g_role[160], g_udcs[128], g_state[160],
            g_bus[128], g_vbus[128], g_bound[128], g_log[128], g_hold[160];

/* ---- files ------------------------------------------------------------- */

static void put(const char *path, const char *text)
{
	char tmp[200];
	FILE *f;

	snprintf(tmp, sizeof tmp, "%s.w%ld", path, (long)getpid());
	if (!(f = fopen(tmp, "w"))) return;
	fputs(text, f);
	fclose(f);
	rename(tmp, path);
}

static void get(const char *path, char *out, size_t n)
{
	FILE *f = fopen(path, "r");

	out[0] = '\0';
	if (f) {
		if (!fgets(out, (int)n, f)) out[0] = '\0';
		fclose(f);
	}
	out[strcspn(out, "\n")] = '\0';
}

/* One event a line, in the order they happen, from either process */
static void say(const char *what)
{
	char line[96];
	int fd = open(g_log, O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0600);
	int n = snprintf(line, sizeof line, "%s\n", what);

	if (fd >= 0) {
		if (write(fd, line, (size_t)n) != n) { /* the check reads what came */ }
		close(fd);
	}
}

/* Where an event first comes in the log after line `from`, -1 never */
static int at(const char *what, int from)
{
	char line[96];
	int n = 0, found = -1;
	FILE *f = fopen(g_log, "r");

	while (f && found < 0 && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\n")] = '\0';
		if (n >= from && !strcmp(line, what)) found = n;
		n++;
	}
	if (f) fclose(f);
	return found;
}

static int log_end(void)
{
	char line[96];
	int n = 0;
	FILE *f = fopen(g_log, "r");

	while (f && fgets(line, sizeof line, f)) n++;
	if (f) fclose(f);
	return n;
}

static void ms(unsigned n) { usleep(n * 1000u); }

/* ---- the kernel's role switch, in dwc2's order -------------------------- */

static void kernel_role(const char *want)
{
	if (!strcmp(want, "device")) {
		put(g_vbus, "off\n");        /* dwc2_vbus_supply_exit */
		say("5V off");
		put(g_role, "device\n");     /* then the device mode */
		say("role device");
	} else {
		put(g_role, "host\n");       /* the host mode */
		say("role host");
		put(g_vbus, "on\n");         /* _dwc2_hcd_start: dwc2_vbus_supply_init */
		say("5V on");
	}
}

/* ---- usbrole's loop with ROLE=host (usbrole.c, follow_pin) ------------- */

static pid_t usbrole_start(void)
{
	pid_t pid = fork();

	if (pid != 0) return pid;
	for (int i = 0; i < 4000; i++) {         /* 20 s at most */
		char hold[32], role[16], udc[32];

		get(g_hold, hold, sizeof hold);
		get(g_role, role, sizeof role);
		get(g_state, udc, sizeof udc);
		/* a hold whose launcher is gone holds nothing, and goes */
		int asked = hold[0] && ur_request_held(hold);
		if (hold[0] && !asked) unlink(g_hold);
		const char *want = ur_fixed_want("host", asked, role, udc, NULL);

		if (strcmp(role, want)) kernel_role(want);
		ms(5);
	}
	_exit(0);
}

static void usbrole_stop(pid_t pid)
{
	if (pid > 0) {
		kill(pid, SIGKILL);
		waitpid(pid, NULL, 0);
	}
}

/* ---- the platform, as the R36S's device file has it --------------------- */

static const usb_port k_port = { true, usbport_udc_peer, 0 };
const usb_port *plat_usb_port(void) { return &k_port; }

/* The gadget's link (gadget.h): asked for here, done at the next look, its
 * state a file so a launcher after a crash finds it */
static int g_want = -1;

static void link_pump(void)
{
	char b[8], role[16];

	if (g_want < 0) return;
	get(g_role, role, sizeof role);
	if (g_want == 1) {
		char line[64];

		put(g_bound, "1\n");
		snprintf(line, sizeof line, "bind (%s)", role);
		say(line);
	} else {
		get(g_bound, b, sizeof b);
		put(g_bound, "0\n");
		put(g_state, "not attached\n");  /* the gadget gone: no session */
		say("unbind");
	}
	g_want = -1;
}

usb_peer plat_usb_peer(void)
{
	link_pump();
	return usbport_peer();
}

bool plat_usb_link(int op)
{
	char b[8];

	get(g_bound, b, sizeof b);
	if (op < 0) return g_want >= 0 ? g_want == 1 : !strcmp(b, "1");
	g_want = op == 0 ? 0 : 1;
	if (op == 0) say("unbind asked");
	return op != 0;
}

int plat_usb_configured(void) { return -1; }

/* usblink's settings: a release image, no Developer Mode file */
int  db_get_int(db *d, const char *key, int fallback) { (void)d; (void)key; return fallback; }
bool db_set_int(db *d, const char *key, int val) { (void)d; (void)key; (void)val; return true; }

/* The computer on the cable takes a bound gadget on a device port */
static void computer_takes(void)
{
	char b[8], role[16];

	get(g_bound, b, sizeof b);
	get(g_role, role, sizeof role);
	if (!strcmp(b, "1") && !strcmp(role, "device")) put(g_state, "configured\n");
}

static bool role_is(const char *want, unsigned within_ms)
{
	char role[16];

	for (unsigned t = 0;; t += 5) {
		get(g_role, role, sizeof role);
		if (!strcmp(role, want)) return true;
		if (t >= within_ms) return false;
		ms(5);
	}
}

/* ---- the repository's facts that make dwc2's order the R36S's ----------- */

static char *slurp(const char *path)
{
	FILE *f = fopen(path, "r");
	char *s;
	long n;

	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	n = ftell(f);
	fseek(f, 0, SEEK_SET);
	s = calloc(1, (size_t)n + 1);
	if (s && fread(s, 1, (size_t)n, f) != (size_t)n) s[0] = '\0';
	fclose(f);
	return s;
}

static void board_facts(void)
{
	const char *dts = "plastron/buildroot/board/r36s/dts/rk3326-gameconsole-r36s-zyperos.dts";
	char *t = slurp(dts), *otg, *reg, *pwm, *end;

	CHECK(t != NULL, "%s is there (run from the repository's top)", dts);
	if (t) {
		/* ZyperOS's tree over ROCKNIX's: the controller's 5 V is the OTG
		 * port's own switch, not the RK817's otg_switch, which on the R36S
		 * drives its charger input on the DC side */
		otg = strstr(t, "&usb20_otg {");
		end = otg ? strstr(otg, "};") : NULL;
		CHECK(otg && end && strstr(otg, "vbus-supply = <&vcc_host>") &&
		      strstr(otg, "vbus-supply = <&vcc_host>") < end,
		      "the R36S's controller does not get the OTG port's 5 V as vbus-supply (vcc_host): "
		      "the role switch would not turn it off");
		pwm = strstr(t, "&pwm0 {");
		end = pwm ? strstr(pwm, "};") : NULL;
		CHECK(pwm && end && strstr(pwm, "status = \"disabled\"") &&
		      strstr(pwm, "status = \"disabled\"") < end,
		      "PWM0 is on: its probe would take GPIO0_B7 from vcc_host and the port's 5 V with it");
		reg = strstr(t, "vcc_host: regulator-vcc-host {");
		end = reg ? strstr(reg, "};") : NULL;
		CHECK(reg && end, "the R36S's vcc_host regulator not found");
		if (reg && end) {
			*end = '\0';
			CHECK(strstr(reg, "gpio = <&gpio0 RK_PB7 GPIO_ACTIVE_HIGH>") && strstr(reg, "enable-active-high"),
			      "vcc_host is not GPIO0_B7, active high");
			CHECK(!strstr(reg, "regulator-always-on") && !strstr(reg, "regulator-boot-on"),
			      "vcc_host is always on: the port's 5 V would stay on as a device");
		}
		free(t);
	}
	t = slurp("plastron/buildroot/board/r36s/rootfs-overlay/etc/default/usbrole");
	CHECK(t && ur_fixed_role(t) && !strcmp(ur_fixed_role(t), "host"), "the R36S's port is not ROLE=host");
	free(t);
	/* no kernel patch moves dwc2's order (its role switch, its vbus-supply)
	 * but the one that makes its vbus-supply's enable and disable pair up
	 * across role switches, so the disable is never skipped */
	CHECK(system("! grep -rl 'drivers/usb/dwc2/' plastron/buildroot/board/px2/patches/linux | "
	             "grep -v '/2-rk3326-010-dwc2-track-vbus-supply-state.patch$' | grep -q .") == 0,
	      "another kernel patch touches drivers/usb/dwc2: read again that the 5 V goes off before the device role");
}

/* ---- the walk ------------------------------------------------------------ */

int main(void)
{
	pid_t ur;
	int from, a, b, c;

	snprintf(g_dir, sizeof g_dir, "/tmp/usbhold-checkXXXXXX");
	if (!mkdtemp(g_dir)) { perror("mkdtemp"); return 1; }
	snprintf(g_run, sizeof g_run, "%s/run", g_dir);
	snprintf(g_hold, sizeof g_hold, "%s/device", g_run);
	snprintf(g_roles, sizeof g_roles, "%s/usb_role", g_dir);
	snprintf(g_role, sizeof g_role, "%s/sw/role", g_roles);
	snprintf(g_udcs, sizeof g_udcs, "%s/udc", g_dir);
	snprintf(g_state, sizeof g_state, "%s/ff300000.usb/state", g_udcs);
	snprintf(g_bus, sizeof g_bus, "%s/bus", g_dir);
	snprintf(g_vbus, sizeof g_vbus, "%s/vbus", g_dir);
	snprintf(g_bound, sizeof g_bound, "%s/bound", g_dir);
	snprintf(g_log, sizeof g_log, "%s/log", g_dir);
	mkdir(g_run, 0700);
	mkdir(g_roles, 0700);
	{
		char p[200];

		snprintf(p, sizeof p, "%s/sw", g_roles); mkdir(p, 0700);
		mkdir(g_udcs, 0700);
		snprintf(p, sizeof p, "%s/ff300000.usb", g_udcs); mkdir(p, 0700);
	}
	mkdir(g_bus, 0700);
	usbport_set_dirs(g_run, g_bus, g_roles, g_udcs);

	board_facts();

	/* the boot: the tree's role-switch-default-mode, a host, its 5 V on */
	put(g_role, "host\n");
	put(g_vbus, "on\n");
	put(g_state, "not attached\n");
	put(g_bound, "0\n");
	ur = usbrole_start();

	printf("  the boot and normal use: a host, its 5 V on, no question:\n");
	ms(40);
	CHECK(role_is("host", 0), "the boot's port not a host");
	CHECK(!usblink_follow(NULL, 1000) && !usblink_follow(NULL, 2000), "a plug was asked about");
	CHECK(log_end() == 0, "something moved with nothing holding the port");

	printf("  File Transfer opens: 5 V off, then the device role, then the link:\n");
	from = log_end();
	usblink_for_transfer();
	plat_usb_peer();                      /* the link done at the next look */
	a = at("5V off", from);
	b = at("role device", from);
	c = at("bind (device)", from);
	CHECK(a >= 0 && b > a && c > b, "not 5 V off, device, bind in that order (%d %d %d)", a, b, c);
	CHECK(at("bind (host)", from) < 0, "the link bound while the port was a host");
	computer_takes();
	CHECK(plat_usb_peer() == USB_PEER_COMPUTER, "the held port did not read its computer");

	printf("  it closes with the computer on the cable: link off, hold off, then host and 5 V on:\n");
	from = log_end();
	usblink_after_transfer(NULL);
	CHECK(access(g_hold, F_OK) != 0, "the hold is still there");
	ms(60);
	CHECK(role_is("device", 0), "a host again while the computer's session was on the cable");
	plat_usb_peer();                      /* the unbind done */
	CHECK(role_is("host", 500), "not a host again after the link went");
	a = at("unbind asked", from);
	b = at("unbind", from);
	c = at("role host", from);
	CHECK(a >= 0 && b > a && c > b && at("5V on", from) > c,
	      "not unbind, host, 5 V on in that order (%d %d %d)", a, b, c);
	CHECK(!usblink_follow(NULL, 9000), "the let-go port was asked about");

	printf("  a crash with no computer: a host again at once:\n");
	{
		pid_t l = fork();

		if (l == 0) {
			usblink_for_transfer();
			plat_usb_peer();
			_exit(0);                     /* the launcher stops, nothing let go */
		}
		waitpid(l, NULL, 0);
		CHECK(role_is("host", 500), "the port stayed a device after its launcher was gone");
		CHECK(access(g_hold, F_OK) != 0, "a gone launcher's hold was kept");
	}

	printf("  a crash with the computer's session on: a device until the next launcher lets the link go:\n");
	{
		pid_t l = fork();

		if (l == 0) {
			usblink_for_transfer();
			plat_usb_peer();
			computer_takes();
			_exit(0);
		}
		waitpid(l, NULL, 0);
		ms(60);
		CHECK(role_is("device", 0), "a host with the computer's session still on the cable");
		from = log_end();
		g_want = -1;
		usblink_port_start();             /* the next launcher's start */
		plat_usb_peer();
		CHECK(role_is("host", 500), "the next launcher's start did not bring the port back to host");
		CHECK(at("unbind", from) >= 0 && at("role host", from) > at("unbind", from) &&
		      at("5V on", from) > at("role host", from), "not unbind, host, 5 V on after the restart");
	}

	printf("  usbrole restarted while File Transfer holds the port: still held:\n");
	usblink_for_transfer();
	plat_usb_peer();
	usbrole_stop(ur);
	ur = usbrole_start();
	ms(60);
	CHECK(access(g_hold, F_OK) == 0 && role_is("device", 0), "usbrole's restart let the launcher's hold go");
	usblink_after_transfer(NULL);
	plat_usb_peer();
	CHECK(role_is("host", 500), "not a host after the close");

	usbrole_stop(ur);
	{
		char cmd[200];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", g_dir);
		if (system(cmd) != 0) { /* a temporary folder left */ }
	}
	if (failures) {
		printf("usbhold: %d FAILED\n", failures);
		return 1;
	}
	printf("usbhold: a host-by-default port is a host at boot with no question; File Transfer turns its 5 V off, "
	       "then makes it a device, then binds; its close unbinds, then lets go, then the port is a host and its "
	       "5 V on; a crash comes back to host (at once, or at the next launcher's start with a computer on); a "
	       "usbrole restart keeps the hold; the R36S's tree gives dwc2 its 5 V to turn off\n");
	return 0;
}
