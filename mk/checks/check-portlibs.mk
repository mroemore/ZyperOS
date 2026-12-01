CHECKS += check-portlibs
#| the libraries PortMaster's ports and their runtimes load from the system (plastron's
#| `board/zyperos/ports-libs.txt`: the LOVE runtime's, Stardew Valley's OpenAL, and what the
#| Westonpack runtime takes beyond its own folder, libevdev, libbz2 and libudev among them) and the
#| commands PortMaster and their scripts run from it (`board/zyperos/ports-cmds.txt`: bash, python3,
#| zip, pgrep, pkill, unzip...) asked for in the image of each device whose ZyperOS runs ports
#| (`HAS_PORTS=1` in its `sd/<device>/device.sh`): each option set in its Buildroot config, each
#| BusyBox applet's set in the BusyBox fragments its defconfig lists (the ports' own,
#| `board/zyperos/ports-busybox.fragment`, last), the Smart Pro's too, and each package in its
#| package list, and the Brick's fragments as on 1.1.1-rc.7 fail on pgrep and pkill; then
#| plastron's `scripts/ports-libs.sh`, which its release runs over the built Pixel 2 image, over
#| made-up roots: all there passes, one missing, a link to nothing or a command that is no program
#| fails and names it, 1.1.0-rc.6's image without libevdev.so.2 and libbz2.so.1.0, 1.1.0's without
#| libudev.so.1 and zip, and the Brick's 1.1.1-rc.7 without pgrep and pkill fail on those two (no
#| image built)
