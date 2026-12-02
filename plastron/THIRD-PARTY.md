# Third-party notices

plastron's own code (its build scripts, board files, init scripts, packages
and patches written for it) is licensed under the GNU General Public License,
version 3 or later; see `LICENSE`. It was MIT until 2026-10-25. Patches to the
kernel and U-Boot are under their GPL, as the code they change is.

The images plastron builds carry a great deal that isn't plastron's: the
Linux kernel, boot loaders, Buildroot's system and the libraries ZyperOS runs
on, and on the TrimUI Brick two closed parts. They keep their own licenses.
This file says what they are and where they come from, credits the projects
plastron builds on even where no license asks for it, and points to the full
package lists. A release's `ZyperOS-v<version>-<device>-sources.tar` carries
the license texts and sources of everything in its image.

On a card, these notices are in the `Licenses` folder, beside ZyperOS's and
Diatom's.

## Both devices

- **Buildroot** 2026.02.3 (GPL-2.0-or-later), https://buildroot.org: builds
  each system, its compiler and every package in it.
- **The packages in each image**, with their versions, licenses and where
  they come from: `buildroot/board/px2/third-party-packages.md` for the GKD
  Pixel 2 and `buildroot/board/brick/third-party-packages.md` for the TrimUI
  Brick, made from Buildroot's own manifest of a release build
  (`scripts/third-party.py`). Among them: glibc, BusyBox, SDL2 with
  SDL2_image and SDL2_ttf, FFmpeg, ALSA, curl, OpenSSL, SQLite, zlib, libpng,
  exfatprogs, wpa_supplicant, and on the Brick BlueZ and bluez-alsa.
- **Josefin Sans** (SIL Open Font License 1.1), by Santiago Orozco: the boot
  splash's lettering is drawn from it (`scripts/make-logo.py`).
- **ladspa.h**, the LADSPA 1.1 API header (LGPL-2.1-or-later), by Richard
  W.E. Furse, Paul Barton-Davis and Stefan Westerfeld, as alsa-lib carries
  it: the ports' equalizer plugin builds against it
  (`buildroot/package/zyperos-eq/src/ladspa.h`).

## GKD Pixel 2

- **Linux** 7.1.2 (GPL-2.0), https://kernel.org, with patches from
  **ROCKNIX** (https://rocknix.org) for the RK3326 and its handhelds: the
  panel, the joypad, the battery, USB and the PX30S changes
  (`buildroot/board/px2/patches/linux`, the ones whose names start
  `1-` to `5-`). The rest are plastron's.
- **The device tree**, `rk3326s-gkd-pixel2.dts` (GPL-2.0-or-later or MIT),
  reconstructed from GameKiddy's own device tree for the Pixel 2 in the
  layout ROCKNIX's RK3326 boards use, on Rockchip's `rk3326.dtsi`.
- **U-Boot** v2025.10 (GPL-2.0-or-later), https://u-boot.org, built the way
  ROCKNIX builds it for the RK3326, with ROCKNIX's patch and plastron's
  (`buildroot/board/px2/u-boot`).
- **Rockchip's rkbin** (Rockchip's binary license),
  https://github.com/rockchip-linux/rkbin: the DDR init
  (`rk3326_ddr_333MHz_v2.12.bin`) and BL31 (`rk3326_bl31_v1.37.elf`) at
  3e288fe, and the miniloader (`rk3326_miniloader_v1.40.bin`) at 74213af,
  which start the Pixel 2 and stay resident under Linux. Closed, and
  redistributed as rkbin allows. Its packing tools run only at build time.
- **Rockchip's PX30S DDR parameters** (GPL-2.0-or-later or MIT), from
  `px30s-dram-default-timing.dtsi` and `px30-dram-default-timing.dtsi` in
  https://github.com/rockchip-linux/kernel (develop-5.10), compiled into
  U-Boot's FSP_INIT patch, and the order they go in from Rockchip's U-Boot's
  `dmc_fsp.c` (GPL-2.0-or-later).
- **Mesa** (MIT and others), https://mesa3d.org: OpenGL ES for the Mali GPU,
  through Panfrost, 26.2.6 as released (`package/mesa3d-px2/`). Its build
  also builds Mesa's own compilers for the build machine, with LLVM and
  clang there, for Panfrost's precompiled GPU programs; none of them goes
  into the image.
- **rtl8188eu** (GPL-2.0), https://github.com/benetti-engineering/rtl8188eu:
  Realtek's driver for the RTL8188EU USB Wi-Fi adapters, which the ZyperOS
  image loads for them in place of the kernel's rtl8xxxu, since it can be an
  access point (ZyperOS's hotspot). Buildroot's package at 2ef2819, with
  upstream's "Fix build for kernel 7.1" (cca7c28) as a patch. It carries
  Realtek's firmware for the chip, `rtl8188eufw.bin`, which is closed and
  redistributed as Buildroot's package does. **hostapd** (BSD-3-Clause),
  http://w1.fi, runs the access point.
- **Realtek's rtw88 firmware**, from **linux-firmware** 20251011,
  https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git:
  the ten `rtw88/rtw*.bin` that Buildroot's
  `BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88` installs (837,776 bytes), for the
  kernel's rtw88 driver; the RTL8822BU AC1200 USB adapters load
  `rtw8822b_fw.bin`. Closed, and redistributable: linux-firmware's `WHENCE`
  says so of every one of them, under `LICENCE.rtlwifi_firmware.txt`.
- **Python** 3.14 (PSF-2.0 and others), https://python.org, with
  **libffi** (MIT), **xz**'s liblzma (0BSD and public domain) and
  **SDL2_mixer** (Zlib), https://libsdl.org: what **PortMaster**
  (https://portmaster.games, MIT) runs on. The ZyperOS image carries no part
  of PortMaster: ZyperOS's Ports shelf downloads it from PortMaster's own
  releases (https://github.com/PortsMaster/PortMaster-GUI) when the player
  asks. And **Mozilla's root certificates** (MPL-2.0), as Debian's
  ca-certificates package, https://salsa.debian.org/debian/ca-certificates,
  for HTTPS from curl, Python and OpenSSL.
- **libudev-zero** 1.0.5 (ISC), https://github.com/illiliti/libudev-zero:
  `libudev.so.1` without udev (`package/libudev-zero/`), which PortMaster's
  Westonpack runtime loads; the library alone goes into the image. And
  **Info-ZIP's zip** 3.0 (Info-ZIP license), https://infozip.sourceforge.net,
  which PortMaster's GameMaker ports pack their assets with.

## Anbernic RG35XX SP

- **Linux** 7.2.0 (GPL-2.0), https://kernel.org, with patches from
  **ROCKNIX** (https://github.com/ROCKNIX/distribution) for the H700 and its
  handhelds, at commit `e1ccfe503e722df800d8d5cc47280d4f9916739b` (2026-11-28),
  `projects/ROCKNIX/devices/H700/patches/linux`. The files in
  `buildroot/board/rg35xxsp/patches/linux` are ROCKNIX's as published and are
  GPL-2.0 (ROCKNIX's own work under the GPL-2.0 licence of its software, and
  the kernel's); the ones regenerated against 7.2.0 are GPL-2.0 too, and
  plastron's own file (`0002a-rg35xx-sp-7.2-fixups.patch`) as well.
  `5-rocknix-joypad.patch` is ROCKNIX's **rocknix-joypad** driver (GPL-2.0),
  from https://github.com/ROCKNIX/rocknix-joypad at 3bc3ef6. The patch
  README says which file is which.
- **The device trees**, `buildroot/board/rg35xxsp/dts/*.dts` (GPL-2.0 or
  MIT), plastron's, over the H700 chain ROCKNIX's patches add.
- **Trusted Firmware-A** lts-v2.14.2 (BSD-3-Clause),
  https://www.trustedfirmware.org, at commit
  `aa1793fff49a1b5a6a877c278a0df0a188e2b1f2`, built for `PLAT=sun50i_h616`:
  its BL31, inside the committed boot loader.
- **U-Boot** v2026.04 (GPL-2.0-or-later), https://u-boot.org, at commit
  `88dc2788777babfd6322fa655df549a019aa1e69`, with ROCKNIX's H700 U-Boot
  patches (`0001-Update-dram_sun50i_h616.c.patch`, GPL-2.0, and
  `0002-sunxi-axp717-charge-only-boot.patch`, GPL-2.0) and plastron's fragment
  (`buildroot/board/rg35xxsp/u-boot`). The committed
  `buildroot/board/rg35xxsp/bootloader/u-boot-sunxi-with-spl.bin` is these two
  built together.
- **The panel descriptors**,
  `buildroot/board/rg35xxsp/firmware/panels/anbernic,rg35xx-plus-panel.panel`
  and `anbernic,rg35xx-sp-v2-panel.panel`, from **ROCKNIX** at the commit
  above, `projects/ROCKNIX/packages/linux-firmware/kernel-firmware/
  extra-firmware/panels/`, unchanged, embedded in the kernel. **ROCKNIX
  publishes no licence text for these files, and no licence for them is
  published elsewhere.** They are data files describing panels Anbernic's own
  firmware drives, shipped inside ROCKNIX's `kernel-firmware` package (whose
  `PKG_LICENSE` is `"other"`, for linux-firmware's mixed contents) with no
  per-file text. They are redistributed exactly as ROCKNIX publishes them,
  under ROCKNIX's terms, with ROCKNIX's own `LICENSE.md` beside them in that
  folder, which licenses ROCKNIX's software as GPL-2.0 and does not name these
  data files. The board's README says so too.
- **Realtek's rtw88 firmware**, `rtw88/rtw8821c_fw.bin` from
  **linux-firmware** 20251011 as Buildroot's `linux-firmware` package installs
  it (https://git.kernel.org/pub/scm/linux/kernel/git/firmware/linux-firmware.git):
  closed, and redistributable under `LICENCE.rtlwifi_firmware.txt`, as its
  `WHENCE` says. Embedded in the kernel, and installed in the card's
  `/lib/firmware` by that package.
- **wireless-regdb** 2026.05.30 (ISC),
  https://git.kernel.org/pub/scm/linux/kernel/git/firmware/wireless-regdb.git,
  as Buildroot's `wireless-regdb` package installs it (`regulatory.db` and its
  signature): embedded in the kernel and installed in `/lib/firmware`.

## TrimUI Brick

- **Linux** 4.9.191 (GPL-2.0) as Allwinner made it for the A133, from
  **Creality's** Sonic Pad SDK (https://github.com/CrealityTech/sonic_pad_os
  at 7f37a7f, `lichee/linux-4.9`), less 11 closed binaries the Brick never
  builds. It carries Allwinner's drivers, **X-Powers'** drivers for the
  AXP2202 power chip, **XRadio's** XR829 Wi-Fi and Bluetooth drivers, and
  **Imagination Technologies'** GPU kernel driver (dual MIT and GPL-2.0).
- **plastron's patches** to it (`buildroot/board/brick/linux/patches`),
  which bring in mainline Linux's exFAT driver (Samsung, GPL-2.0) and the
  SDK's AXP2202 charger driver, among the Brick's own changes.
- **The device tree**, `buildroot/board/brick/dts`: **Allwinner's** A133
  device tree as it came on the Brick, decompiled and cut down to what
  plastron uses, with Allwinner's names for its parts.
- **U-Boot** at 5e3b01c (GPL-2.0-or-later), https://u-boot.org, with
  plastron's patches for the A133 and the Brick
  (`buildroot/board/brick/u-boot/patches`).
- **Trusted Firmware-A** at 5103554 (BSD-3-Clause),
  https://www.trustedfirmware.org: its BL31.
- **Two closed parts**, not covered by plastron's license, and neither in
  the image nor in its release: the image only links to them in the
  card's boot partition (`closed/`), where ZyperOS Installer puts each
  player's own copy, fetched from where they are published and checked
  against the sums plastron's build checks:
  - **Imagination Technologies'** PowerVR DDK 1.11@5516664 userspace
    libraries and firmware for the GE8300 GPU (OpenGL ES, EGL), under
    Imagination's terms, as Allwinner ships them for the A133.
  - **XRadio's** firmware for the XR829 Wi-Fi and Bluetooth chip, with no
    license stated.

  Both as Creality's Sonic Pad SDK has them.

## R36S (a start, no image yet)

- **The device tree**, `rk3326-gameconsole-r36s.dts`,
  `rk3326-gameconsole-r3xs.dtsi` and `rk3326-device-group-r36.dtsi`
  (GPL-2.0-or-later or MIT), (c) JELOS, as ROCKNIX's 20260901 release has
  them (https://github.com/ROCKNIX/distribution, `projects/ROCKNIX/devices/
  RK3326/linux/dts/rockchip/`), unchanged, on the Pixel 2's `rk3326.dtsi`.
- **Linux** as the Pixel 2's, above, with `board/r36s/linux-r36s.fragment`.
- **The panels' overlays**, `board/r36s/overlays/panel-*.dts` and their
  `.dtbo` builds: facts (each panel's init sequence, mode, size and DSI
  settings) read by `scripts/r36s-panel.py` out of the stock R36S device
  trees in https://github.com/lcdyk0517/arkos4clone (MIT, (c) 2025 lcdyk),
  commit 94d5431f070857736ae2ebe40e567608a08db47d,
  `boot/dArkOS/consoles/origin panel*/`. Panel 0's init sequence is also in
  ArkOS's kernel (https://github.com/christianhaitian/linux, branch rg351,
  `rk3326-r35s-linux.dts`, GPL-2.0+ OR MIT) and panel 4v22's in
  https://github.com/sudowaffles/dtb-r36s-v30-20251811 (GPL-2.0).
  `board/r36s/overlays/README` lists which file each comes from.

## Files in this repository that aren't plastron's

```
  buildroot/board/px2/patches/linux/
                   Patches to the Linux kernel, from ROCKNIX and from
                   kernel.org, and our own. GPL-2.0, as the kernel is.

  buildroot/board/px2/dts/
                   The Pixel 2 device tree, from ROCKNIX, (c) GameKiddy and
                   Rockchip. GPL-2.0+ OR MIT, as each file states.

  buildroot/board/r36s/dts/
                   The R36S device tree, from ROCKNIX, (c) JELOS.
                   GPL-2.0+ OR MIT, as each file states.

  buildroot/board/r36s/overlays/
                   The R36S panels' overlays, made by scripts/r36s-panel.py
                   from the stock device trees in lcdyk0517/arkos4clone
                   (MIT). Its README says which panel comes from which.

  buildroot/board/px2/linux.config.rocknix
                   ROCKNIX's kernel config for the RK3326, which
                   scripts/kernel-config.sh starts from.

  buildroot/board/px2/u-boot/
                   Patches and sources for U-Boot, from ROCKNIX and
                   Hardkernel, and our own. GPL-2.0+, as U-Boot is.

  buildroot/board/px2/bootloader/
                   The Pixel 2's bootloader, made by make bootloader: our
                   U-Boot (GPL-2.0+), built from source, with Rockchip's
                   prebuilt BL31, DDR init and miniloader, redistributed
                   unmodified under Rockchip's terms
                   (github.com/rockchip-linux/rkbin, the commits
                   scripts/build-bootloader.sh pins).

  buildroot/board/rg35xxsp/patches/linux/
                   Patches to the Linux kernel: ROCKNIX's H700 stack as
                   published, regenerated against 7.2.0 where its context no
                   longer applied, and our own. GPL-2.0, as the kernel is.

  buildroot/board/rg35xxsp/dts/
                   The RG35XX SP device trees, our own, over the H700 chain
                   ROCKNIX's patches add. GPL-2.0 or MIT, as each file states.

  buildroot/board/rg35xxsp/u-boot/
                   U-Boot's configuration fragment and two patches for the
                   SP: ROCKNIX's H700 U-Boot patches and our own. GPL-2.0+,
                   as U-Boot is.

  buildroot/board/rg35xxsp/bootloader/
                   The SP's boot loader, made by make rg35xxsp-bootloader:
                   TF-A's BL31 (BSD-3-Clause) and our U-Boot (GPL-2.0+),
                   both built from source, in the one file genimage writes
                   (scripts/build-rg35xxsp-bootloader.sh pins both commits).

  buildroot/board/rg35xxsp/firmware/panels/
                   ROCKNIX's panel descriptors for the SP, unchanged, under
                   ROCKNIX's terms. ROCKNIX publishes no licence text for
                   them; its LICENSE.md, which does not name them, is beside
                   them, and board/rg35xxsp/README.md says so.

  buildroot/board/brick/linux/patches/
                   Patches to Allwinner's Linux 4.9, our own, bringing in
                   mainline Linux's exFAT driver and the SDK's AXP2202
                   charger driver. GPL-2.0, as the kernel is.

  buildroot/board/brick/dts/
                   The Brick's device tree: Allwinner's A133 device tree as
                   it came on the Brick, decompiled and cut down. GPL-2.0,
                   as the kernel is.

  buildroot/board/brick/u-boot/patches/
                   Patches to U-Boot for the A133 and the Brick, our own.
                   GPL-2.0+, as U-Boot is.

  buildroot/board/brick/bootloader/
                   The Brick's boot loader, made by make brick-bootloader:
                   our U-Boot (GPL-2.0+) and TF-A's BL31 (BSD-3-Clause),
                   both built from source.

  buildroot/package/splash/frames.bin, frames-brick.bin,
  frames-brick-light.bin
                   ZyperOS's boot animation, Zyper, from ZyperOS's
                   tools/genboot.py. GPL-3.0-or-later.
```
