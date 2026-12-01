/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_WIFI_H
#define ZYPEROS_WIFI_H

#include <stdbool.h>

/* WiFi, over the stock wpa_supplicant.
 *
 * ZyperOS ships no supplicant and no DHCP client of its own. The device has
 * wpa_supplicant, wpa_cli, udhcpc and iw already, procd supervises the
 * supplicant, and /usr/share/udhcpc/default.script already knows how to put
 * an address on an interface. All of that is firmware, and the whole of this
 * file is talking to it rather than replacing it -- the same position taken
 * on volume and brightness, and for the same reason.
 *
 * Everything here is a no-op returning failure on the host build. The shelf
 * has to keep running under `make native` with no radio anywhere near it.
 */

#define WIFI_SSID_MAX  33     /* 32 octets plus the terminator */
#define WIFI_MAX_NETS  24

typedef struct {
	char ssid[WIFI_SSID_MAX];
	int  signal;              /* dBm, less negative is stronger */
	bool secured;             /* needs a passphrase */
	bool known;               /* already saved in wpa_supplicant.conf */
} wifi_net;

typedef enum {
	WIFI_OFF,                 /* the supplicant is not running */
	WIFI_IDLE,                /* running, not associated */
	WIFI_CONNECTING,
	WIFI_CONNECTED
} wifi_state;

/* Start or stop the stock service. `wifi_up` is idempotent and waits for the
 * control socket, so a caller can treat it as "make wifi usable". */
bool wifi_up(void);
void wifi_down(void);

/* Trigger a scan and read the results, strongest first, one entry per SSID.
 * Returns the count, or -1 if the supplicant is not reachable. Hidden
 * networks are dropped: without an SSID there is nothing to show or select. */
int wifi_scan(wifi_net *out, int max);

/* The networks the supplicant already holds, with no scan and no radio time.
 * Instant, so a screen can show something while a scan runs. `signal` is 0 and
 * meaningless: a saved network is not necessarily in range. */
int wifi_known(wifi_net *out, int max);

/* A scan the caller does not wait for. A full scan takes several seconds by
 * design - the weak networks arrive last, and cutting it short drops exactly
 * the ones somebody is looking for - so this splits the waiting out.
 *
 *   wifi_scan_start()  kick it off; false if the supplicant is not answering
 *   wifi_scan_poll()   0 running, 1 results ready, -1 no scan running.
 *                      Safe every frame: it does nothing until its next
 *                      second is due.
 *   wifi_scan_take()   fill the array from the results poll reported ready
 *
 * wifi_scan() above is these three with the waiting put back in. */
bool wifi_scan_start(void);
int  wifi_scan_poll(void);
int  wifi_scan_take(wifi_net *out, int max);

/* Associate, and on success write the credential to wpa_supplicant.conf and
 * take a DHCP lease. `psk` may be NULL or empty for an open network. Blocking,
 * with an internal timeout. */
bool wifi_connect(const char *ssid, const char *psk);

/* Current state. `ssid` and `ip` may be NULL. */
wifi_state wifi_status(char *ssid, int ssid_cap, char *ip, int ip_cap);

/* What `wpa_cli signal_poll` answers for the network joined ("RSSI=-56",
 * LINKSPEED and the rest; src/status.c reads it), into `out`. False when the
 * supplicant does not answer. A fork, like wifi_status: a caller on a
 * per-frame path keeps its own clock (see the shelf's status_signal). */
bool wifi_signal_poll(char *out, int cap);

/* Drop a saved network and forget its credential. */
bool wifi_forget(const char *ssid);

/* A network joined for a while and never saved: the Game Boy's Link Cable
 * joins the other handheld's own network for a game's time (src/link.h).
 *
 *   wifi_join_temp(ssid, psk)   the supplicant up if it was not, the network
 *                               added and selected, nothing written to
 *                               wpa_supplicant.conf; false if it could not
 *                               even ask. Some forks of wpa_cli, no wait.
 *   wifi_join_temp_poll(ip, n)  1 once it is joined and has an address in
 *                               `ip` (the system's DHCP client asks for a
 *                               lease as it joins: wifi.c's wifi_status),
 *                               0 not yet, -1 when no join is asked. A fork
 *                               of wpa_cli: a caller keeps its own clock.
 *   wifi_join_temp_end()        the network removed, every saved one enabled
 *                               again and joined as the supplicant picks
 *                               (a lease for it as it joins), and the
 *                               supplicant down if it was down before. Some
 *                               forks; the lease comes after.
 *
 * No-ops returning failure on the host build. */
bool wifi_join_temp(const char *ssid, const char *psk);
int  wifi_join_temp_poll(char *ip, int n);
void wifi_join_temp_end(void);

#endif
