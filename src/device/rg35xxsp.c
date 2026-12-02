/* SPDX-License-Identifier: GPL-3.0-only */
/* The Anbernic RG35XX SP: the platform layer this handheld's own, behind the
 * hooks of src/platform.h. Its display path is the Pixel 2's (KMS/DRM, GBM
 * and EGL, Panfrost on the same Mali-G31), and its buttons come from the
 * kernel's evdev as the Pixel 2's do, so this file is src/device/pixel2.c
 * read for this board, with what is not the Pixel 2's:
 *
 * - its folder on the card, .userdata/rg35xxsp, which the build's
 *   ZYPEROS_DEVICE_ID names;
 * - its keys (src/device/rg35xxsp_input.h): the cap printed A sends
 *   BTN_EAST and the one printed B BTN_SOUTH, as on the R36S; the volume
 *   keys are two keys of their own, not a rocker axis; no stick, so no
 *   sticks to read; MENU is BTN_MODE. Its POWER is the AXP717's
 *   axp20x-pek, which sends KEY_POWER like the Pixel 2's;
 * - no headphone jack: its codec node has no hp-det-gpios (plastron's dts
 *   deletes it), so the H616 codec's jack switch is not made at all and
 *   nothing here reads one. The speaker's window is the one sound uses;
 * - its sound is the SoC's H616 codec, not the RK817: the level is its
 *   "DAC Playback Volume" and the route its "Line Out Playback Volume" and
 *   "Speaker Switch" (rg35xxsp_levels.h), set once at the start;
 * - its backlight is the device tree's pwm-backlight, 0..2499 (the twelve
 *   rungs in rg35xxsp_levels.h), not the Pixel 2's 0..255;
 * - its Screen Colors and Night Mode take the sunxi gamma table
 *   (panelgamma_sunxi_apply, rg35xxsp_levels.h), and the rows are hidden
 *   while /dev/disp is absent: mainline sun4i-drm has no DRM GAMMA_LUT and
 *   this kernel does not build the sunxi node, so a menu there would be a
 *   menu that lies (plat_screen_colors_present);
 * - its charger and gauge are the AXP717's (axp20x-usb and axp20x-battery),
 *   not the RK817's;
 * - its radio is on the board: the RTL8821CS, so wlan0 gone is Wi-Fi off,
 *   not a missing adapter.
 *
 * Its USB-C port follows its ID pin (no fixed ROLE in the board's
 * etc/default/usbrole), so it has no usb_port policy of its own: a
 * computer's cable makes it a device, as File Transfer and the charging
 * screen expect. Whether a computer is on that cable is read from its two
 * facts (rg35xxsp_usb.h), not from the usb_role switch this board does not
 * have.
 *
 * Its joypad driver is not in this kernel yet (the maintainer's next step),
 * so no button reaches the launcher until it is: the key table here is the
 * unit's device tree's, not measured with evtest. docs/devices/rg35xxsp.md,
 * "For a tester", says how. */
#include "rg35xxsp_levels.h"
#include "rg35xxsp_usb.h"
/* The board's cable facts and this device's plat_cable_link, in their own
 * file so the cable check links the code it runs rather than a copy */
#include "rg35xxsp_usb.c"

static rg35xxsp_usb sp_usb;      /* the cable probe's state (rg35xxsp_usb.h) */

#include "atomic.h"
#include "bootlock.h"
#include "bootmount.h"
#include "gadget.h"
#include "charging.h"
#include "charging_rule.h"
#include "audioout.h"
#include "clamp.h"
#include "db.h"
#include "device.h"
#include "displayback.h"
#include "fileio.h"
#include "hwput.h"
#include "inengine.h"   /* ie_code: the power key by the profile's table */
#include "nightkeep.h"
#include "levels.h"
#include "panelgamma.h"
#include "panelgamma_sunxi.h"   /* the sunxi display's table, not the VOP's */
#include "phonelink.h"
#include "platform.h"
#include "portmenu.h"
#include "screenfx_draw.h"
#include "spawn.h"
#include "thermal.h"
#include "wdog.h"

#include <SDL_syswm.h>

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <linux/input.h>
#include "evcode_linux.h"   /* the profiles' codes, held to Linux's */
#include <signal.h>
#include <stdio.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

const char *P_ROOT = "/mnt/SDCARD/ZyperOS";
const char *P_CARD = "/mnt/SDCARD";
const char *P_ROMS = "/mnt/SDCARD/Roms";
const char *P_USERDATA = "/mnt/SDCARD/.userdata/rg35xxsp";
const char *P_SHARED = "/mnt/SDCARD/.userdata/shared";
const char *P_WEB = "/mnt/SDCARD/ZyperOS/res/web";
const char *P_FONT = "/mnt/SDCARD/ZyperOS/menu.ttf";

/* ---- the boot screen's theme ------------------------------------------------- */

/* theme.txt on the card's boot partition, RG35XXSP, the FAT one U-Boot reads
 * boot.scr and bootstate.txt from (src/boottheme.h). Mounted for the write
 * and let go: nothing else keeps it mounted, and System Update mounts it the
 * same way (update/slots.c). Written whole under another name and renamed
 * over, so a cut write leaves the old file, which boot.scr reads as it was.
 *
 * A step that fails says which and why (its errno) before the caller's own
 * line. On the R36S the first write of a start worked and every later one
 * failed (test.3, test.5): the umount was "Device or resource busy" (test.6,
 * 2026-11-29), zyperos-update confirm, at the same ten seconds, working in
 * this mount and then making it read-only (src/bootmount.h, which it no
 * longer does). So a let-go that is busy is a detach, the point free at
 * once and the partition let go when the last user is done, and a point
 * still mounted from before is let go of first: one stuck mount never stops
 * every later write. */
#define BOOT_MOUNT "/run/zyperos-boot-theme"

static int boot_theme_failed(const char *step, const char *what)
{
	fprintf(stderr, "boot theme: %s %s: %s\n", step, what, strerror(errno));
	return 0;
}

/* BOOT_MOUNT let go of: at once, or detached while something still works
 * in it */
static void boot_theme_let_go(void)
{
	int busy;

	if (!umount(BOOT_MOUNT)) return;
	busy = errno == EBUSY;
	boot_theme_failed("umount", BOOT_MOUNT);
	if (!busy) return;
	if (umount2(BOOT_MOUNT, MNT_DETACH)) boot_theme_failed("detach", BOOT_MOUNT);
	else fprintf(stderr, "boot theme: %s detached, let go of when its user is done\n", BOOT_MOUNT);
}

/* Whether BOOT_MOUNT is still a mount point (a let-go that failed before) */
static bool boot_theme_still_mounted(void)
{
	static char text[16384];
	FILE *f = fopen("/proc/mounts", "r");
	size_t got;

	if (!f) return false;
	got = fread(text, 1, sizeof text - 1, f);
	fclose(f);
	text[got] = '\0';
	return bootmount_find(text, NULL, BOOT_MOUNT, NULL, 0, NULL);
}

int plat_boot_theme(const char *text)
{
	char card[64] = "/dev/mmcblk0", dev[80], path[128], tmp[128], line[160];
	FILE *f = fopen("/etc/default/datapart", "r");
	size_t len = strlen(text);
	int fd, ok, lock;

	while (f && fgets(line, sizeof line, f)) {
		if (strncmp(line, "CARD=", 5)) continue;
		line[5 + strcspn(line + 5, "\n \t\"'")] = 0;
		if (line[5]) snprintf(card, sizeof card, "%s", line + 5);
	}
	if (f) fclose(f);
	len = strlen(card);
	snprintf(dev, sizeof dev, "%s%s1", card, len && card[len - 1] >= '0' && card[len - 1] <= '9' ? "p" : "");
	/* One writer of the partition at a time (src/bootlock.h), as
	 * zyperos-update confirm takes it from its open to its close */
	if ((lock = bootlock_take(BOOTLOCK_WAIT_MS)) < 0) {
		boot_theme_failed("lock", BOOTLOCK_PATH);
		return -1;
	}
	mkdir(BOOT_MOUNT, 0700);
	if (boot_theme_still_mounted()) {
		fprintf(stderr, "boot theme: %s still mounted from before: let go of first\n", BOOT_MOUNT);
		boot_theme_let_go();
	}
	if (mount(dev, BOOT_MOUNT, "vfat", MS_NOATIME | MS_NOSUID | MS_NODEV | MS_NOEXEC, "")) {
		boot_theme_failed("mount", dev);
		bootlock_drop(lock);
		return -1;
	}
	snprintf(path, sizeof path, "%s/theme.txt", BOOT_MOUNT);
	snprintf(tmp, sizeof tmp, "%s/theme.new", BOOT_MOUNT);
	len = strlen(text);
	/* O_CLOEXEC: a program another thread starts meanwhile never keeps it,
	 * and the mount busy with it */
	fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	ok = fd >= 0 || boot_theme_failed("open", tmp);
	ok = ok && (write(fd, text, len) == (ssize_t)len || boot_theme_failed("write", tmp));
	ok = ok && (fsync(fd) == 0 || boot_theme_failed("fsync", tmp));
	if (fd >= 0 && close(fd) && ok) ok = boot_theme_failed("close", tmp);
	ok = ok && (rename(tmp, path) == 0 || boot_theme_failed("rename", path));
	if (!ok) unlink(tmp);
	/* The whole card's, after a big transfer as long as it takes (wdog.h) */
	wdog_hold("the card's sync");
	sync();
	wdog_release();
	boot_theme_let_go();
	bootlock_drop(lock);
	return ok ? 1 : -1;
}

/* ---- the screen ------------------------------------------------------------ */

static SDL_Window   *win;
static SDL_Renderer *ren;
static SDL_Texture  *screen_tex;       /* ZYPEROS_SCREEN_W x H, what ZyperOS draws on */
static int           panel_w, panel_h; /* the panel as it is, portrait */
/* The panel's turn: -90 on the Pixel 2, whose 480x640 panel is mounted
 * turned; none on a landscape display, which is QEMU's (plastron's
 * qemu_defconfig, docs/qemu.md), where the same picture goes on unturned. */
static double        panel_turn = -90;
static int           drm_fd = -1;      /* SDL's, for passing the display to Diatom */
/* The panel's CRTC as SDL found it, for lighting it again after a game that
 * crashed (src/displayback.h); and whether the display is still not ours
 * after one, with when that began */
static displayback_panel px_panel;
static bool          display_lost;
static Uint32        display_lost_at;

SDL_Renderer *plat_renderer(void) { return ren; }

/* DRM master, by its two ioctls from the kernel's drm.h rather than libdrm,
 * the same way the codec's controls are reached below: two numbers do not
 * need a library. */
#define PX_DRM_IOCTL_SET_MASTER  _IO('d', 0x1e)
#define PX_DRM_IOCTL_DROP_MASTER _IO('d', 0x1f)

/* The boot animation is plastron's splash, which holds the display while it
 * plays. ZyperOS starts alongside it and never waits for it: SDL builds
 * everything without the display (SDL_KMSDRM_REQUIRE_DRM_MASTER off), and the
 * first present tells the splash to stop and takes over from it. */
static void signal_splash(int sig)
{
	DIR *proc = opendir("/proc");
	struct dirent *e;

	while (proc && (e = readdir(proc))) {
		char path[64], comm[32] = { 0 };
		int fd;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		if (read(fd, comm, sizeof comm - 1) > 0 && !strcmp(comm, "splash\n"))
			kill(atoi(e->d_name), sig);
		close(fd);
	}
	if (proc) closedir(proc);
}

/* The splash stops on the frame it is showing and lets go of the display;
 * master being free again is the answer, so this tries until it is. A frame
 * and a flip at most, and bounded, so a stuck splash costs a log line and not
 * the launcher. */
/* The port menu (src/main.c, port_menu_main): over a port still starting,
 * the loading screen splash --still holds must outlive the menu, which
 * portkeys puts back for Keep Waiting (tools/portkeys.c, menu_waiting).
 * Only the boot animation is a splash to stop and end. */
extern bool g_port_menu;

/* The display's gamma table as the backlight's value asks, while this
 * process holds the display (below, after the levels) */
static bool display_held;
static void display_gamma(const char *when);
/* The first frame is up and the splash ended (plat_present): a video init
 * after it is the launcher's own again, after a game in its own process */
static bool video_shown;

static void take_from_splash(void)
{
	Uint32 t0 = SDL_GetTicks();

	if (!g_port_menu) signal_splash(SIGUSR1);
	while (drm_fd >= 0 && ioctl(drm_fd, PX_DRM_IOCTL_SET_MASTER, 0) != 0 &&
	       SDL_GetTicks() - t0 < 300)
		SDL_Delay(1);
	fprintf(stderr, "video: took the display from the splash in %u ms\n",
	        (unsigned)(SDL_GetTicks() - t0));
	/* Before the first frame: the gamma table as the backlight's value asks
	 * (panelgamma.h) - the dimming one at the two rungs under the floor,
	 * else none, which also empties the table a splash from a system image
	 * up to 1.0.4 filled. The value is the player's, set by the splash from
	 * zybright or by plat_settings_init. With the table already right, a
	 * few ioctls; else a refresh's wait while the controller loads it. */
	display_held = true;
	display_gamma("taking the display from the splash");
	/* On the kernel's clock, beside the splash's "panel lit", so the boot
	 * from power to shelf reads off one log. */
	{
		struct timespec now;
		char line[64];
		int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

		clock_gettime(CLOCK_BOOTTIME, &now);
		snprintf(line, sizeof line, "zyperos: first frame at %.3f s\n",
		         now.tv_sec + now.tv_nsec / 1e9);
		if (fd >= 0) {
			if (write(fd, line, strlen(line)) < 0) { /* not fatal */ }
			close(fd);
		}
	}
}

/* The display back after a game: master, asked for for up to max_ms, then a
 * picture on the panel's CRTC for the next flip to replace. A game that
 * crashed holds master until the kernel closes its DRM file, and takes its
 * picture off the panel as that closes (src/displayback.h). Says what it
 * did; false while master is still someone else's, *err the refusal. */
static bool take_back(unsigned max_ms, int *err)
{
	int waited = displayback_master(drm_fd, max_ms, err), lit;

	if (waited < 0) return false;
	if (waited > 0)
		fprintf(stderr, "video: the display was free %d ms after the game; took it back\n",
		        waited);
	/* Diatom set the table for its own steps; this is the backlight's value
	 * now, which a game that crashed mid-step may have left untabled */
	display_held = true;
	display_gamma("taking the display back");
	/* With no panel found (said once, at the start), nothing to light */
	lit = px_panel.crtc ? displayback_relight(drm_fd, &px_panel) : 0;
	if (lit > 0)
		fprintf(stderr, "video: the game took its picture off the panel; "
		        "put black up for the next frame to replace\n");
	else if (lit < 0)
		fprintf(stderr, "video: could not put a picture back on the panel: %s\n",
		        strerror(errno));
	return true;
}

/* A video under this frame: plat_video_under. One frame's worth, cleared by
 * the present that shows it. */
static struct {
	bool         on;
	SDL_Texture *tex;
	SDL_Rect     src;                  /* the part of tex to draw; w 0 for all of it */
	SDL_Rect     dst;                  /* in screen coordinates */
	SDL_Color    bg;
} under;

void plat_video_under(SDL_Texture *tex, const SDL_Rect *src, const SDL_Rect *dst, SDL_Color bg)
{
	SDL_BlendMode mode;

	under.on = true;
	under.tex = tex;
	under.src = src ? *src : (SDL_Rect){ 0, 0, 0, 0 };
	under.dst = dst ? *dst : (SDL_Rect){ 0, 0, 0, 0 };
	under.bg = bg;
	/* The screen clear, so the picture shows through wherever this frame
	 * draws nothing. */
	SDL_SetRenderTarget(ren, screen_tex);
	SDL_GetRenderDrawBlendMode(ren, &mode);
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
	SDL_RenderClear(ren);
	SDL_SetRenderDrawBlendMode(ren, mode);
}

/* The video picture at the panel's own size: its rectangle on the 1024x768
 * screen scaled to the 640x480 one, and turned with it about the panel's
 * middle - so it lands exactly where the screen's own scaled picture puts it. */
static void show_under(void)
{
	float s = 640.0f / ZYPEROS_SCREEN_W;
	float w = under.dst.w * s, h = under.dst.h * s;
	/* Its middle from the landscape picture's middle, then the panel's turn:
	 * a quarter turn counter-clockwise on the Pixel 2, (dx, dy) going to
	 * (dy, -dx); none on a landscape display (QEMU's). */
	float dx = (under.dst.x + under.dst.w / 2.0f) * s - 320.0f;
	float dy = (under.dst.y + under.dst.h / 2.0f) * s - 240.0f;
	float cx = panel_w / 2.0f + (panel_turn ? dy : dx);
	float cy = panel_h / 2.0f + (panel_turn ? -dx : dy);
	SDL_FRect r = { cx - w / 2, cy - h / 2, w, h };

	SDL_SetRenderDrawColor(ren, under.bg.r, under.bg.g, under.bg.b, 255);
	SDL_RenderClear(ren);
	if (under.tex)
		SDL_RenderCopyExF(ren, under.tex, under.src.w > 0 ? &under.src : NULL, &r, panel_turn,
		                  NULL, SDL_FLIP_NONE);
}

/* screen_tex at dest, 1024x768 down to 640x480 and turned onto the panel,
 * through the screens' shader when one is on (src/screenfx.h): CRT Curved's
 * bend in place of the plain copy, then the mask over it at the panel's own
 * pixels, one more pass. Off is the plain copy alone, as it always was. */
static void draw_picture(const SDL_Rect *dest, bool fx)
{
	fx = fx && sfx_on();
	if (fx && sfx_curved()) sfx_draw_curved(ren, screen_tex, dest, panel_turn);
	else SDL_RenderCopyEx(ren, screen_tex, NULL, dest, panel_turn, NULL, SDL_FLIP_NONE);
	if (fx) sfx_draw_mask(ren, dest->w, dest->h, dest, panel_turn);
}

/* The shader goes on at the panel, in show_screen: a frame read back before
 * it (a shot) is read from screen_tex, which has none */
void plat_screen_finish(void) { }
bool plat_screen_shader_in_frame(void) { return false; }
/* ZyperOS draws on screen_tex, which show_screen copies to the panel */
bool plat_screen_kept(void) { return true; }

/* Black around the picture, then the picture: 1024x768 down to 640x480 and a
 * quarter turn counter-clockwise, which on this panel ("Left Side Up") is the
 * right way up - checked by eye 2026-10-01 with a marker drawn top-left.
 *
 * Over a video, the screen is mostly clear (plat_video_under) and goes on top
 * of it. What was drawn into the clear texture is premultiplied by alpha -
 * SDL's blend writes color times alpha into it - so it goes over with ONE,
 * not SRC_ALPHA, or every soft edge over the picture would come out dark. */
static void show_screen(void)
{
	SDL_Rect dest = { (panel_w - 640) / 2, (panel_h - 480) / 2, 640, 480 };

	SDL_SetRenderTarget(ren, NULL);
	if (under.on) {
		static SDL_BlendMode premul;

		if (!premul)
			premul = SDL_ComposeCustomBlendMode(
				SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD,
				SDL_BLENDFACTOR_ONE, SDL_BLENDFACTOR_ONE_MINUS_SRC_ALPHA, SDL_BLENDOPERATION_ADD);
		show_under();
		SDL_SetTextureBlendMode(screen_tex, premul);
		/* A video plays as it is, at the panel's pixels: no shader */
		draw_picture(&dest, false);
		/* ...and back to opaque, as it was made (below), for every frame
		 * without a video. It was left blending: after the first MP4 video
		 * every frame went over the black with its alpha, and whatever the
		 * screen held at alpha 0 - an RGB texture's pixels, which this SDL
		 * writes so, the Shader list's picture and the paused game's - came
		 * out black until the launcher started again (2026-11-19, on the
		 * 1.1.0 test build: "Shaders preview box is not working. It's
		 * rendering black", after MP4's videos) */
		SDL_SetTextureBlendMode(screen_tex, SDL_BLENDMODE_NONE);
		under.on = false;
	} else {
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
		SDL_RenderClear(ren);
		draw_picture(&dest, true);
	}
	SDL_RenderPresent(ren);
	SDL_SetRenderTarget(ren, screen_tex);
}

/* The draw color is put back, because ZyperOS sets it and expects it to stay.
 *
 * The first present after taking the display from the splash shows TWICE.
 * SDL's first frame on a display it did not own when it started never reaches
 * the panel: filmed on 2026-10-01, the logo went to black for exactly one
 * second, which is the shelf loop's heartbeat redraw - ZyperOS draws only when
 * something changes, so a lost first frame stayed lost until then. The frame
 * is still in screen_tex, so the second showing costs one copy, and when it
 * returns ZyperOS's picture is on glass.
 *
 * Then the splash is ended. Its logo is off the screen by then, so nothing
 * shows; and gone, it leaves SDL nothing to restore when ZyperOS exits, which
 * had put the logo back up at power-off.
 *
 * With the display not ours after a game (device_display_take gave up on its
 * bound), master is asked for once a frame, and the frame is held back until
 * it comes: SDL's flip would only be refused (EACCES), once a frame, in the
 * log. The frame stays in screen_tex and goes up the moment master does. */
void plat_present(void)
{
	Uint8 r, g, b, a;

	wdog_feed();                    /* the loop came round (wdog.h) */
	SDL_GetRenderDrawColor(ren, &r, &g, &b, &a);
	plat_grab_frame(ren);
	plat_overlay_present(ren);
	if (!video_shown) {
		take_from_splash();
		show_screen();
		show_screen();
		if (!g_port_menu) signal_splash(SIGTERM);
		video_shown = true;
	} else if (display_lost) {
		int err = 0;

		if (take_back(0, &err)) {
			display_lost = false;
			fprintf(stderr, "video: took the display back at a frame, %u ms after the game\n",
			        (unsigned)(SDL_GetTicks() - display_lost_at));
			show_screen();
		}
	} else {
		show_screen();
	}
	SDL_SetRenderDrawColor(ren, r, g, b, a);
}

void plat_draw_to_screen(void) { SDL_SetRenderTarget(ren, screen_tex); }

/* Every frame is drawn in screen_tex and then shown from it */
SDL_Texture *plat_shown(void) { return screen_tex; }

/* The picture as plat_save_screen writes it, drawn in a texture of the
 * panel's size and read back from there: the panel itself is not touched,
 * so pages made only to be saved (Flash Drive's, which usbdrive shows
 * later) never flash past (2026-11-11: three pages and the atlas went over
 * the panel before "One moment"). */
bool plat_save_screen_hidden(const char *path)
{
	SDL_Rect dest = { (panel_w - 640) / 2, (panel_h - 480) / 2, 640, 480 };
	size_t n = (size_t)panel_w * (size_t)panel_h * 4;
	SDL_Texture *t = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, panel_w, panel_h);
	void *px = malloc(n);
	FILE *f;
	bool ok = false;

	if (t && px && SDL_SetRenderTarget(ren, t) == 0) {
		SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
		SDL_RenderClear(ren);
		draw_picture(&dest, true);
		if (SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_XRGB8888, px, panel_w * 4) == 0 &&
		    (f = fopen(path, "wb"))) {
			ok = fwrite(px, 1, n, f) == n;
			if (fclose(f) != 0) ok = false;
		}
	}
	free(px);
	SDL_SetRenderTarget(ren, screen_tex);
	if (t) SDL_DestroyTexture(t);
	return ok;
}

/* show_screen's picture, read back from the panel's own buffer before it is
 * presented, so the file is what the panel shows: 480x640, turned (640x480
 * on a landscape display). */
bool plat_save_screen(const char *path)
{
	SDL_Rect dest = { (panel_w - 640) / 2, (panel_h - 480) / 2, 640, 480 };
	size_t n = (size_t)panel_w * (size_t)panel_h * 4;
	void *px = malloc(n);
	FILE *f;
	bool ok = false;

	SDL_SetRenderTarget(ren, NULL);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	draw_picture(&dest, true);
	if (px && SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_XRGB8888, px, panel_w * 4) == 0 &&
	    (f = fopen(path, "wb"))) {
		ok = fwrite(px, 1, n, f) == n;
		if (fclose(f) != 0) ok = false;
	}
	free(px);
	SDL_RenderPresent(ren);
	SDL_SetRenderTarget(ren, screen_tex);
	return ok;
}

/* The still portkeys saves (src/portmenu.h): "ZPST", the width and the
 * height, then the panel's rows as it showed them. On the turned panel a
 * landscape pixel (x, y) is the panel's (y, W - 1 - x), W the landscape width,
 * as plat_save_screen turns it there, so it is turned back here; on a
 * landscape display (QEMU's) it is the picture as it is. */
SDL_Texture *plat_load_screen(const char *path)
{
	FILE *f = fopen(path, "rb");
	unsigned char hdr[8];
	uint32_t *in = NULL;
	SDL_Surface *sf = NULL;
	SDL_Texture *tex = NULL;
	int w, h, x, y;
	bool turned;

	if (!f) return NULL;
	if (fread(hdr, 1, sizeof hdr, f) != sizeof hdr || memcmp(hdr, PORT_MENU_MAGIC, 4)) goto done;
	w = hdr[4] | hdr[5] << 8;
	h = hdr[6] | hdr[7] << 8;
	if (w != panel_w || h != panel_h) {
		fprintf(stderr, "port menu: the still is %dx%d, the panel %dx%d; none\n", w, h, panel_w, panel_h);
		goto done;
	}
	turned = panel_turn != 0;
	if (!(in = malloc((size_t)w * h * 4)) || fread(in, 4, (size_t)w * h, f) != (size_t)w * h) goto done;
	if (!(sf = SDL_CreateRGBSurfaceWithFormat(0, turned ? h : w, turned ? w : h, 32,
	                                           SDL_PIXELFORMAT_ARGB8888)))
		goto done;
	for (y = 0; y < sf->h; y++) {
		uint32_t *row = (uint32_t *)((uint8_t *)sf->pixels + (size_t)y * sf->pitch);

		for (x = 0; x < sf->w; x++)
			row[x] = 0xFF000000u | (turned ? in[(size_t)(sf->w - 1 - x) * w + y]
			                               : in[(size_t)y * w + x]);
	}
	tex = SDL_CreateTextureFromSurface(ren, sf);
done:
	if (sf) SDL_FreeSurface(sf);
	free(in);
	fclose(f);
	return tex;
}

/* The thread that draws, the one plat_video_init ran on: the black frame
 * before the light goes off (plat_backlight) is drawn from it alone, since
 * the watchdog turns the light off from a thread of its own */
static pthread_t video_thread;
static bool      video_thread_known;

bool plat_video_init(void)
{
	SDL_DisplayMode mode;
	SDL_SysWMinfo info;
	SDL_RendererInfo ri;

	video_thread = pthread_self();
	video_thread_known = true;

	/* Linear, so the scale from 1024x768 to 640x480 is smooth rather than
	 * dropping every third line. */
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "opengles2");
	/* Batched, as SDL batches when no driver is named: naming one turns it
	 * off (SDL_CreateRenderer, for a program that may call GL itself, which
	 * this one never does). Unbatched, every SDL call was its own GL draw,
	 * set up and flushed on its own: each one-unit row of a rounded corner,
	 * each glyph. Batched, a run of fills or of one texture's copies is one
	 * draw, and the same pixels come out. */
	SDL_SetHint(SDL_HINT_RENDER_BATCHING, "1");
	/* The boot animation holds the display until the first present; see
	 * take_from_splash. */
	SDL_SetHint(SDL_HINT_KMSDRM_REQUIRE_DRM_MASTER, "0");
	if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
		fprintf(stderr, "video init: %s\n", SDL_GetError());
		return false;
	}
	if (SDL_GetDesktopDisplayMode(0, &mode) != 0) {
		fprintf(stderr, "display mode: %s\n", SDL_GetError());
		return false;
	}
	panel_w = mode.w;
	panel_h = mode.h;
	panel_turn = panel_h > panel_w ? -90 : 0;
	win = SDL_CreateWindow("ZyperOS", 0, 0, panel_w, panel_h,
	                       SDL_WINDOW_OPENGL | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_SHOWN);
	if (!win) {
		fprintf(stderr, "window: %s\n", SDL_GetError());
		return false;
	}
	/* KMS draws a pointer unless told not to. */
	SDL_ShowCursor(SDL_DISABLE);
	ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
	if (!ren) {
		fprintf(stderr, "renderer: %s\n", SDL_GetError());
		return false;
	}
	screen_tex = SDL_CreateTexture(ren, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET,
	                               ZYPEROS_SCREEN_W, ZYPEROS_SCREEN_H);
	if (!screen_tex) {
		fprintf(stderr, "screen texture: %s\n", SDL_GetError());
		return false;
	}
	/* Onto the panel opaque, whatever its alpha says (show_screen); a
	 * video's frame alone goes over its picture blended */
	SDL_SetTextureBlendMode(screen_tex, SDL_BLENDMODE_NONE);
	SDL_SetRenderTarget(ren, screen_tex);
	SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);

	SDL_VERSION(&info.version);
	if (SDL_GetWindowWMInfo(win, &info) && info.subsystem == SDL_SYSWM_KMSDRM)
		drm_fd = info.info.kmsdrm.drm_fd;
	else
		fprintf(stderr, "video: no DRM handle; games cannot take the display\n");
	/* The panel's CRTC, while the splash still shows on it: the one SDL
	 * picked, for lighting it again after a game that crashed */
	if (drm_fd >= 0 && displayback_find(drm_fd, &px_panel) != 0)
		fprintf(stderr, "video: found no connected panel; after a game that crashes "
		        "the screen may stay dark\n");
	/* Again after a game in its own process (src/launch_screen.c's fallback,
	 * when the resident refused the game or died in it): no splash holds the
	 * display now, so it is this process's at once, with the table the
	 * backlight's value asks for - which that game's Diatom may have left
	 * at another rung's. Without this the launcher's steps set no table
	 * until the next game in the resident. */
	if (video_shown && drm_fd >= 0 && ioctl(drm_fd, PX_DRM_IOCTL_SET_MASTER, 0) == 0) {
		display_held = true;
		display_gamma("taking the display back after a game in its own process");
	}

	if (SDL_GetRendererInfo(ren, &ri) == 0)
		fprintf(stderr, "renderer: %s, driver: %s, vsync %s, panel %dx%d\n",
		        ri.name, SDL_GetCurrentVideoDriver(),
		        (ri.flags & SDL_RENDERER_PRESENTVSYNC) ? "granted" : "DECLINED (requested)",
		        panel_w, panel_h);
	return true;
}

void plat_video_quit(void)
{
	if (screen_tex) { SDL_DestroyTexture(screen_tex); screen_tex = NULL; }
	plat_osd_forget();
	sfx_forget();
	if (ren) { SDL_DestroyRenderer(ren); ren = NULL; }
	if (win) { SDL_DestroyWindow(win); win = NULL; }
	drm_fd = -1;
	display_held = false;
	/* The black picture was made on SDL's DRM file, which closes here and
	 * takes it with it */
	memset(&px_panel, 0, sizeof px_panel);
	display_lost = false;
	SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

/* Diatom is about to present: it cannot while this process holds master. */
/* Diatom draws on the panel itself: the launcher waits as long as it likes */
unsigned device_game_wait(unsigned ms) { return ms; }

void device_display_release(void)
{
	if (drm_fd >= 0) ioctl(drm_fd, PX_DRM_IOCTL_DROP_MASTER, 0);
	display_held = false;
}

/* Diatom has given the display back (it drops master before PAUSED and EXIT),
 * and the next plat_present flips onto the CRTC Diatom left lit. Or the game
 * crashed: Diatom said EXIT from its signal handler and holds master until it
 * has died, and its picture goes off the panel as it does (src/displayback.h).
 * Asked for for a second, which a dying process needs only a few ms of; past
 * that, at each frame (plat_present).
 *
 * Asked for only once, as it first was, a crash's refusal stood: every flip
 * after it was refused, and the shelf never reached the panel until the
 * launcher was started again (LocoRoco in PPSSPP, 2026-11-13). */
#define TAKE_BACK_MS 1000

void device_display_take(void)
{
	Uint32 t0 = SDL_GetTicks();
	int err = 0;

	if (drm_fd < 0) return;
	display_lost = !take_back(TAKE_BACK_MS, &err);
	if (display_lost) {
		display_lost_at = t0;
		fprintf(stderr, "video: could not take the display back in %d ms (%s); "
		        "trying again at each frame\n", TAKE_BACK_MS, strerror(err));
	}
}

/* ---- input ----------------------------------------------------------------- */

#define BITS_PER_LONG   (8 * (int)sizeof(long))
#define NLONGS(max)     (((max) + BITS_PER_LONG) / BITS_PER_LONG)
#define BIT_IS_SET(a,b) (((a)[(b) / BITS_PER_LONG] >> ((b) % BITS_PER_LONG)) & 1UL)

static int fd_pad = -1;     /* the joypad: the face, d-pad, shoulders, MENU (found by its
                             * BTN_SOUTH; its driver is not built yet, so none is there) */
static int pad_node = -1;   /* its N in /dev/input/eventN, for the motor (plat_rumble_buzz) */
static int fd_keys = -1;    /* "gpio-keys": volume */
static int fd_power = -1;   /* "axp20x-pek" */
static int dbg_input;
/* The pad's sticks, where its profile has them (the R36S's): each axis
 * its profile reads, with its range and flat as the kernel gives them, told
 * to the engine (src/inengine.h), which makes their pushes buttons. The
 * Pixel 2 has none, and nothing is read. */
static void stick_probe(void)
{
	unsigned long abs[NLONGS(ABS_MAX)];
	struct input_absinfo ai;
	int code;

	memset(abs, 0, sizeof abs);
	if (fd_pad < 0 || ioctl(fd_pad, EVIOCGBIT(EV_ABS, sizeof abs), abs) < 0) return;
	for (code = 0; code <= ABS_MAX; code++) {
		if (!plat_in_wants_axis(code)) continue;
		if (!BIT_IS_SET(abs, code) || ioctl(fd_pad, EVIOCGABS(code), &ai) < 0) {
			fprintf(stderr, "input: no axis %d on the pad\n", code);
			continue;
		}
		plat_in_axis(code, ai.value, ai.minimum, ai.maximum, ai.flat);
		fprintf(stderr, "input: axis %d %d..%d, flat %d\n", code, ai.minimum, ai.maximum, ai.flat);
	}
}

/* Every input device this file wants, found by what each reports, not by
 * number: there is no udev here, and enumeration order is not a promise.
 *
 * In one pass, keeping every node it wants and closing only the ones it does
 * not. Closing an evdev descriptor waits out an RCU grace period in the kernel
 * (evdev_detach_client), 10 to 50 ms each on this device while the boot is
 * busy, and the scan this replaced - one per device, closing every node it
 * passed over - spent about 190 ms of the boot in close(), measured
 * 2026-10-02. On this device every node is one of the four, so none is
 * closed at all. */
static void input_scan(void)
{
	unsigned long keys[NLONGS(KEY_MAX)], sw[NLONGS(SW_MAX)];
	char path[32];
	int i, fd;

	for (i = 0; i < 32; i++) {
		bool kept = true;

		snprintf(path, sizeof path, "/dev/input/event%d", i);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		memset(keys, 0, sizeof keys);
		memset(sw, 0, sizeof sw);
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys);
		ioctl(fd, EVIOCGBIT(EV_SW, sizeof sw), sw);
		/* Not the pad portkeys gives your PICO-8 while it holds the
		 * joypad (tools/pkvpad.h, "ZyperOS pad for PICO-8"), which is
		 * there while the in-game menu over PICO-8 runs: its devices are
		 * named so, and the joypad is the menu's then */
		if (BIT_IS_SET(keys, BTN_SOUTH)) {
			char name[64] = "";

			ioctl(fd, EVIOCGNAME(sizeof name), name);
			if (!strncmp(name, "ZyperOS ", 8)) keys[BTN_SOUTH / BITS_PER_LONG] &= ~(1UL << (BTN_SOUTH % BITS_PER_LONG));
		}
		if      (fd_pad < 0   && BIT_IS_SET(keys, BTN_SOUTH))           { fd_pad = fd; pad_node = i; stick_probe(); }
		else if (fd_keys < 0  && BIT_IS_SET(keys, KEY_VOLUMEUP))        fd_keys = fd;
		else if (fd_power < 0 && BIT_IS_SET(keys, KEY_POWER))           fd_power = fd;
		/* No jack switch: the codec node has no hp-det-gpios, so
		 * nothing reports SW_HEADPHONE_INSERT and the speaker's window
		 * is the one sound uses */
		else kept = false;
		if (!kept) close(fd);
	}
}

bool plat_input_init(void)
{
	char marker[512];

	snprintf(marker, sizeof marker, "%s/.input_debug", P_ROOT);
	dbg_input = getenv("ZYPEROS_INPUT_DEBUG") != NULL || access(marker, F_OK) == 0;
	if (fd_pad < 0 || fd_keys < 0 || fd_power < 0) input_scan();
	if (fd_pad < 0)   fprintf(stderr, "input: no gamepad found\n");
	if (fd_keys < 0)  fprintf(stderr, "input: no volume keys found\n");
	if (fd_power < 0) fprintf(stderr, "input: no power key found\n");
	return true;
}

static void drain(int fd)
{
	struct input_event ev;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev) { }
}

/* Throw away everything that queued up while a game owned the screen. */
void plat_input_flush(void)
{
	SDL_Event e;

	SDL_PumpEvents();
	while (SDL_PollEvent(&e)) { }
	drain(fd_pad);
	drain(fd_keys);
	drain(fd_power);
	plat_menu_forget();
}

/* No wait here, unlike the Brick: the keys are read straight from the kernel,
 * with no daemon or joystick layer coming up in bursts, so whatever the boot
 * produced is already queued and emptying the queues is enough. Measured
 * 2026-10-02: the Brick's 350 ms caught nothing here, power-button boots
 * included. */
void plat_input_settle(in_state *st)
{
	plat_input_flush();
	memset(st, 0, sizeof *st);
}

/* The descriptors stay open: they are display-independent. */
void plat_input_quit(void) { }

/* ---- the lid -------------------------------------------------------------- */

/* gpio-keys-lid reports SW_LID (plastron's dts: PE7, wakeup-source with
 * wakeup-event-action deasserted, so opening wakes and closing does not), and
 * gpio-keys debounces the key itself: the tree's `debounce-interval`, 300 ms,
 * is the value the launcher used to hold in code (src/lid.c), now where the
 * switch is, so the kernel drops the contact bounce before anyone sees it.
 * The node is found by what it reports - the capabilities bitmap in sysfs,
 * which costs no evdev open - and kept on a descriptor of its own: its events
 * never reach plat_in_key, so the lid cannot act as a button.
 *
 * A node that probes after this process starts is looked for again once a
 * second while it is missing. The scan that ran once left a lid that appeared
 * later dead for the whole boot (maintainer, 2026-12-02); each look is a
 * sysfs read per event node and no evdev open, so a second of it costs
 * nothing, and it stops the first time a switch is found. */
#define LID_LOOK_MS 1000u

static int lid_fd = -1;
static int lid_closed;
static bool lid_looked;
static unsigned lid_look_at;
static bool lid_miss_said;

/* A capability bit from a sysfs bitmap (".../capabilities/sw"): hex words,
 * most significant first, each at the tree's word width, the lowest bit of
 * the last word bit 0. */
static bool caps_bit(const char *s, int bit)
{
	unsigned long word[8];
	int width[8], n = 0, i;

	while (n < 8 && *s) {
		char *end;
		unsigned long v;

		while (*s == ' ' || *s == '\n') s++;
		if (!*s) break;
		v = strtoul(s, &end, 16);
		if (end == s) return false;
		word[n] = v;
		width[n] = (int)(end - s) * 4;
		n++;
		s = end;
	}
	if (!n) return false;
	i = n - 1 - bit / width[n - 1];
	if (i < 0) return false;
	return (word[i] >> (bit % width[n - 1])) & 1UL;
}

/* The switch, if the kernel has made one: opened, its state read (a lid
 * already closed when the launcher started is closed, not merely quiet), and
 * said. False while there is none. */
static bool lid_find(void)
{
	char path[96], caps[64], name[64];
	unsigned long sw[NLONGS(SW_MAX)];
	unsigned i;

	for (i = 0; i < 32; i++) {
		ssize_t n;
		int fd;

		snprintf(path, sizeof path, "/sys/class/input/event%u/device/capabilities/sw", i);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		n = read(fd, caps, sizeof caps - 1);
		close(fd);
		if (n <= 0) continue;
		caps[n] = '\0';
		if (!caps_bit(caps, SW_LID)) continue;

		snprintf(path, sizeof path, "/dev/input/event%u", i);
		if ((fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC)) < 0) continue;
		lid_fd = fd;
		name[0] = '\0';
		ioctl(fd, EVIOCGNAME(sizeof name), name);
		/* The state it is in now, not only the next edge */
		memset(sw, 0, sizeof sw);
		if (ioctl(fd, EVIOCGSW(sizeof sw), sw) >= 0)
			lid_closed = BIT_IS_SET(sw, SW_LID) ? 1 : 0;
		fprintf(stderr, "lid: %s at /dev/input/event%u, %s\n", name, i,
		        lid_closed ? "closed" : "open");
		return true;
	}
	return false;
}

bool plat_lid_present(void) { return true; }

int plat_lid_event(void)
{
	struct input_event ev;
	unsigned now = plat_now_ms();

	if (lid_fd < 0) {
		if (lid_looked && now - lid_look_at < LID_LOOK_MS) return LID_NO_LID;
		lid_looked = true;
		lid_look_at = now;
		if (!lid_find()) {
			if (!lid_miss_said) {
				lid_miss_said = true;
				fprintf(stderr, "lid: no SW_LID switch yet; looking again each second\n");
			}
			return LID_NO_LID;
		}
	}
	/* Every event on its own descriptor, SW_LID only; the rest of the queue
	 * is drained so a poll on this fd has something new to report. */
	while (read(lid_fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
		if (ev.type == EV_SW && ev.code == SW_LID) {
			int closed = ev.value ? 1 : 0;

			if (closed != lid_closed) {
				lid_closed = closed;
				fprintf(stderr, "lid: %s\n", closed ? "closed" : "opened");
			}
		}
	}
	return lid_closed ? LID_CLOSED : LID_OPEN;
}

/* `mem` into /sys/power/state with mem_sleep at `deep`: src/lid.c writes both
 * and times the write on CLOCK_BOOTTIME, which counts the sleep. The kernel's
 * own count says whether it really suspended. */
bool plat_lid_suspend(lid_suspend_result *r)
{
	return lid_suspend(LID_POWER_DIR, r);
}

/* ---------- the motor: a step's buzz -------------------------------------- */

/* The joypad again, opened to write: the motor is its force feedback (PWM0,
 * the joypad driver's; diatom/port/rumble_evdev.c says how). Opened at the
 * first buzz and kept, so a step costs one upload and one write, never an
 * open or a close (a close waits out an RCU grace period, input_scan). Our
 * effect is ours alone: Diatom's, on its own descriptor, plays beside it,
 * held still while its game is paused. */
static int rumble_fd = -1;
static int rumble_id = -1;

bool plat_rumble_buzz(float scale, int ms)
{
	struct ff_effect e;
	struct input_event ev;
	uint16_t v;
	char path[32];

	if (scale <= 0.0f || ms <= 0) return true;      /* Off: nothing to feel */
	if (rumble_fd < 0) {
		if (pad_node < 0) return false;
		snprintf(path, sizeof path, "/dev/input/event%d", pad_node);
		if ((rumble_fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC)) < 0) {
			fprintf(stderr, "rumble: %s: %s\n", path, strerror(errno));
			return false;
		}
	}
	v = scale >= 1.0f ? 0xFFFF : (uint16_t)((float)0xFFFF * scale + 0.5f);
	memset(&e, 0, sizeof e);
	e.type = FF_RUMBLE;
	e.id = (int16_t)rumble_id;
	/* The driver runs the motor from the strong one; both, as SDL sends */
	e.u.rumble.strong_magnitude = v;
	e.u.rumble.weak_magnitude = v;
	/* ff-memless ends it after this long and tells the driver 0: a buzz
	 * stops itself, whatever the launcher does next */
	e.replay.length = (uint16_t)(ms > 2000 ? 2000 : ms);
	if (ioctl(rumble_fd, EVIOCSFF, &e) < 0) {
		fprintf(stderr, "rumble: upload: %s\n", strerror(errno));
		rumble_id = -1;
		return false;
	}
	rumble_id = e.id;
	memset(&ev, 0, sizeof ev);
	ev.type = EV_FF;
	ev.code = (uint16_t)rumble_id;
	ev.value = 1;
	return write(rumble_fd, &ev, sizeof ev) == (ssize_t)sizeof ev;
}

/* The lights on the side are plastron's gauge's: the launcher only signals it,
 * SIGUSR1 to flash the level and SIGHUP to read MENU > Side Lights again. */
static void signal_gauge(int sig)
{
	DIR *d = opendir("/proc");
	struct dirent *e;

	if (!d) return;
	while ((e = readdir(d))) {
		char path[48], comm[32];
		ssize_t n;
		int fd;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/%.16s/comm", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		n = read(fd, comm, sizeof comm - 1);
		close(fd);
		if (n <= 0) continue;
		comm[n] = '\0';
		if (!strcmp(comm, "gauge\n")) {
			kill((pid_t)atoi(e->d_name), sig);
			break;
		}
	}
	closedir(d);
}

/* L2 and R2 together flash the battery level on the side lights, where the
 * profile says so (battery_chord: the Pixel 2's); the engine says when.
 * Seen here only outside a game, since in one Diatom has the pad (and on
 * GBA they are mGBA's turbo shoulders), and what a game left queued is
 * thrown away unread. */
static void ask_gauge(void) { signal_gauge(SIGUSR1); }

static void poll_fd(int fd, in_state *st)
{
	struct input_event ev;

	while (fd >= 0 && read(fd, &ev, sizeof ev) == (ssize_t)sizeof ev) {
		if (ev.type == EV_ABS && fd == fd_pad) {
			plat_in_abs(ev.code, ev.value);
		} else if (ev.type == EV_SYN && ev.code == SYN_REPORT) {
			plat_in_sync(st);
		} else if (ev.type == EV_KEY) {
			if (dbg_input) fprintf(stderr, "[in] code=%d val=%d\n", ev.code, ev.value);
			plat_in_key(st, ev.code, ev.value);
		}
	}
	/* The sticks taken as a whole at each read, a report cut short too */
	plat_in_sync(st);
}

void plat_input_wait(unsigned ms)
{
	struct pollfd p[4];
	nfds_t n = 0;

	if (fd_pad >= 0)   p[n++] = (struct pollfd){ .fd = fd_pad,   .events = POLLIN };
	if (fd_keys >= 0)  p[n++] = (struct pollfd){ .fd = fd_keys,  .events = POLLIN };
	if (fd_power >= 0) p[n++] = (struct pollfd){ .fd = fd_power, .events = POLLIN };
	/* The lid too, where one has been found: a close ends the rest at once
	 * rather than at the next frame, as a press does. plat_lid_event reads
	 * it, so nothing here drains it. */
	if (lid_fd >= 0)   p[n++] = (struct pollfd){ .fd = lid_fd,   .events = POLLIN };
	/* POWER held in Hold mode: woken for the pill's next segment and the
	 * hold's end, which no event marks; and the work behind every screen
	 * (the downloads' lanes, plat_on_input_wait) has its step */
	wdog_feed();
	ms = plat_input_wait_hook(plat_power_wait(ms));
	if (!n) { SDL_Delay(ms); return; }
	/* A signal ends it early too, which is what a stop should do */
	poll(p, n, (int)ms);
}

static void backlight_watch(void);

void plat_input_poll(in_state *st)
{
	SDL_Event e;

	wdog_feed();
	backlight_watch();
	memset(st->pressed, 0, sizeof st->pressed);
	st->power_tap = false;
	if (plat_terminating()) st->quit_requested = true;
	plat_in_battery(ask_gauge);
	plat_in_begin(st);
	/* Whoever pumps input owns the volume; see the Brick's file. */
	plat_audio_jack_poll();
	while (SDL_PollEvent(&e))
		if (e.type == SDL_QUIT) st->quit_requested = true;
	poll_fd(fd_pad, st);
	poll_fd(fd_keys, st);
	poll_fd(fd_power, st);
	plat_power_poll(st);
	plat_menu_after(st);
}

/* The turn-off from the power key's queue, while a game or a program owns the
 * screen: a press, or a hold done, as MENU > Power Button says
 * (src/powerhold.h), on the same state as the screens' input, so a hold
 * begun on one side ends on the other */
bool device_power_pressed(void)
{
	struct input_event ev;
	bool pressed = false;

	while (fd_power >= 0 && read(fd_power, &ev, sizeof ev) == (ssize_t)sizeof ev)
		if (ev.type == EV_KEY && ie_code(plat_profile(), ev.code) == IN_POWER && ev.value != 2 &&
		    plat_power_event(ev.value == 1))
			pressed = true;
	return plat_power_due() || pressed;
}

/* ---- volume and brightness ------------------------------------------------- */

/* The codec's controls by ioctl on /dev/snd/controlC0, the kernel's struct
 * vendored as the Brick's file does it (see there for why). */
struct px_ctl_elem_id {
	unsigned int  numid;
	int           iface;
	unsigned int  device;
	unsigned int  subdevice;
	unsigned char name[44];
	unsigned int  index;
};
struct px_aes_iec958 {
	unsigned char status[24], subcode[147], pad, dig_subframe[4];
};
struct px_ctl_elem_value {
	struct px_ctl_elem_id id;
	unsigned int indirect: 1;
	union {
		union { long value[128]; long *value_ptr; } integer;
		union { long long value[64]; long long *value_ptr; } integer64;
		union { unsigned int item[128]; unsigned int *item_ptr; } enumerated;
		union { unsigned char data[512]; unsigned char *data_ptr; } bytes;
		struct px_aes_iec958 iec958;
	} value;
	unsigned char reserved[128];
};
#define PX_CTL_ELEM_WRITE _IOWR('U', 0x13, struct px_ctl_elem_value)

/* And for making a control: the integer case of the info struct, its union at
 * full size for the same reason, and the TLV header alone, since the request
 * number holds the header's size and not the data's. */
struct px_ctl_elem_info {
	struct px_ctl_elem_id id;
	int           type;
	unsigned int  access;
	unsigned int  count;
	int           owner;
	union {
		struct { long min, max, step; } integer;
		unsigned char reserved[128];
	} value;
	unsigned char reserved[64];
};
struct px_ctl_tlv {
	unsigned int numid;
	unsigned int length;
	unsigned int tlv[];
};
#define PX_CTL_ELEM_INFO  _IOWR('U', 0x11, struct px_ctl_elem_info)
#define PX_CTL_ELEM_ADD   _IOWR('U', 0x17, struct px_ctl_elem_info)
#define PX_CTL_TLV_WRITE  _IOWR('U', 0x1b, struct px_ctl_tlv)
#define PX_CTL_ELEM_UNLOCK _IOW('U', 0x15, struct px_ctl_elem_id)

/* Its backlight's rungs and its codec's windows, with why each is what it
 * is: src/device/rg35xxsp_levels.h, which Diatom's port for this board and
 * tools/spfeatures-check.c read too (check-spfeatures holds the numbers). */
static const int bright_ladder[] = RG35XXSP_BRIGHT_LADDER;
#define BRIGHT_MAX ((int)(sizeof bright_ladder / sizeof bright_ladder[0]) - 1)
#define VOL_MAX    PLAT_VOL_MAX
_Static_assert(VOL_MAX == 20, "twenty-one volume positions, as the bar and portkeys have");
_Static_assert(BRIGHT_MAX + 1 == 12, "twelve backlight rungs");

/* The H616 codec's controls (sun4i-codec, its sun50i_h616_codec_codec_controls
 * and card_controls): the DAC's digital volume is the player's level, and the
 * line out and the speaker pin are the route sp_audio_route closes. The
 * windows are rg35xxsp_levels.h's; the arithmetic is aout_level_to_raw's,
 * the same as the launcher's OSD and Diatom's port use, so a level set in a
 * game is the level the shelf comes back at. */
#define GAIN_CTL      RG35XXSP_GAIN_CTL
#define GAIN_RAW_MAX  RG35XXSP_GAIN_RAW_MAX
#define USB_CTL       RG35XXSP_USB_CTL
#define USB_RAW_MAX   RG35XXSP_USB_RAW_MAX
#define USB_DB_MIN    (-9562)   /* hundredths of a dB, as alsa-lib rounds -95.625 */
#define USB_DB_STEP   37

static inline long sp_gain_raw(int v)
{
	return v == 0 ? 0
	     : GAIN_RAW_MAX - aout_level_to_raw(v, VOL_MAX,
	                                        RG35XXSP_SPK_ATT_TOP, RG35XXSP_SPK_ATT_BOTTOM);
}

static inline long sp_usb_raw(int v)
{
	return v == 0 ? 0
	     : USB_RAW_MAX - aout_level_to_raw(v, VOL_MAX, RG35XXSP_USB_ATT_TOP,
	                                       RG35XXSP_USB_ATT_BOTTOM);
}

#include "pixel2_backlight.h"

/* The backlight's files, its level kept while off, and the lock the
 * watchdog's thread shares (plat_backlight, below) */
static px2bl           backlight = PX2BL_INIT("/sys/class/backlight/backlight");
#define BACKLIGHT "/sys/class/backlight/backlight/brightness"
static pthread_mutex_t backlight_mx = PTHREAD_MUTEX_INITIALIZER;

static unsigned backlight_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000u + t.tv_nsec / 1000000);
}

static int backlight_level_now(void)
{
	int raw;

	pthread_mutex_lock(&backlight_mx);
	raw = px2bl_level_now(&backlight);
	pthread_mutex_unlock(&backlight_mx);
	return raw;
}

static void backlight_level(int raw)
{
	pthread_mutex_lock(&backlight_mx);
	px2bl_level(&backlight, raw);
	pthread_mutex_unlock(&backlight_mx);
}

/* The light, while off: what its files read (px2bl_watch), from each look at
 * the buttons */
static void backlight_watch(void)
{
	pthread_mutex_lock(&backlight_mx);
	px2bl_watch(&backlight, backlight_ms(), stderr);
	pthread_mutex_unlock(&backlight_mx);
}

static int mixer_fd = -1;
static int cur_vol = -1, cur_bright = -1;

static void write_file(const char *path, const char *text)
{
	int fd = open(path, O_WRONLY | O_CLOEXEC);

	if (fd < 0) return;
	if (write(fd, text, strlen(text)) < 0) { /* best effort */ }
	close(fd);
}

static int read_int(const char *path)
{
	char buf[16];

	return file_head(path, buf, sizeof buf) > 0 ? atoi(buf) : -1;
}

static void ctl_write(const char *name, long raw)
{
	struct px_ctl_elem_value c;

	if (mixer_fd < 0) return;
	memset(&c, 0, sizeof c);
	c.id.iface = 2;                                 /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)c.id.name, sizeof c.id.name, "%s", name);
	/* Both channels: one written alone reads as a balance problem. */
	c.value.integer.value[0] = raw;
	c.value.integer.value[1] = raw;
	if (ioctl(mixer_fd, PX_CTL_ELEM_WRITE, &c) < 0)
		fprintf(stderr, "settings: mixer rejected '%s' = %ld\n", name, raw);
}

/* The H616 codec's route, closed once after the mixer opens and never
 * again: the DAC switch on, the line out at the unit's own -19.5 dB and the
 * speaker pin connected, so the DAC's level reaches LINEOUT and the speaker.
 * The DAC switch is a register-backed DAPM mixer switch the driver never
 * initialises: the unit read it on, but a reset state of 0 would silence the
 * speaker however the volume keys moved. A rejection is logged by ctl_write
 * and the level is still written. */
static void sp_audio_route(void)
{
	ctl_write(RG35XXSP_DAC_SWITCH_CTL, RG35XXSP_DAC_SWITCH_EN);
	ctl_write(RG35XXSP_LINEOUT_CTL, RG35XXSP_LINEOUT_VOL);
	ctl_write(RG35XXSP_LINEOUT_SWITCH_CTL, RG35XXSP_LINEOUT_EN);
	ctl_write(RG35XXSP_SPEAKER_CTL, RG35XXSP_SPEAKER_EN);
}

static void apply_volume(int v)
{
	long raw = sp_gain_raw(v);

	cur_vol = v;
	ctl_write(GAIN_CTL, raw);
	ctl_write(USB_CTL, sp_usb_raw(v));
}

/* alsa-lib makes the USB control itself the first time something plays
 * through a DAC, at 0 dB, the loudest there is. Made here first, before MP4
 * or a game can play, it is kept as it is, at the player's level. It has to
 * be the shape alsa-lib checks for, or it is replaced: two channels, 0-255,
 * and a dB scale. A control added by hand stays until the next boot, so a
 * restart finds it there. */
static void usb_volume_create(void)
{
	struct px_ctl_elem_info info;
	unsigned int tlv[6];

	if (mixer_fd < 0) return;
	memset(&info, 0, sizeof info);
	info.id.iface = 2;                              /* SNDRV_CTL_ELEM_IFACE_MIXER */
	snprintf((char *)info.id.name, sizeof info.id.name, "%s", USB_CTL);
	if (ioctl(mixer_fd, PX_CTL_ELEM_INFO, &info) == 0) return;
	info.type   = 2;                                /* SNDRV_CTL_ELEM_TYPE_INTEGER */
	info.access = 0x3 | 0x20;                       /* READWRITE, TLV_WRITE */
	info.count  = 2;
	info.owner  = 1;                                /* one element, on adding */
	info.value.integer.max = USB_RAW_MAX;
	if (ioctl(mixer_fd, PX_CTL_ELEM_ADD, &info) < 0) {
		fprintf(stderr, "settings: could not add '%s'\n", USB_CTL);
		return;
	}
	tlv[0] = info.id.numid;
	tlv[1] = 4 * sizeof tlv[0];
	tlv[2] = 1;                                     /* SNDRV_CTL_TLVT_DB_SCALE */
	tlv[3] = 2 * sizeof tlv[0];
	tlv[4] = (unsigned int)USB_DB_MIN;
	tlv[5] = USB_DB_STEP;
	if (ioctl(mixer_fd, PX_CTL_TLV_WRITE, tlv) < 0)
		fprintf(stderr, "settings: no dB scale for '%s'\n", USB_CTL);
	/* The kernel locks a control added by hand to whoever added it, for as
	 * long as they hold the card open, and this holds it open for good: a
	 * game's volume presses, written by Diatom, were refused until the menu
	 * had the launcher write the level (seen 2026-10-05). */
	if (ioctl(mixer_fd, PX_CTL_ELEM_UNLOCK, &info.id) < 0)
		fprintf(stderr, "settings: could not unlock '%s'\n", USB_CTL);
	/* Added at 0, silence: the middle until a level is known. */
	ctl_write(USB_CTL, sp_usb_raw(VOL_MAX / 2));
}

/* MENU > Display > Screen Colors as the table carries them (panelgamma.h),
 * Standard until plat_settings_init reads the saved ones */
static panelgamma_color screen_color;

/* /dev/disp, for the sunxi display's own gamma table. The SP's display is
 * the DE33's through sun4i-drm, which carries no DRM GAMMA_LUT property (the
 * Pixel 2's VOP path); a kernel with CONFIG_VIDEO_SUNXI and its node makes
 * the table, and plat_screen_colors_present holds the menu rows to it. */
static int gamma_disp_fd = -1;

/* The table for the Screen Colors and Night Mode, at the panel's own pixels
 * (the sunxi table is not per brightness: every rung here is over
 * PANELGAMMA_FLOOR). Only while this process holds the display - at the start
 * the splash still does, and take_from_splash sets it then. */
static void display_gamma(const char *when)
{
	int raw, n;

	if (gamma_disp_fd < 0) return;
	raw = backlight_level_now();
	n = panelgamma_sunxi_apply(gamma_disp_fd, &screen_color) == 0 ? 1 : -1;
	if (n > 0)
		fprintf(stderr, "video: the display's gamma table set for brightness %d, %s\n",
		        raw, when);
	else if (n < 0)
		fprintf(stderr, "video: could not set the display's gamma table for brightness %d, "
		        "%s\n", raw, when);
}

/* The kept colors (night 0) and Night Mode as kept, with its nights about
 * now (src/nightmode.h): what the file says. Night Warmth's list shows its
 * cursor's warmth meanwhile (night_preview), which nothing else sees. */
static panelgamma_color screen_kept;
static night_cfg        night_kept;
static panelgamma_night night_sched;
static int              night_preview;
static time_t           night_looked, night_planned;

/* The colors and Night Mode for the other two writers, Diatom and portkeys,
 * which read the file each time they take the display (panelgamma.h), and
 * look at the nights in it once a second: the kept ones only, never a
 * preview */
static void screen_colors_share(void)
{
	if (panelgamma_screen_write(PANELGAMMA_COLOR_FILE, &screen_kept, &night_sched) != 0)
		fprintf(stderr, "settings: could not write %s\n", PANELGAMMA_COLOR_FILE);
}

/* The warmth on the display at `now`: the list's cursor's, or the kept
 * Night Mode's */
static int night_now(time_t now)
{
	return night_preview > 0 ? night_preview : night_preview < 0 ? 0
	     : panelgamma_night_at(&night_sched, (long long)now);
}

/* Night Mode's nights about `now` in this zone, and the file written again
 * when they are not the ones it has (or always, with `force`) */
static void night_plan(time_t now, bool force)
{
	panelgamma_night s;

	night_schedule(&night_kept, now, &s);
	night_planned = now;
	if (!force && !memcmp(&s, &night_sched, sizeof s)) return;
	night_sched = s;
	screen_colors_share();
}

/* Saturation: the BCSH block's knob on each of the PX30's two display
 * controllers (plastron's kernel patch 9-px2-px30-vop-bcsh-saturation),
 * 256 the picture as drawn: 5% a step, 128 (half) at -10 to 384 (one and a
 * half) at +10. The panel's is the VOP-B; the VOP-L, where it is bound (not
 * on the Pixel 2, seen 2026-11-16), takes the same value in its own units.
 * Kept by the kernel for every program after. A register write: no blink. */
#define SCREEN_SATURATION_FILE "/sys/devices/platform/ff460000.vop/saturation"
#define SCREEN_SATURATION_LIT  "/sys/devices/platform/ff470000.vop/saturation"
static int screen_saturation_on = 0;   /* the step on the knob now */

/* The SP has no stick of any kind, so there is no gain to calibrate: the
 * joypad's sysfs has no such directory whether or not its driver is built */
bool plat_stick_tuning_here(void)
{
	return false;
}

/* Screen Colors' and Night Mode's table is the sunxi one, and this kernel may
 * not have its node: mainline sun4i-drm has no DRM GAMMA_LUT and
 * CONFIG_VIDEO_SUNXI is off, so /dev/disp is absent. The menu asks this
 * (src/profile.c) and hides the rows rather than offering controls that do
 * nothing; a kernel that provides the node makes them appear, and the port
 * writes the same table at the panel's own pixels. */
bool plat_screen_colors_present(void)
{
	return rg35xxsp_screen_colors_at("/dev/disp");
}

bool plat_screen_saturation_here(void)
{
	return access(SCREEN_SATURATION_FILE, W_OK) == 0;
}

static void screen_saturation_apply(int step)
{
	char text[8];

	step = clampi(step, -SCREEN_COLORS_RANGE, SCREEN_COLORS_RANGE);
	if (step == screen_saturation_on || access(SCREEN_SATURATION_FILE, W_OK) != 0) return;
	snprintf(text, sizeof text, "%d\n", 256 + 256 * 5 * step / 100);
	write_file(SCREEN_SATURATION_FILE, text);
	write_file(SCREEN_SATURATION_LIT, text);
	screen_saturation_on = step;
}

/* The table wanted, and when one was last loaded: a load waits out
 * SCREEN_COLORS_GAP_MS after the last (platform.h) */
static panelgamma_color screen_want;
static bool screen_held;
static Uint32 screen_loaded_at;

static void screen_colors_load(void)
{
	screen_color = screen_want;
	screen_held = false;
	screen_loaded_at = SDL_GetTicks();
	display_gamma("Screen Colors");
}

void plat_screen_colors_tick(bool now)
{
	if (screen_held && (now || SDL_GetTicks() - screen_loaded_at >= SCREEN_COLORS_GAP_MS))
		screen_colors_load();
}

void plat_screen_colors(const screen_colors *c, bool keep)
{
	panelgamma_color want = { c->temp, c->tint, c->contrast, c->gamma, 0, 0 };

	panelgamma_color_clamp(&want);
	if (keep) {
		screen_kept = want;
		screen_colors_share();
	}
	screen_saturation_apply(c->saturation);
	want.night = night_now(time(NULL));
	want.lift = screen_want.lift;   /* the brightness boost's, kept across */
	screen_want = want;
	screen_held = memcmp(&want, &screen_color, sizeof want) != 0;
	plat_screen_colors_tick(false);
}

/* The brightness boost's lift (src/levels.c, DESIGN.md 11.6): on the
 * display's table with the player's colors, at once - the step's one-frame
 * blink on the Pixel 2, none on the Brick, whose table loads at vblank */
void plat_brightness_lift(int lift)
{
	if (lift < 0) lift = 0;
	if (lift > PANELGAMMA_LIFT_MAX) lift = PANELGAMMA_LIFT_MAX;
	if (screen_want.lift == lift) return;
	screen_want.lift = lift;
	screen_held = memcmp(&screen_want, &screen_color, sizeof screen_want) != 0;
	plat_screen_colors_tick(true);
}

/* The warmth wanted now on the display, loaded at once (`at_once`: a kept
 * change, or the hour) or after the gap (the list's cursor running) */
static void night_want(bool at_once)
{
	screen_want.night = night_now(time(NULL));
	screen_held = memcmp(&screen_want, &screen_color, sizeof screen_want) != 0;
	plat_screen_colors_tick(at_once);
}

void plat_night(const struct night_cfg *n)
{
	night_kept = *n;
	night_cfg_clamp(&night_kept);
	night_preview = 0;
	night_plan(time(NULL), true);
	night_want(true);
	fprintf(stderr, "night: Night Mode %s, warmth %d, %02d:%02d to %02d:%02d\n",
	        night_mode_id(night_kept.mode), night_kept.warmth, night_kept.from / 60,
	        night_kept.from % 60, night_kept.until / 60, night_kept.until % 60);
}

void plat_night_preview(int warmth)
{
	night_preview = warmth < 0 ? -1 : warmth > PANELGAMMA_NIGHT_MAX ? PANELGAMMA_NIGHT_MAX : warmth;
	night_want(false);
}

bool plat_night_tick(void)
{
	time_t now = time(NULL);
	int w;

	if (now == night_looked) return false;
	night_looked = now;
	/* The nights again each minute, at once when the clock went back or
	 * the first night in the file ended: a zone chosen in Date & Time, the
	 * time set by hand, and the next night written for the other two */
	if (now - night_planned >= 60 || now < night_planned ||
	    (night_sched.n > 0 && (long long)now >= night_sched.until[0]))
		night_plan(now, false);
	w = night_now(now);
	if (w == screen_want.night) return false;
	night_want(true);
	fprintf(stderr, "night: Night Mode %s\n", w ? "on" : "off");
	return true;
}

static void apply_brightness(int b)
{
	cur_bright = b;
	backlight_level(bright_ladder[b]);
	display_gamma("a brightness step");
}

static void levels_save(void)
{
	db_set_int(db_dev(), "volume", cur_vol);
	db_set_int(db_dev(), "brightness", cur_bright);
}

void plat_settings_init(void)
{
	int v, b, raw;

	mixer_fd = open("/dev/snd/controlC0", O_RDWR | O_CLOEXEC);
	if (mixer_fd < 0) fprintf(stderr, "settings: no /dev/snd/controlC0\n");
	gamma_disp_fd = open("/dev/disp", O_RDWR | O_CLOEXEC);
	if (gamma_disp_fd < 0)
		fprintf(stderr, "video: no /dev/disp; Screen Colors have no table\n");
	/* The codec's route before any level: the DAC switch, the line out and
	 * the speaker pin, so the volume keys move a level that is heard */
	sp_audio_route();

	/* The player's last choice wins, as on the Brick; failing that, whatever
	 * the panel is already at, to the nearest rung. */
	v = db_get_int(db_dev(), "volume", -1);
	b = db_get_int(db_dev(), "brightness", -1);
	/* A position kept before 1.0.6 is on the old ladder, 17 at the bottom:
	 * moved once to the new rung nearest its light, or every player would
	 * start 1.0.6 two rungs darker, under the floor. "brightness_ladder" says
	 * the kept position is on this one, so it moves only the once. Only
	 * where the levels header has 1.0.5's ladder (LADDER_105): a handheld
	 * that never ran 1.0.5 has none. */
#ifdef LADDER_105
	if (db_get_int(db_dev(), "brightness_ladder", 0) < 2) {
		if (b >= 0) {
			int to = px2_bright_from_105(b);

			fprintf(stderr, "settings: brightness kept as rung %d of 1.0.5's ladder (%d); "
			        "now rung %d (%d)\n", b, bright_ladder_105[clampi(b, 0, BRIGHT_MAX)],
			        to, bright_ladder[to]);
			b = to;
			db_set_int(db_dev(), "brightness", b);
		}
		db_set_int(db_dev(), "brightness_ladder", 2);
	}
#endif
	/* 0 is a launcher stopped with the light off (plat_backlight), no rung */
	if (b < 0 && (raw = read_int(BACKLIGHT)) > 0) {
		int i;

		b = 0;
		for (i = 1; i <= BRIGHT_MAX; i++)
			if (abs(bright_ladder[i] - raw) < abs(bright_ladder[b] - raw)) b = i;
	}
	/* The H616 codec's reset is silence, so the SP's first volume is a
	 * named position, not the codec's own (rg35xxsp_levels.h); its first
	 * brightness is 8% of the panel, not the ladder's middle rung, which
	 * would be 16.5% */
	cur_vol    = v >= 0 ? clampi(v, 0, VOL_MAX)    : RG35XXSP_VOL_DEFAULT;
	cur_bright = b >= 0 ? clampi(b, 0, BRIGHT_MAX) : RG35XXSP_BRIGHT_DEFAULT;
	/* Screen Colors before the first table: written to the file even when
	 * Standard, so a launcher started again in the same boot leaves no
	 * older line for Diatom to read */
	screen_color.temp = db_get_int(db_dev(), "screen_temp", 0);
	screen_color.tint = db_get_int(db_dev(), "screen_tint", 0);
	screen_color.contrast = db_get_int(db_dev(), "screen_contrast", 0);
	screen_color.gamma = db_get_int(db_dev(), "screen_gamma", 0);
	panelgamma_color_clamp(&screen_color);
	screen_kept = screen_color;
	/* Night Mode's, and the file with both, before the first table */
	night_kept = night_load();
	night_plan(time(NULL), true);
	screen_color.night = night_now(time(NULL));
	screen_want = screen_color;
	/* Written whatever the knob holds: a launcher started again keeps
	 * nothing of the last one's (screen_saturation_on starts at 0) */
	screen_saturation_on = SCREEN_COLORS_RANGE + 1;
	screen_saturation_apply(db_get_int(db_dev(), "screen_saturation", 0));
	usb_volume_create();
	if (cur_vol >= 0) apply_volume(cur_vol);
	apply_brightness(cur_bright);
	/* Lit, whatever the launcher before this one left: it turns the light off
	 * for MP4's lock and for the shelf on the charger (src/chargedark.h),
	 * and one killed in either kept the panel dark until the next boot. */
	plat_backlight(true, "start");
}

/*
 * Black on the panel before the light goes off (plat_backlight, below).
 * r00zxx's Pixel 2 kept MP4's lock screen up at its lowest light on
 * 1.1.1-rc.4, with bl_power 4 and brightness 0 both written
 * (pixel2_backlight.h says what is known), where mine goes black. The panel
 * kept its last frame, the lock screen, and whatever still lit it showed it.
 * A black frame first leaves a light that stays faintly on nothing to show:
 * this panel is black where its pixels are. Only from the drawing thread
 * with the display ours, and only as it goes dark. The screens that light it
 * again draw their frame first (MP4's lock and the shelf's lock), or show
 * black for the pass before their next frame (the charger's, File
 * Transfer's). The level is untouched, so what the light comes back to is
 * the player's, as before.
 */
static void show_black(void)
{
	SDL_Texture *target = SDL_GetRenderTarget(ren);
	Uint8 r, g, b, a;

	SDL_GetRenderDrawColor(ren, &r, &g, &b, &a);
	SDL_SetRenderTarget(ren, NULL);
	SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
	SDL_RenderClear(ren);
	SDL_RenderPresent(ren);
	SDL_SetRenderTarget(ren, target);
	SDL_SetRenderDrawColor(ren, r, g, b, a);
}

/* Off and back on at the same level: bl_power, the backlight's own switch,
 * and the brightness at 0 with it, the level kept to come back to
 * (src/device/pixel2_backlight.h, which says why both). MP4's pocket lock,
 * the shelf's dark screen on the charger (src/chargedark.h), and the rest.
 *
 * Each change is said in the log, at CLOCK_MONOTONIC ms and with who asked,
 * with what the backlight says back, or why the write failed. Two testers'
 * Pixel 2s (1.1.0, 1.1.1-rc.1 and rc.3) kept the light on where the
 * launcher had turned it off: MP4's lock showed its clock stopped, and the
 * shelf on the charger never went dark and took the next press to light
 * it, which then did nothing else. rc.3's lines said bl_power read 4 after
 * the write, but not when, so they could not tell a light that never went
 * off from one a press lit again. The watchdog calls this from its own
 * thread, hence the lock (backlight_mx, above). */
static void clocks_line(bool dark);

void plat_backlight(bool on, const char *why)
{
	bool lit;

	pthread_mutex_lock(&backlight_mx);
	lit = backlight.lit != 0;
	pthread_mutex_unlock(&backlight_mx);
	if (!on && lit && ren && video_shown && display_held && !display_lost &&
	    video_thread_known && pthread_equal(pthread_self(), video_thread))
		show_black();
	pthread_mutex_lock(&backlight_mx);
	px2bl_set(&backlight, on, why, backlight_ms(), stderr);
	pthread_mutex_unlock(&backlight_mx);
	if (on != lit) clocks_line(!on);
}

/* The CPU's clock as the light goes off and comes on again: the launcher's
 * sound stops with the screen dark, so plastron's ondemand (S01governor) falls
 * to its lowest step, and the two lines a dark spell writes say where it was.
 * The SP has no DMC node, so the DDR's rate is not the launcher's to set. */
#define CPUFREQ "/sys/devices/system/cpu/cpu0/cpufreq/"

static void clocks_line(bool dark)
{
	char buf[32];
	long cpu_switches = file_head(CPUFREQ "stats/total_trans", buf, sizeof buf) > 0
	                    ? strtol(buf, NULL, 10) : -1;
	int cpu = read_int(CPUFREQ "scaling_cur_freq");

	fprintf(stderr, "clocks: %s, the CPU at %d MHz, %ld CPU switches so far\n",
	        dark ? "dark" : "lit", cpu > 0 ? cpu / 1000 : -1, cpu_switches);
}

void plat_backlight_dim(bool dim)
{
	if (cur_bright < 0) return;
	/* Dim is the backlight's floor, and a rung under it stays as it is: its
	 * table is already on the display, and the floor would be brighter */
	backlight_level(dim && bright_ladder[cur_bright] > PANELGAMMA_FLOOR ? PANELGAMMA_FLOOR
	                                                                    : bright_ladder[cur_bright]);
}

void plat_display_plain(void)
{
	int n;

	if (drm_fd < 0 || !display_held) return;
	/* Saturation too: the program after this one sees the panel plain */
	screen_saturation_apply(0);
	n = panelgamma_clear(drm_fd);
	if (n > 0)
		fprintf(stderr, "video: the display's gamma table emptied for the program after this one\n");
	else if (n < 0)
		fprintf(stderr, "video: could not empty the display's gamma table\n");
}

/* The H616 codec is card 0, so a card 1 that has a USB id is a USB-C DAC: the
 * port follows its ID pin and can be a host, and the kernel's USB audio driver
 * adds it. One stat, asked each time the output is decided. */
bool plat_usb_audio_present(void)
{
	return access("/proc/asound/card1/usbid", F_OK) == 0;
}

/* Files over the USB cable: plastron gives usb0 this address and hands the
 * computer one of its own (S40usbgadget), so the screen shows the same thing
 * every time. The SP has no usb_role switch: whether a computer is on the
 * cable is its two board facts, the AXP717's VBUS and usb0's carrier
 * (rg35xxsp_usb.h and rg35xxsp_usb.c, where plat_cable_link is), so the
 * screen's browser row and File Transfer ask the same answer the launcher's
 * probe gives. */
#include "usbport.h"     /* the port's policy: plat_usb_port */

const char *plat_cable_addr(void) { return CABLE_ADDR; }

/* What is on the port, from the PHY's extcon (phy-rockchip-inno-usb2): its
 * charger detection marks a computer's port SDP or CDP and a wall charger
 * DCP, with or without the gadget bound, and USB-HOST is the ID pin of a host
 * cable. Every extcon's "state" is read, lines like "SDP=1". */
static void link_setup(void);

/* A computer on the cable, told apart the way the Brick tells one: the
 * AXP717's VBUS says a cable is in, a charger or a computer, and only a
 * computer resets and configures a device, so the gadget is bound at the plug
 * and a host's reset, address or configuration in RG35XXSP_USB_PROBE_MS is a
 * computer. Binding at VBUS (not when File Transfer opens) is what makes
 * usb0's carrier appear as the host enumerates, so the cable link can be
 * VBUS and carrier. The probe's binding is not usblink's (sp_usb.link_on is),
 * so usblink letting the link go never ends a probe before the host has had
 * its time. rg35xxsp_usb.h says each state; src/device/rg35xxsp_usb.c holds
 * the files. */
usb_peer plat_usb_peer(void)
{
	bool bind, unbind;
	int was = sp_usb.plug;
	usb_peer peer;

	link_setup();
	gadget_pump();
	peer = rg35xxsp_usb_step(&sp_usb, rg35xxsp_vbus_now(), rg35xxsp_host_seen(),
	                         plat_now_ms(), &bind, &unbind);
	if (bind) {
		if (!gadget_link(1)) fprintf(stderr, "usb: the gadget would not bind to probe the cable\n");
	} else if (unbind) {
		gadget_link(0);
	}
	if (was != sp_usb.plug) {
		if (sp_usb.plug == RG35XXSP_PLUG_COMPUTER)
			fprintf(stderr, "usb: a computer on the cable (it reset the bus in %u ms)\n",
			        plat_now_ms() - sp_usb.t0);
		else if (sp_usb.plug == RG35XXSP_PLUG_CHARGER)
			fprintf(stderr, "usb: a charger on the cable (no reset in %u ms)\n",
			        RG35XXSP_USB_PROBE_MS);
		else if (sp_usb.plug == RG35XXSP_PLUG_OUT && was == RG35XXSP_PLUG_COMPUTER)
			fprintf(stderr, "usb: the cable came out\n");
	}
	return peer;
}

/* The gadget plastron's S40usbgadget makes, bound to the controller by
 * writing its name into UDC, and let go by writing nothing. S40usbgadget
 * binds it at boot only in Developer Mode (usblink.h). */
#define GADGET_UDC "/sys/kernel/config/usb_gadget/px2/UDC"
/* The computer's address on the link, the one udhcpd gives (udhcpd.conf) */
#define CABLE_PEER "10.42.0.2"

static bool dhcpd_running(void);

/* usb0 up, with 10.42.0.1/30 and udhcpd, as S40usbgadget does at boot. The
 * kernel registers NCM's usb0 only when the gadget is first bound, so on a
 * release image, which binds nothing at boot, S40usbgadget's
 * "ip link set usb0 up", address and udhcpd all failed: no usb0 yet. Bound
 * later for File Transfer, usb0 came up down, with no address, so NCM never
 * told the computer it was connected (a Mac's en8 "inactive", the steps'
 * "no driver" hint). Only what is missing is done: an address already there
 * is left alone, never flushed. */
/* Whether cable_netdev_up has work: usb0 down, or up with no address. Two
 * small reads, for the main thread (the work is the network thread's). */
static bool netdev_missing(void)
{
	char buf[32];
	unsigned long flags = 0;
	struct ifreq ifr;
	int fd;
	ssize_t got;
	bool has;

	if ((fd = open("/sys/class/net/usb0/flags", O_RDONLY | O_CLOEXEC)) < 0) return false;
	got = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (got > 0) { buf[got] = '\0'; flags = strtoul(buf, NULL, 16); }
	if (!(flags & 1)) return true;             /* IFF_UP */
	if ((fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) < 0) return false;
	memset(&ifr, 0, sizeof ifr);
	snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "usb0");
	ifr.ifr_addr.sa_family = AF_INET;
	has = ioctl(fd, SIOCGIFADDR, &ifr) == 0;
	close(fd);
	return !has;
}

static bool cable_joining(void);

static void cable_netdev_up(void)
{
	char buf[32];
	unsigned long flags = 0;
	int fd;
	ssize_t got;

	/* The Link Cable's joiner: the other one is 10.42.0.1 (plat_cable_join) */
	if (cable_joining()) {
		fprintf(stderr, "usb: usb0's address left off: the Link Cable joins over the cable\n");
		return;
	}
	if ((fd = open("/sys/class/net/usb0/flags", O_RDONLY | O_CLOEXEC)) < 0) return;
	got = read(fd, buf, sizeof buf - 1);
	close(fd);
	if (got > 0) { buf[got] = '\0'; flags = strtoul(buf, NULL, 16); }
	if (!(flags & 1)) {                        /* IFF_UP */
		char *argv[] = { "/sbin/ip", "link", "set", "usb0", "up", NULL };

		fprintf(stderr, "usb: usb0 was down, up (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
	if ((fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) >= 0) {
		struct ifreq ifr;
		bool has;

		memset(&ifr, 0, sizeof ifr);
		snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "usb0");
		ifr.ifr_addr.sa_family = AF_INET;
		has = ioctl(fd, SIOCGIFADDR, &ifr) == 0;
		close(fd);
		if (!has) {
			char *argv[] = { "/sbin/ip", "addr", "add", "10.42.0.1/30", "brd", "+",
			                 "dev", "usb0", NULL };

			fprintf(stderr, "usb: usb0 had no address, 10.42.0.1/30 (%d)\n",
			        spawn_capture(argv, NULL, 0, 3));
		}
	}
	if (!dhcpd_running() && access("/etc/udhcpd.conf", R_OK) == 0) {
		char *argv[] = { "/usr/sbin/udhcpd", "/etc/udhcpd.conf", NULL };

		fprintf(stderr, "usb: udhcpd started for the cable (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
}

/* The cable's network, brought up off the main thread: cable_netdev_up's ip
 * and udhcpd (spawn_capture, up to 3 s each) after a new bind and whenever
 * plat_cable_sense finds something missing, and udhcpd started again when it
 * died. A thread that takes each ask once; asks while it works are one more
 * turn, not one each. */
enum { NET_UP = 1, NET_DHCPD = 2, NET_DROP = 4 };
static pthread_mutex_t net_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  net_cv = PTHREAD_COND_INITIALIZER;
static unsigned        net_asked;
static bool            net_thread;
static bool            net_joining;   /* plat_cable_join's, under net_mx */

static bool cable_joining(void)
{
	bool j;

	pthread_mutex_lock(&net_mx);
	j = net_joining;
	pthread_mutex_unlock(&net_mx);
	return j;
}

/* usb0's 10.42.0.1 taken off, for the Link Cable's joiner (plat_cable_join):
 * the gadget's netdev stays registered after any bind since the start, and
 * its address with it, link down or not, so the kernel keeps 10.42.0.1 a
 * local address and the joiner's hello to the other one's 10.42.0.1 would
 * be delivered here */
static void cable_addr_drop(void)
{
	struct ifreq ifr;
	char have[INET_ADDRSTRLEN] = "";
	int fd;

	if (access("/sys/class/net/usb0", F_OK) != 0) {
		fprintf(stderr, "usb: no usb0 here: no cable address in the Link Cable's way\n");
		return;
	}
	if ((fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) >= 0) {
		memset(&ifr, 0, sizeof ifr);
		snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "usb0");
		ifr.ifr_addr.sa_family = AF_INET;
		if (ioctl(fd, SIOCGIFADDR, &ifr) == 0)
			inet_ntop(AF_INET, &((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr, have, sizeof have);
		close(fd);
	}
	if (strcmp(have, CABLE_ADDR)) {
		fprintf(stderr, "usb: usb0 has %s: no cable address in the Link Cable's way\n", have[0] ? have : "no address");
		return;
	}
	{
		char *argv[] = { "/sbin/ip", "addr", "del", CABLE_ADDR "/30", "dev", "usb0", NULL };

		fprintf(stderr, "usb: usb0's %s off while the Link Cable joins over the cable (%d)\n", CABLE_ADDR,
		        spawn_capture(argv, NULL, 0, 3));
	}
}

static void dhcpd_again(void)
{
	if (!dhcpd_running() && access("/etc/udhcpd.conf", R_OK) == 0) {
		char *argv[] = { "/usr/sbin/udhcpd", "/etc/udhcpd.conf", NULL };

		fprintf(stderr, "usb: udhcpd was not running, started again (%d)\n",
		        spawn_capture(argv, NULL, 0, 3));
	}
}

static void *net_run(void *arg)
{
	(void)arg;
	pthread_mutex_lock(&net_mx);
	for (;;) {
		unsigned what;

		while (!net_asked) pthread_cond_wait(&net_cv, &net_mx);
		what = net_asked;
		net_asked = 0;
		pthread_mutex_unlock(&net_mx);
		if (what & NET_DROP) cable_addr_drop();
		if (what & NET_UP) cable_netdev_up();
		if (what & NET_DHCPD) dhcpd_again();
		pthread_mutex_lock(&net_mx);
	}
	return NULL;
}

static void net_ask(unsigned what)
{
	pthread_mutex_lock(&net_mx);
	if (!net_thread) {
		pthread_t t;

		net_thread = pthread_create(&t, NULL, net_run, NULL) == 0;
		if (net_thread) pthread_detach(t);
	}
	net_asked |= what;
	pthread_cond_signal(&net_cv);
	pthread_mutex_unlock(&net_mx);
	if (!net_thread) {                       /* no thread: here, as before */
		if (what & NET_DROP) cable_addr_drop();
		if (what & NET_UP) cable_netdev_up();
		if (what & NET_DHCPD) dhcpd_again();
	}
}

static void after_bind(void) { net_ask(NET_UP); }

/* The gadget's link (gadget.h): asked for and never waited on; its writes
 * in hwput's child */
static void link_setup(void)
{
	static bool done;

	if (done) return;
	done = true;
	gadget_init(&(gadget_cfg){ NULL, "/sys/class/udc", GADGET_UDC, NULL, "usb0", CABLE_PEER, true,
	                           after_bind, plat_now_ms });
}

/* usblink's link: -1 asks what usblink set, never the probe's binding, so
 * the probe is left alone (the Brick's link_on, src/device/brick.c) */
bool plat_usb_link(int op)
{
	link_setup();
	if (op < 0) return sp_usb.link_on;
	sp_usb.link_on = gadget_link(op);
	return sp_usb.link_on;
}

int plat_usb_configured(void)
{
	link_setup();
	gadget_pump();
	return gadget_configured();
}

/* File Transfer's steps over the cable (linksteps.h), from the device's own
 * files: the controller's state, usb0's carrier, which comes on when the
 * computer's network driver selects NCM's data interface (a Windows computer
 * with no driver for it takes the device, "configured", and never does), and
 * the neighbour table. udhcpd gives the computer 10.42.0.2 (/etc/udhcpd.conf;
 * the computer's side of the link has a fixed MAC address, so it is the same
 * one every plug), and a datagram to it makes the kernel ask for it by ARP:
 * a computer that took the address answers, whatever its firewall says. */

/* udhcpd, which S40usbgadget starts at boot, is the computer's only way to
 * an address: one that died leaves every computer on the cable without one
 * until a restart. Looked for by name in /proc. */
static bool dhcpd_running(void)
{
	DIR *d = opendir("/proc");
	struct dirent *e;
	bool found = false;

	if (!d) return true;                 /* cannot tell: leave it */
	while (!found && (e = readdir(d))) {
		char path[300], comm[32] = "";
		int fd;
		ssize_t got;

		if (e->d_name[0] < '1' || e->d_name[0] > '9') continue;
		snprintf(path, sizeof path, "/proc/%s/comm", e->d_name);
		if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) continue;
		got = read(fd, comm, sizeof comm - 1);
		close(fd);
		if (got > 0) comm[got] = '\0';
		found = !strncmp(comm, "udhcpd\n", 7);
	}
	closedir(d);
	return found;
}

static bool read_small(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	ssize_t got;

	if (fd < 0) return false;
	got = read(fd, buf, n - 1);
	close(fd);
	if (got < 0) got = 0;
	buf[got] = '\0';
	return got > 0;
}

bool plat_cable_sense(link_sense *o)
{
	static unsigned asked_at, dhcpd_at, netdev_at;
	char buf[2048];
	DIR *d;
	struct dirent *e;
	unsigned now = plat_now_ms();

	memset(o, 0, sizeof *o);
	o->computer = plat_usb_peer() == USB_PEER_COMPUTER;
	/* A computer whose port took the sink side gives no power, so the PHY
	 * sees no computer: usbrole says something waits for power */
	if (!o->computer) {
		usb_power p;

		o->waits = plat_usb_power(&p) && usbpower_waits(&p);
	}
	if (o->computer && (d = opendir("/sys/class/udc"))) {
		while ((e = readdir(d))) {
			char path[300];

			if (e->d_name[0] == '.') continue;
			snprintf(path, sizeof path, "/sys/class/udc/%s/state", e->d_name);
			if (read_small(path, buf, sizeof buf) && link_udc_configured(buf)) o->configured = true;
		}
		closedir(d);
	}
	/* A gadget bound before this launcher (or by an older one) with usb0
	 * left down: brought up here too, every 2 s at most */
	if (o->configured && (!netdev_at || now - netdev_at >= 2000u)) {
		netdev_at = now ? now : 1;
		if (netdev_missing()) net_ask(NET_UP);
	}
	o->carrier = o->configured &&
	             read_small("/sys/class/net/usb0/carrier", buf, sizeof buf) && buf[0] == '1';
	if (!o->carrier) return true;
	o->address = read_small("/proc/net/arp", buf, sizeof buf) &&
	             link_arp_complete(buf, "usb0", NULL, 0);
	/* No address yet: udhcpd started again if it is gone, every 5 s at most */
	if (!o->address && (!dhcpd_at || now - dhcpd_at >= 5000u)) {
		dhcpd_at = now ? now : 1;
		net_ask(NET_DHCPD);
	}
	if (!o->address && (!asked_at || now - asked_at >= 1000u)) {
		int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);

		asked_at = now ? now : 1;
		if (fd >= 0) {
			struct sockaddr_in to;

			memset(&to, 0, sizeof to);
			to.sin_family = AF_INET;
			to.sin_port = htons(9);                /* discard */
			inet_pton(AF_INET, CABLE_PEER, &to.sin_addr);
			setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, "usb0", 5);
			if (sendto(fd, "", 0, MSG_DONTWAIT, (struct sockaddr *)&to, sizeof to) < 0) { }
			close(fd);
		}
	}
	return true;
}

/* plastron's usbrole: its state, USB Accessory and the setting (usbpower.h) */
#define USBROLE_RUN "/run/usbrole"

bool plat_usb_power(usb_power *out) { return usbpower_read(USBROLE_RUN, out); }

bool plat_usb_power_grant(unsigned plug)
{
	bool ok = usbpower_request(USBROLE_RUN, plug);

	fprintf(stderr, "usb: power the device on the port (plug %u)%s\n", plug, ok ? "" : ": not written");
	return ok;
}

bool plat_usb_power_mode(bool automatic)
{
	bool ok = usbpower_mode(USBROLE_RUN, automatic);

	fprintf(stderr, "usb: accessories %s%s\n", automatic ? "powered automatically" : "asked about",
	        ok ? "" : ": not written");
	return ok;
}

/* A phone's USB tethering (phonelink.h). The phone's network interface, by
 * its driver, renamed PHONELINK_IF while still down (the kernel gave it
 * "usb0" when that was free, and USB File Transfer's gadget needs that
 * name), brought up, and a lease asked of the phone's DHCP server once, as
 * Wi-Fi's is (plastron's wifi-dhcp): udhcpc stays and renews, its script
 * sets the address and a default route through the phone (whose internet the
 * handheld then has: the clock syncs, as on Wi-Fi). When the interface goes
 * (the cable out, tethering off), the client goes too. All that only with
 * `act` (the plug answered Phone); otherwise it is only looked at. A few
 * small reads; asked twice a second at most. */
#define PHONE_DHCP_PID "/var/run/udhcpc." PHONELINK_IF ".pid"

static pid_t phone_dhcp_running(void)
{
	char buf[16] = "";
	pid_t pid;

	if (!read_small(PHONE_DHCP_PID, buf, sizeof buf)) return 0;
	pid = (pid_t)atoi(buf);
	return pid > 0 && kill(pid, 0) == 0 ? pid : 0;
}

static void phone_dhcp_start(const char *ifname)
{
	pid_t pid = fork();

	if (pid < 0) return;
	if (pid == 0) {
		if (fork() == 0) {
			char *argv[] = { "/sbin/udhcpc", "-i", (char *)ifname, "-S", "-t", "10", "-T", "3",
			                 "-b", "-p", PHONE_DHCP_PID, NULL };
			int null = open("/dev/null", O_RDWR);

			if (null >= 0) { dup2(null, 1); dup2(null, 2); }
			execv(argv[0], argv);
			_exit(127);
		}
		_exit(0);
	}
	waitpid(pid, NULL, 0);
	fprintf(stderr, "usb: the phone's network %s: asking it for an address\n", ifname);
}

static bool netdev_up(const char *ifname)
{
	char path[96], buf[32];

	snprintf(path, sizeof path, "/sys/class/net/%s/flags", ifname);
	return read_small(path, buf, sizeof buf) && (strtoul(buf, NULL, 16) & 1);   /* IFF_UP */
}

bool plat_phone_link(bool act, char *ifname, size_t in, char *ip, size_t n)
{
	char names[16][IFNAMSIZ], drivers[16][32], name[IFNAMSIZ];
	const char *np[16], *dp[16];
	DIR *d = opendir("/sys/class/net");
	struct dirent *e;
	int count = 0, k, fd;

	if (ifname && in) ifname[0] = '\0';
	if (ip && n) ip[0] = '\0';
	while (d && count < 16 && (e = readdir(d))) {
		char path[300], link[256];
		ssize_t got;
		const char *base;

		if (e->d_name[0] == '.') continue;
		snprintf(names[count], sizeof names[count], "%.*s", IFNAMSIZ - 1, e->d_name);
		snprintf(path, sizeof path, "/sys/class/net/%s/device/driver", e->d_name);
		got = readlink(path, link, sizeof link - 1);
		link[got > 0 ? got : 0] = '\0';
		base = strrchr(link, '/');
		snprintf(drivers[count], sizeof drivers[count], "%.31s", base ? base + 1 : link);
		np[count] = names[count];
		dp[count] = drivers[count];
		count++;
	}
	if (d) closedir(d);
	if ((k = phonelink_pick(np, dp, count)) < 0) {
		pid_t pid = act ? phone_dhcp_running() : 0;

		if (pid) {
			kill(pid, SIGTERM);
			unlink(PHONE_DHCP_PID);
			fprintf(stderr, "usb: the phone's network went\n");
		}
		return false;
	}
	snprintf(name, sizeof name, "%s", names[k]);
	if (act && strcmp(name, PHONELINK_IF) && !netdev_up(name)) {
		char *argv[] = { "/sbin/ip", "link", "set", "dev", name, "name", PHONELINK_IF, NULL };
		int r = spawn_capture(argv, NULL, 0, 3);

		fprintf(stderr, "usb: the phone's network (%s, %s) renamed %s (%d)\n", name, drivers[k],
		        PHONELINK_IF, r);
		if (r == 0) snprintf(name, sizeof name, "%s", PHONELINK_IF);
	}
	if (act && !netdev_up(name)) {
		char *argv[] = { "/sbin/ip", "link", "set", name, "up", NULL };

		fprintf(stderr, "usb: the phone's network up (%d)\n", spawn_capture(argv, NULL, 0, 3));
	}
	if (act && !phone_dhcp_running()) phone_dhcp_start(name);
	if (ifname && in) snprintf(ifname, in, "%s", name);
	if (ip && n && (fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0)) >= 0) {
		struct ifreq ifr;

		memset(&ifr, 0, sizeof ifr);
		snprintf(ifr.ifr_name, sizeof ifr.ifr_name, "%s", name);
		ifr.ifr_addr.sa_family = AF_INET;
		if (ioctl(fd, SIOCGIFADDR, &ifr) == 0)
			inet_ntop(AF_INET, &((struct sockaddr_in *)&ifr.ifr_addr)->sin_addr, ip, (socklen_t)n);
		close(fd);
	}
	return true;
}

/* The Link Cable's joiner (usbpeer.h): usb0's 10.42.0.1 off, and kept off,
 * while it joins; back after, where the gadget is bound (Developer Mode) */
void plat_cable_join(bool on)
{
	pthread_mutex_lock(&net_mx);
	net_joining = on;
	pthread_mutex_unlock(&net_mx);
	if (on) {
		net_ask(NET_DROP);
	} else if (plat_usb_link(-1)) {
		fprintf(stderr, "usb: the Link Cable joins no more: usb0's address back\n");
		net_ask(NET_UP);
	}
}

/* The device on the port's bus is an iPhone (or an iPad): the bus's first
 * device, while the port is a host */
bool plat_usb_iphone(void)
{
	char v[16], prod[64];

	return read_small("/sys/bus/usb/devices/1-1/idVendor", v, sizeof v) &&
	       read_small("/sys/bus/usb/devices/1-1/product", prod, sizeof prod) &&
	       phonelink_is_iphone(v, prod);
}

/* The USB controller lets go of the cable and takes it again, so the computer
 * sees a new device plugged in, when the link needs it (cablefresh.h). Seen
 * 2026-10-08: the Mac dropped the Pixel as if unplugged while the controller
 * here went on saying "configured" and never offered itself again; a restart
 * was the only way back. Made every time File Transfer opened, it hung the
 * controller once over a link in use (2026-11-21), so only now when the
 * computer does not answer over it, or it is not whole. */
void plat_cable_reconnect(void)
{
	link_setup();
	gadget_fresh();
}

/* No mute switch on this device. */
bool plat_mute_poll(bool own_volume) { (void)own_volume; return false; }
bool plat_muted(void) { return false; }


int plat_volume_get(void)     { return cur_vol; }
int plat_brightness_get(void) { return cur_bright; }

/* A press of a level key: the bar on the screen. The SP has no side lights to
 * flash it too (the profile's side_lights is 0). */
static void say_level(bool volume, int val, int max)
{
	(void)volume; (void)val; (void)max;
}

void plat_volume_nudge(int delta)
{
	if (mixer_fd < 0) return;
	apply_volume(clampi((cur_vol < 0 ? 0 : cur_vol) + delta, 0, VOL_MAX));
	levels_save();
	plat_osd_show(2, cur_vol, VOL_MAX);
	say_level(true, cur_vol, VOL_MAX);
}

void plat_brightness_nudge(int delta)
{
	apply_brightness(clampi(cur_bright + delta, 0, BRIGHT_MAX));
	levels_save();
	plat_osd_show(1, cur_bright, BRIGHT_MAX);
	say_level(false, cur_bright, BRIGHT_MAX);
}

void plat_volume_set_pct(int pct)
{
	if (mixer_fd < 0) return;
	apply_volume(clampi((pct * VOL_MAX + 50) / 100, 0, VOL_MAX));
	levels_save();
}

int plat_brightness_raw(int level)
{
	return level >= 0 && level <= BRIGHT_MAX ? bright_ladder[level] : -1;
}

void plat_brightness_set(int level)
{
	apply_brightness(clampi(level, 0, BRIGHT_MAX));
	levels_save();
}

/* The RTL8821CS is on the board (plastron's kernel and firmware), so Wi-Fi is
 * here whether wlan0 is up or not: a wlan0 away is the radio off, not a
 * missing adapter, and the menus must still offer Wi-Fi to turn it on. No
 * Bluetooth. */
bool plat_has_wifi(void)      { return true; }
/* The radio's wlan0 stays as the supplicant goes: nothing to power */
bool plat_wifi_radio(bool on) { return !on || plat_has_wifi(); }
/* Bluetooth, the GPU's shaders, one speaker, brightness on FUNCTION with a
 * volume key (key_event), the side lights and Player 2: its profile's
 * (src/device/pixel2_profile.c). */

/* ---- the chip's temperature ---- */

/* The H700's sensors, the zones its profile names: its tree's cpu-thermal,
 * whose passive trips slow the cores, and gpu-thermal, whose critical trip
 * powers the handheld off (plastron's dts, thermal-zones). Found by type, so
 * a kernel that numbers its zones differently is still read right; a zone
 * not there is left out (src/thermal.h). */
#define FAKE_TEMP "/tmp/zyperos_fake_temp"

bool plat_chip_temp(int *mc)
{
	int v = read_int(FAKE_TEMP);

	if (v >= 0) {
		*mc = v < 1000 ? v * 1000 : v;
		return true;
	}
	if ((v = thermal_max_c(plat_profile()->thermal_zones, NULL)) < 0) return false;
	*mc = v * 1000;
	return true;
}

/* ---- charging ---- */

#define AXP_ONLINE RG35XXSP_CHARGER_ONLINE

/* The cable: 1 in, 0 out, -1 unreadable: the AXP717's USB input, the power
 * supply the SP's kernel registers for its USB-C port (axp20x_usb_power.c's
 * "axp20x-usb"). The Pixel 2's rk817 charger is not on this board. */
static int charger_online(void)
{
	return read_int(AXP_ONLINE);
}

/* What a charger is, from the AXP717's own BC1.2 answer: the driver's
 * usb_type property (axp20x_usb_power.c's axp717_usb_props) is SDP or CDP for
 * a computer's port and DCP for a wall charger. The Pixel 2's extcon route is
 * not this board's: its charger reads the PHY's extcon. */
static ch_kind charge_kind(void)
{
	char buf[16] = "";
	int fd = open("/sys/class/power_supply/axp20x-usb/usb_type", O_RDONLY | O_CLOEXEC);

	if (fd < 0) return CH_UNKNOWN;
	if (read(fd, buf, sizeof buf - 1) < 0) buf[0] = '\0';
	close(fd);
	if (strstr(buf, "DCP")) return CH_WALL;
	if (strstr(buf, "SDP") || strstr(buf, "CDP")) return CH_COMPUTER;
	return CH_UNKNOWN;
}

bool plat_charge_read(ch_reading *r)
{
	char line[64] = "", st[16] = "";
	int fd = open("/tmp/zyperos_fake_charge", O_RDONLY | O_CLOEXEC), v;
	ssize_t n;

	if (fd >= 0) {
		n = read(fd, line, sizeof line - 1);
		close(fd);
		line[n > 0 ? n : 0] = '\0';
		if (ch_fake_parse(line, r)) return true;
	}
	memset(r, 0, sizeof *r);
	if ((v = read_int("/sys/class/power_supply/battery/capacity")) < 0) return false;
	r->pct = v;
	/* Into the battery positive. The AXP717's gauge has no _avg files
	 * (axp20x_battery.c's axp717_battery_props), only the instantaneous
	 * ones, so those are read and the charging screen's rule uses them. */
	v = read_int("/sys/class/power_supply/battery/current_now");
	/* -1 is read_int's no answer, and a current of -1 uA is none either */
	r->ma_known = v != -1;
	r->ma = r->ma_known ? v / 1000 : 0;
	r->mv = read_int("/sys/class/power_supply/battery/voltage_now") / 1000;
	v = read_int("/sys/class/power_supply/battery/charge_now");
	r->now_mah = v >= 0 ? v / 1000 : -1;
	v = read_int("/sys/class/power_supply/battery/charge_full");
	r->full_mah = v > 0 ? v / 1000 : -1;
	r->online = charger_online() == 1;
	if ((fd = open("/sys/class/power_supply/battery/status", O_RDONLY | O_CLOEXEC)) >= 0) {
		n = read(fd, st, sizeof st - 1);
		close(fd);
		st[n > 0 ? n : 0] = '\0';
		r->full = !strncmp(st, "Full", 4);
		/* A limit's hold: the battery says Not charging with the cable
		 * still in. The AXP717's driver has no end threshold, so its
		 * Charge Limit row is hidden (plat_charge_limit_supported) and
		 * this only reports one plastron could not write */
		r->held = r->online && !strncmp(st, "Not charging", 12);
	}
	r->kind = r->online ? charge_kind() : CH_UNKNOWN;
	return true;
}

/* MENU > Charge Limit needs a charger driver with an end threshold. The
 * AXP717's has none (mainline's axp20x_battery.c offers no
 * charge_control_end_threshold), so the file below is absent on this board
 * and plat_charge_limit_supported says no: MENU > Power shows no Charge
 * Limit row. The path is kept for a kernel that grows one, and the fake
 * gauge's file lets a host test the row without it. */
#define CHARGE_LIMIT      "/sys/class/power_supply/battery/charge_control_end_threshold"
#define CHARGE_START      "/sys/class/power_supply/battery/charge_control_start_threshold"
#define CHARGE_LIMIT_GAP  2
#define CHARGE_LIMIT_FAKE "/tmp/zyperos_fake_charge_limit"

bool plat_charge_limit_supported(void)
{
	return access(CHARGE_LIMIT, W_OK) == 0 || access("/tmp/zyperos_fake_charge", F_OK) == 0;
}

void plat_charge_limit_set(int pct)
{
	char v[8];

	if (pct < 50 || pct > 100) pct = 100;
	snprintf(v, sizeof v, "%d\n", pct);
	if (access(CHARGE_LIMIT, W_OK) == 0) {
		write_file(CHARGE_LIMIT, v);
		/* After the end: the driver checks the start against it, and
		 * writing the end moves the start too. 100 is no limit, with no
		 * start to keep. */
		if (pct < 100) {
			snprintf(v, sizeof v, "%d\n", pct - CHARGE_LIMIT_GAP);
			write_file(CHARGE_START, v);
		}
	} else if (access("/tmp/zyperos_fake_charge", F_OK) == 0) {
		/* write_file is for sysfs, which has the file already */
		FILE *f = fopen(CHARGE_LIMIT_FAKE, "w");

		if (f) {
			fputs(v, f);
			fclose(f);
		}
	}
}

/* ---- battery ---- */

/* A level written to /tmp/zyperos_fake_batt stands in for the gauge, off the
 * charger, for testing the low and empty battery: written from a shell, so it
 * can change while a game runs, and gone at power-off. */
const char *plat_battery_info_path(void)
{
	/* ZYPEROS_BATTERY_DIR stands in for the gauge's folder: a host shot's
	 * About with a battery in it (tools/i18n-shots.py's BATTERY_DIRS) */
	const char *dir = getenv("ZYPEROS_BATTERY_DIR");

	return dir && *dir ? dir : "/sys/class/power_supply/battery";
}

bool plat_battery(int *pct, bool *charging)
{
	int fake = read_int("/tmp/zyperos_fake_batt");
	char st[32] = { 0 };
	FILE *s;
	int v;

	if (charging) *charging = false;
	if (fake >= 0) {
		if (pct) *pct = fake;
		return true;
	}
	if (pct) {
		if ((v = read_int("/sys/class/power_supply/battery/capacity")) < 0) return false;
		*pct = v;
	}
	if (charging) {
		/* The cable, not the battery's status (src/charging_rule.h): a
		 * charger's driver says Discharging on the cable with a full
		 * battery, and Auto Off powered a plugged-in device down, twice
		 * on 2026-11-04. */
		v = charger_online();
		if (v == 0 || v == 1) {
			*charging = charging_from(v, NULL);
			return true;
		}
		/* The status is read only where online gives no answer: an
		 * explicit zero wins over one that still says Charging or Full. */
		if ((s = fopen("/sys/class/power_supply/battery/status", "r"))) {
			bool read = fgets(st, sizeof st, s) != NULL;
			if (read) *charging = charging_from(v, st);
			fclose(s);
			if (read) return true;
		}
	}
	return pct != NULL;
}
