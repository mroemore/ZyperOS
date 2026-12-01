CHECKS += check-wifi-dhcp
#| wlan0's DHCP client and its one owner, wpa_cli's action script (plastron's
#| `/usr/lib/zyperos/wifi-dhcp`, on every handheld with Wi-Fi), against stand-ins for wpa_cli,
#| start-stop-daemon and udhcpc: `start` is wpa_cli in action mode on it; a join starts one client
#| (no -q, its own PID file, SIGUSR1 and SIGUSR2 ignored until its handlers), a join again renews it
#| (SIGUSR1) and a drop lets the lease go (SIGUSR2), never a second; nothing for other events or a
#| wpa_cli that is not the owner; a dead client's PID file, or one naming another program, never
#| taken for a running client; `stop` ends wpa_cli and the client, and no client starts after it;
#| two joins at once start one client (where the computer has flock: Linux)

check-wifi-dhcp:
	@sh tools/wifi-dhcp-check.sh
