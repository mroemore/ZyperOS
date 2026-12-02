# The RG35XX SP: the start

The Anbernic RG35XX SP is the Anbernic H700 (four Cortex-A53, Mali-G31) with a
640x480 panel on an RGB+SPI interface, one SD slot, a USB-C port that follows
its ID pin, and no HDMI port, no camera, no PCIe and no second radio. ZyperOS's
port is `plastron/buildroot/board/rg35xxsp/`.

This page is about the port's own facts: the time between the power press and
ZyperOS's first frame and the 2.2 s gate the design sets for it, what this
port's kernel and bootloader leave out to get there, and - in "The face
buttons' codes" - the one board mapping the port corrects.

## The budget

The three segments, in the design's own split:

| Segment | ROCKNIX's chain, measured on the unit | This port | Read from |
| --- | --- | --- | --- |
| BROM, boot0 and U-Boot | 1.66 s | **pending the unit run** | the stopwatch's press-to-frame minus the kernel's first edge |
| Kernel to `/init` | 1.143 s | **pending the unit run**; the trim's expectation is 0.62 s (below) | the kernel's first edge and dmesg's `Run /init` |
| `/init` to first frame | 0.10 s | **pending the unit run** | dmesg's `Run /init` and the launcher's own `boot: first frame` |
| **Press to first frame** | about 2.9 s | target at or under **2.2 s**, 2.0 s the aim | three cold starts, a stopwatch, the median |

"ROCKNIX's chain" is the column the design records from the unit while it ran
ROCKNIX's kernel and U-Boot; it is what the port started from, not this build.
The three "pending" cells are the measurement of section "The measurement"
below and belong to the unit; nothing on a build host can stand in for them.

## How the segments are read

A stopwatch gives the total and nothing inside it. Two inner edges come from
the card as it boots normally:

- dmesg's `Run /init`, at CLOCK_MONOTONIC's own ticks, is the boundary
  between the kernel's share and userspace's;
- the launcher's log line `boot: first frame` marks the other end of the
  userspace share, in the same clock, as `docs/device-test-ab.md` uses it.

The kernel's first edge - the instant the kernel takes over from U-Boot - is
in neither: stamping it needs a program as the initramfs's `/rdinit`, and
that tool is not in this tree yet. Until it lands, "BROM, boot0 and U-Boot"
is the stopwatch's total minus the two inner edges, and the table says so.

## What the kernel leaves out

The kernel is ROCKNIX's H700 config, merged with
`board/rg35xxsp/linux-rg35xxsp.fragment`; every line of that fragment is held
against the built config by `plastron/scripts/build-rg35xxsp-kernel.sh`, so a
trim that did not take is a build that stops. The steps, each its own commit,
with what it was expected to save and why (the expectation is arithmetic from
the unit's log of ROCKNIX's kernel, which shares this config; the measurement
is the unit run):

| What is not built | Why it is dead weight here | Expected |
| --- | --- | --- |
| `VT`, `LOGO` | no console and no tty: inittab starts no getty, the kernel's line passes `console=ttyS0` and no `tty0`; `FRAMEBUFFER_CONSOLE` and `VT_CONSOLE` cannot exist once `VT` is off | 2 ms or less, and the console drivers' code |
| `BTRFS_FS`, `F2FS_FS`, `ISO9660_FS`/`ZISOFS`, `UDF_FS`, `NTFS3_FS`, `MSDOS_FS`, `EXT2_FS`, `NFS_FS`/`NFSD`, `9P_FS` | the card carries FAT (boot), squashfs (root A and B) and exFAT (the games partition datapart makes); nothing else is ever mounted | **509 ms**: `fs/btrfs/Kconfig` selects `RAID6_PQ`, whose boot benchmark picks a parity function by timing eight of them (`raid6: int64x1 816 MB/s` to `neonx8 1874 MB/s`, 0.049 s to 0.558 s in the unit's log). It is the only selector in this config — `MD_RAID456`, the other, is off — so the benchmark goes with btrfs. The filesystems' own init calls are another 25 ms |
| `MD` (RAID and device-mapper) | one card slot, no RAID, no LVM, no dm-crypt; the image has no mdadm, lvm2 or cryptsetup | 1 ms or so, and the drivers' code |
| `SND_SEQUENCER`, `SND_SPI`, `SND_SUN4I_SPDIF` | no MIDI, no SPI codec, and the SP does not bring SPDIF out; the H700's codec over sun4i-i2s is what ZyperOS's `asound.conf` opens and it stays | 2 ms or so |
| `SERIO` (AT keyboard and PS/2 mice with it), `INPUT_MOUSE`, `KEYBOARD_ADC`, `INPUT_MATRIXKMAP`, `INPUT_PWM_VIBRA` | the H700 has no i8042 or PS/2 port; the buttons are GPIOs the joypad driver will poll (its 7.2 port is the next change, so nothing is built for it yet), and its rumble is on PWM 2; the lid's gpio-keys and axp20x-pek stay | 1 ms or less |
| `PCI` | the H616's tree has no PCIe controller and no node for one; the bus, its port driver, AER, ASPM, endpoint mode, and the PCI front ends of EHCI/OHCI and ALSA are for a bus that cannot be there | 2 ms or so |
| `DRM_SUN6I_DSI`, `DRM_ITE_IT6263` | the panel is DPI (RGB from tcon-lcd0, mode and init from the SPI panel driver); no DSI node exists in this tree, and the IT6263 is an LVDS-to-HDMI bridge for other boards | no measurable time; 60 KB or so of code |

Sum: about 0.54 s off the kernel-to-`/init` segment, which is 1.143 s today -
hence the expected 0.62 s. The 509 ms is 45% of that segment on its own.

The trims also shorten what the bootloader reads: the Image these lines build
measures 25,102,344 bytes against the 29,054,984 the same tree built with
ROCKNIX's filesystem and RAID lines (13.6% less), and the LZ4 the card boots,
13,018,031 against 15,343,305 (15.2% less). At the card's 17 MB/s that is
0.14 s of read, so the bootloader's segment gets shorter with the kernel's
trim as well as its own.

### What the kernel keeps, and why

- **The HDMI controller.** The SP has no HDMI port, but the unit's tree
  enables `6000000.hdmi` and 0204's HDMI sound machine names it, and
  sun4i-drm's component walk follows tcon-top's HDMI ports to that node: a
  tree with the node enabled and no driver leaves the display engine waiting
  for a component that never registers - no card1, no display, no frame. It
  is a device tree change (disable the node, drop 0204), not a config line,
  and it is worth 2 to 4 ms when someone does it.
- **exFAT**, because it is what the games partition is (`mkfs.exfat` in
  `board/px2/rootfs-overlay/etc/init.d/datapart`).
- **USB audio and USB HID**, because the USB-C port follows its ID pin and can
  be a host; the kernel keeps what that port can hold.
- **The fbdev client under DRM** (`DRM_FBDEV_EMULATION`), as the Pixel 2 and
  the R36S have it: a `/dev/fb0` nothing on this board opens, not a console,
  and it is one buffer at the display engine's probe.

## What the bootloader has left

Step 3 of the boot job asked for `bootdelay=0`, no USB or network
initialisation, `Image.lz4`, and an environment small enough to load in one
read. What the SP's U-Boot (U-Boot v2026.04's `anbernic_rg35xx_h700_defconfig`
plus `board/rg35xxsp/u-boot/u-boot-rg35xxsp.fragment`) already was, and what
is left:

| Item | State | Evidence |
| --- | --- | --- |
| Boot delay | 0, and the prelude sets it again for an env saved on the card | `CONFIG_BOOTDELAY=0` in the fragment, `setenv bootdelay 0` in `boot-prelude.cmd` |
| EFI | not built | `CONFIG_EFI_LOADER=n` in the fragment |
| The kernel | `Image.lz4`, unpacked straight to `kernel_addr_r` | `boot-slot.cmd`; U-Boot reads the card at about 17 MB/s (`post-image.sh`), so the smaller file is the shorter read |
| USB | not enumerated: no `CONFIG_CMD_USB` and no `CONFIG_USB_STORAGE`, so the distro script's usb target is not built at all | U-Boot's `.config` |
| Network | compiled in (`NET`, `CMD_NET`, `CMD_DHCP`, `CMD_PXE`) but only reached after *both* slots fail to boot: the distro script scans mmc0 first and `boot.scr` transfers control | `boot.scr`'s `zy_slot_boot` and the two fallbacks in `boot-slot.cmd` |
| Environment | `ENV_IS_IN_FAT`, 64 KiB, and no `uboot.env` on the card: the read is a FAT lookup that misses | `genimage.cfg`'s boot partition |

Nothing here is worth removing: the network code costs binary size and no boot
time (it runs only where there is no card to boot), the environment read
misses before it reads anything, and branch (USB, `CMD_USB`) is off. What the
remaining 1.66 s of that segment is made of - the DDR4 initialisation, U-Boot's
own init, and the kernel's read - is not a config line: the kernel's
`Image.lz4` on the card is 13.0 MB, about 0.76 s of it at the card's 17 MB/s,
and the place to look for it is the read's speed and the file's size, not the
bootloader's options.

## The measurement

To be run on the unit, all the way off, three times:

1. The release card in the slot, the unit on a table, a stopwatch in hand.
2. Power all the way off (POWER held, the menu's power off, or the battery
   switch), then press POWER and start the stopwatch on the press. Stop it on
   the first ZyperOS frame.
3. Repeat three times; record the median, not the best.
4. From the booted card, `dmesg | grep 'Run /init'` and the launcher's
   `boot: first frame` line for the two inner edges of each of the three
   starts.

Then this table's "This port" column and the stopwatch's median go above, with
the date and the card's build in the sentence under it.

## Where the pieces are

| Part | Where |
| --- | --- |
| The kernel's config and its trims | `board/rg35xxsp/linux-rg35xxsp.config`, `board/rg35xxsp/linux-rg35xxsp.fragment` |
| The kernel build and its fragment guard | `plastron/scripts/build-rg35xxsp-kernel.sh` |
| The bootloader's config | `board/rg35xxsp/u-boot/`, `board/rg35xxsp/boot-prelude.cmd`, `board/rg35xxsp/boot-slot.cmd`, `board/rg35xxsp/bootloader/` |
| The start's inner edges | dmesg's `Run /init`, and the launcher's `boot: first frame` (src/main.c) |
| The lid's switch, its debounce and the sleep | `/gpio-keys-lid/lid-switch` in `board/rg35xxsp/dts` (`debounce-interval = <300>`); `src/lid.c` (the policy and the suspend request); `plat_lid_present`, `plat_lid_event`, `plat_lid_suspend` in `src/device/rg35xxsp.c` |
| The card's own check | `make -C plastron rg35xxsp`, and `board/rg35xxsp/post-image.sh` |

## The lid and sleep

The SP is a clamshell, and what a closed lid does was decided before this
port (maintainer, 2026-12-02). The switch is `gpio-keys-lid`'s SW_LID (PE7,
`wakeup-source` with `wakeup-event-action` deasserted, so opening wakes and
closing does not).

What a player sees:

- **MP4 playing** (a song, a book, a video): closing the lid locks MP4's
  screen (`src/mp4lock.h`, the lock SELECT+START opens) and playback goes on.
  The shelf, MP4's own screens and the menus take that lock; the screens
  that are their own thing (the keyboard, File Transfer, a long task's page)
  leave MP4 to play until the player is back on one of those.
  The volume keys still change the volume, with the panel dark; a video's
  picture is not lit inside a shut lid, and comes back, still playing, when
  the lid opens. Opening the lid shows the lock panel; SELECT and START held
  unlock it.
- **In a game**: the battery save is flushed to the card (the resident's
  `FLUSH`, which Diatom answers only after `diatom_save_flush_force` has the
  SRAM on the card), the game is stopped where it is (SIGSTOP, not the
  in-game menu), the panel goes out, and the handheld suspends. Opening the
  lid continues the game where it was stopped.
- **Anywhere else** (a menu, the shelf, the screensaver): the panel goes out
  and the handheld suspends. Opening the lid lights the screen again.
- **POWER is not the lid's.** In a game it does what MENU > Power Button
  says, as it always has: Press saves the game and turns the handheld off,
  Hold takes a second and does the same (DESIGN.md 11.47). The lid never
  reads POWER and POWER never sleeps the handheld.
- **The switch's bounce is the kernel's**: `debounce-interval = <300>` on the
  lid key, so one close is one EV_SW and the launcher keeps no guard.
- **A switch that appears late is picked up**: the launcher looks for SW_LID
  once a second until it finds one (`lid_scan` used to run once, so a node
  that probed after the start was dead for the whole boot).

The suspend is a real one: `mem` into `/sys/power/state`, with
`/sys/power/mem_sleep` set to `deep` first (suspend-to-RAM), which is what
ROCKNIX does. `deep` is a `mem_sleep` choice, not a state: writing it to
`/sys/power/state` - which takes only `freeze`, `standby`, `mem` and `disk` -
is EINVAL, and every close used to fall back to screen-off with the SoC
awake without saying so. The launcher's log now says which happened:

    lid: sleeping: flush the save, stop the game, screen out, mem into /sys/power/state
    lid: suspend entered: the kernel's count 7 -> 8, back after 5201 ms
    lid: awake

or, when the kernel refuses it, once per close, with the kernel's reason:

    lid: the kernel refused the suspend: Invalid argument (errno 22); screen-off sleep
    lid: back after 3 ms with the lid still closed; screen-off sleep

and, on a tree without a depth file or a kernel without the count:

    lid: no mem_sleep; mem at the kernel's default sleep
    lid: suspended and back after 5201 ms

The switch's own lines, in the same log:

    lid: gpio-keys-lid at /dev/input/event2, open
    lid: closed
    lid: opened
    lid: no SW_LID switch yet; looking again each second

`make check-lid` holds the policy and the words written into a fake
`/sys/power`, including the `mem` that a `deep` fails.

### Proving a real suspend, and what the fallback used to hide

Not done yet: the unit is with its owner. The steps, in order:

1. Put the card in the unit and start it with the lid open. In the log
   (`zyperos-setup.txt` on the boot partition, `.userdata/rg35xxsp/logs/` on
   the games partition, or File Transfer's **Download logs**) there must be
   `lid: gpio-keys-lid at /dev/input/eventN, open`.
2. **The proof that it really suspended.** The kernel counts its own
   suspends. Before the close, from a shell on the unit or from a log pack,
   read `/sys/power/suspend_stats/success`; close the lid for ten seconds;
   read it again. It must be one higher, and `dmesg | grep 'PM: suspend'`
   must hold `PM: suspend entry (deep)` and `PM: suspend exit` for that
   close. The launcher's `lid: suspend entered: the kernel's count N -> N+1`
   is the same evidence in its own log. A close that says `refused` or
   `back after ... the kernel did not suspend` is the bug this port is
   fixing, and the errno says why.
3. **The drain**, which is what a shallow suspend gives away: at 100%, close
   the lid for ten minutes, and read the gauge again. A suspend-to-RAM loses
   a few percent; screen-off sleep loses what an awake idle unit does, many
   times more.
4. **A game keeps its save.** Start a game that saves, save in it, and close
   the lid within a second. Open it: the game continues on the frame it was
   stopped at, and the `.srm` on the card holds the save - not the state from
   the last every-eighth-frame autosave.
5. **MP4 keeps playing.** Play a song, close the lid: the panel is out and
   the sound goes on. Open it: the lock panel; hold SELECT+START to unlock.
   A video behaves the same and its picture comes back.
6. **POWER is unchanged.** In a game, a press (Power Button on Press) saves
   and turns the handheld off, with the lid open.
7. **A close and an open in quick succession** (a bag, a pocket) sleeps once
   and wakes once, with no second sleep from the switch's bounce - the tree
   now debounces it at 300 ms.

The one thing only the unit can answer beyond this: whether the panel, the
pins and the codec really come back with the suspend on this board (plastron's
0161/0162/0163 patches are what should do it) - the log says the kernel
suspended, and the picture and the sound say the drivers did.

## The face buttons' codes

The caps decide what a button is, not the pads' names in the device tree. The
SP's tree inherits the vendor tree's names for two face pads, and those two
are the caps the other way round: the pad called "GPIO BTN-X" (PA3) sits under
the cap printed **Y**, and "GPIO BTN-Y" (PA2) under the cap printed **X**. The
tree's `linux,code` values used to follow those names, so the cap printed X
sent BTN_WEST (0x134) and anything reading the kernel's codes straight - Diatom
and every game behind it, not only the launcher - had X and Y exchanged. The
launcher answered the caps only because its table carried the swap instead
(commit f370d324), which left the codes wrong for everything else.
`board/rg35xxsp/dts` now gives the cap printed X BTN_NORTH (0x133) and the one
printed Y BTN_WEST (0x134) - the Linux positions, the pairing the R36S's table
has - and the launcher's table (`src/device/rg35xxsp_input.h`) follows the
codes again. The pad names stay as the vendor tree has them, since they name
the pad and not the cap.

That the names, not the caps, were the wrong ones is what the unit's presses
and ROCKNIX's own front end say. ROCKNIX's tree is where this joypad node came
from, and both its `es_input.cfg` and its RetroArch `H700 Gamepad` profile
(vendor 0x484b, product 0x14df: this joypad's ids) call the pad's BTN_WEST
button, the fourth of its keys in code order, **X**, and BTN_NORTH, the third,
**Y** - the same two answers as the launcher's table after f370d324. Anbernic's
A and B names disagree with their codes the same way, and there the caps are
what the launcher follows too.

## The card's cores

The payload carries the 18 cores `mk/fetch-vendor.sh` fetches (held to their
pins by `make check-corepins`) and the ones built for it locally. The first
local batch, 2026-11-30, in the owner's order of urgency: each was built by the
script named, then verified before its shelf joined
`config/systems-rg35xxsp.cfg` — `file` says an ARM aarch64 shared object, the
libraries it names in NEEDED are the ones the device has, nothing else is
undefined but the unversioned OpenGL ES/EGL entry points where it draws with
the GPU, and the version it declares is the script's pin.

| Core | Built by | Verified 2026-11-30 |
| --- | --- | --- |
| gambatte | `mk/build-small-cores.sh` | aarch64; NEEDED libstdc++, libm, libc; no other undefined symbol; dlopen'd in its build image with an environment callback, declares Gambatte `v0.5.0-netlink77f2567`; sha256 `2235b575…` as pinned |
| mgba | `mk/build-mgba-bridge.sh` | aarch64; NEEDED libc, libm, libpthread; zlib's `crc32` linked and 10 `_chk`/stack-protector symbols, as the script requires; dlopen'd, declares mGBA `0.11.0`; sha256 `fa58e9e9…` as pinned once the image is built `--platform linux/arm64` (a build host's own architecture gave a different cross-gcc core and an LTO archive without `crc32`, 2026-11-30) |
| pcsx_rearmed | `mk/build-pcsx-rearmed.sh` | aarch64; NEEDED libc and ld-linux only; without its patch the tree rebuilds the buildbot core byte for byte, and `mk/pcsx-memcard-check.sh` passed on it; dlopen'd, declares PCSX-ReARMed `r26 7b0e8f8` (its start line `r26l-137-g7b0e8f8`, the script's describe) |
| parallel_n64 | `mk/build-parallel-n64.sh` | aarch64; NEEDED libGLESv2, libstdc++, libm, libgcc_s, libpthread, libc; the only unversioned undefined are GLES's; dlopen'd, declares ParaLLEl N64 `2.0-rc2 334998e` |
| mupen64plus_next | `mk/build-mupen64plus-next.sh` | aarch64; NEEDED libEGL, libGLESv2 and the same C/C++ set; the only unversioned undefined are GLES's and EGL's; dlopen'd, declares Mupen64Plus-Next `2.8-GLES3 f275caf` |
| flycast2021 | `mk/build-flycast2021.sh` | aarch64; NEEDED libGLESv2 and the same C/C++ set; the only unversioned undefined are GLES's; dlopen'd, declares Flycast `0.1 603814c` |

Their shelves: Game Boy and Game Boy Color (mGBA, Gambatte), Game Boy
Advance (mGBA), PlayStation (PCSX-ReARMed), Nintendo 64 (ParallelN64,
Mupen64Plus-Next) and Dreamcast (Flycast 2021).

A second batch the same day, the optional small systems the owner does not
have on hand yet, each held to the same checks:

| Core | Built by | Verified 2026-11-30 |
| --- | --- | --- |
| gearcoleco | `mk/build-small-cores.sh` | aarch64; NEEDED libstdc++, libm, libc; dlopen'd, declares Gearcoleco `063fa52`; sha256 `4028827a…` as pinned; its BIOS is held by `bios|COLECO` and the three 8 KB `firmware|` lines |
| mednafen_vb | `mk/build-small-cores.sh` | aarch64, built `HAVE_OPENGL=0 HAVE_GLES=0` so it draws in software; NEEDED libstdc++, libm, libgcc_s, libc; dlopen'd, declares Beetle VB `v1.31.0d5ae54c`; sha256 `959ec699…` as pinned |
| vecx | `mk/build-small-cores.sh` | aarch64, built `HAS_GPU=0`; NEEDED libc only; dlopen'd, declares VecX `1.2dccff54`; sha256 `cc8dfcab…` as pinned |
| prboom | `mk/build-small-cores.sh` | aarch64; NEEDED libm, libpthread, librt, libc; dlopen'd, declares PrBoom `v2.5.04849268`; sha256 `5acac015…` as pinned; `prboom.wad` is compiled in |
| tic80 | `mk/build-tic80.sh` | aarch64; NEEDED libpthread, libdl, libstdc++, libm, libgcc_s, libc; dlopen'd, declares TIC-80 `1.4.0` (the tree's macro at v1.4.1's commit `b3dbd59`); sha256 `c11a2276…` as pinned |

Their shelves: ColecoVision, Vectrex, Doom, Virtual Boy and TIC-80. ScummVM,
the last of that batch and the largest build, was left for its own batch; with
it the card would reach `config/systems.cfg`'s full list.

Card: 36 shelves. The eleven cores were read back out of the card's squashfs
and match the builds byte for byte after the Buildroot strip's `.comment`
removal, except 14 bytes of mGBA's empty rpath string (`::::::::::::::` →
`XXXXXXXXXXXXX`), which the same post-processing rewrites.
