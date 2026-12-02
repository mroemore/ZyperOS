# The Anbernic RG35XX SP (Allwinner H700)

What this folder holds, what the card ends up with, and where each part that
is not plastron's comes from. `THIRD-PARTY.md` (the repository's, and the
card's `Licenses` folder) carries the licence summary; this file carries the
pins: versions, commits and sha256 sums.

```
  rg35xxsp.flavor, rg35xxsp.config   the Buildroot flavour and ZyperOS's layer
  linux-rg35xxsp.config              the unit's kernel config
  linux-rg35xxsp.fragment            this port's kernel changes, checked line by line
  patches/linux/                     ROCKNIX's H700 patch stack (patches/linux/README)
  dts/                               the two device trees (dts/README)
  firmware/                          the panel descriptors the kernel embeds
  u-boot/                            the U-Boot fragment and its two patches
  bootloader/                        u-boot-sunxi-with-spl.bin, TF-A + U-Boot, built
  boot-prelude.cmd, boot-slot.cmd    the boot script
  genimage.cfg, post-image.sh        the card
```

`scripts/build-rg35xxsp-kernel.sh` builds the kernel alone; `make rg35xxsp`
builds the whole card, with the same kernel in it.

## The kernel, and the firmware it embeds

The kernel is kernel.org's 7.2.0 with `patches/linux` applied.
`linux-rg35xxsp.config` names five files in `CONFIG_EXTRA_FIRMWARE`, copied
into the kernel tree's `external-firmware/` (`CONFIG_EXTRA_FIRMWARE_DIR`) by
`scripts/build-rg35xxsp-kernel.sh` and, in the Buildroot build, by
`buildroot/external.mk` before the kernel builds. They are built into `Image`:

| file in `external-firmware/` | what it is | source | licence |
| --- | --- | --- | --- |
| `panels/anbernic,rg35xx-plus-panel.panel` | the unit's panel descriptor | ROCKNIX (below) | ROCKNIX's terms (below) |
| `panels/anbernic,rg35xx-sp-v2-panel.panel` | the v2 panel's descriptor | ROCKNIX (below) | ROCKNIX's terms (below) |
| `rtw88/rtw8821c_fw.bin` | the RTL8821CS's Wi-Fi firmware | Buildroot's `linux-firmware` package | `LICENCE.rtlwifi_firmware.txt` |
| `regulatory.db` | wireless-regdb's channel database | Buildroot's `wireless-regdb` package | ISC |
| `regulatory.db.p7s` | its signature | Buildroot's `wireless-regdb` package | ISC |

Only the two panels are kept in this repository. The other three are taken
from the Buildroot packages `rg35xxsp_defconfig` already selects
(`BR2_PACKAGE_LINUX_FIRMWARE_RTL_RTW88` and `BR2_PACKAGE_WIRELESS_REGDB`), at
the versions Buildroot 2026.02.3 pins, checked against the sha256 sums in
Buildroot's own `.hash` files; Buildroot also installs the same files, with
their licence texts, in the card's `/lib/firmware`.

**Why they are embedded at all.** The panel driver (`CONFIG_DRM_PANEL_MIPI`),
rtw88 (`CONFIG_RTW88_SDIO`) and cfg80211 (`CONFIG_CFG80211`) are built in, and
they probe when the built-in SDIO and SPI buses come up, before the
initramfs's `rootswitch` has mounted the card's squashfs root. `/lib/firmware`
does not exist yet at that point, so the firmware loader has nothing to read:
a driver without the blob built into `Image` fails its probe, and the panel
stays dark or the Wi-Fi never appears. Embedded blobs are the same bytes
Buildroot installs, not a second copy with a life of its own.

### The panels

Both files are ROCKNIX's, from

    https://github.com/ROCKNIX/distribution
    commit e1ccfe503e722df800d8d5cc47280d4f9916739b (2026-11-28)
    projects/ROCKNIX/packages/linux-firmware/kernel-firmware/extra-firmware/panels/

and are byte-identical to the files at that commit:

| file | sha256 |
| --- | --- |
| `anbernic,rg35xx-plus-panel.panel` | `9aaee6fe776a45cc83596bc8df76184c2f3fba8be1b551b2b8224b5bc347afaa` |
| `anbernic,rg35xx-sp-v2-panel.panel` | `2251794f1454376faac2c50438a517c1ef76501509b6f4d505a2c5d64bcf6e4f` |

`anbernic,rg35xx-plus-panel.panel` is the 640x480 panel the port's unit has
(`sun50i-h700-anbernic-rg35xxsp-zyperos.dtb`); `anbernic,rg35xx-sp-v2-panel.panel`
is for a unit with the v2 panel
(`sun50i-h700-anbernic-rg35xxsp-v2panel-zyperos.dtb`). No other Anbernic
panel's descriptor is shipped: ten of them are in ROCKNIX's folder, and the
eight this board does not use are not this board's to carry.

`LICENSE.rocknix.md` beside them is ROCKNIX's own licence statement, verbatim
from the same commit (sha256
`61a24be2b0bc521542d0fa0a22f3452242609fd7570d982e17712a284de79ab4`). It says
the distribution's original software and scripts are GPL-2.0, and that
bundled works keep their own licences.

**Plainly: ROCKNIX publishes no licence text for these descriptors, and none
is published for them anywhere else.** They are data files describing panels
Anbernic's own firmware drives; ROCKNIX ships them inside its `kernel-firmware`
package (which declares `PKG_LICENSE="other"` for linux-firmware's mixed
contents) with no per-file text, and its `LICENSE.md` does not name them,
either as its own work or as a bundled work with a separate licence. They are
redistributed here exactly as ROCKNIX publishes them, under ROCKNIX's terms,
with that statement beside them. This is not a licence ZyperOS chooses for
them, and this file does not claim one.

### The Wi-Fi firmware and wireless-regdb

Both are Buildroot 2026.02.3's package files, from the upstream projects those
packages fetch:

| file | Buildroot pin | upstream | sha256 |
| --- | --- | --- | --- |
| `rtw88/rtw8821c_fw.bin` | `linux-firmware` 20251011 | kernel.org firmware tree, tag `20251011` | `2ef409bc418549fcf294061dd0cae1fc22fd9da79b60524950b25de18732f3f0` |
| `regulatory.db` | `wireless-regdb` 2026.05.30 | kernel.org wireless-regdb | `2fb33ca0074db573e05ef7dd50bb45b63c0ff98b7e852e1105ebad536fae8e6b` |
| `regulatory.db.p7s` | `wireless-regdb` 2026.05.30 | kernel.org wireless-regdb | `c941c08f51c93e46722293b85631604c3740d86c3de0c75f79aef50d2e919179` |

The `linux-firmware` tarball is `linux-firmware-20251011.tar.xz`, sha256
`b6c9a9c112b88417d985b87d6521b677fa2fa0d5d7ee5219c76dc8ca66945ad3` (Buildroot's
`package/linux-firmware/linux-firmware.hash`); its `WHENCE` declares the rtw88
files redistributable under `LICENCE.rtlwifi_firmware.txt`, sha256
`a61351665b4f264f6c631364f85b907d8f8f41f8b369533ef4021765f9f3b62e`, which is
the hash Buildroot's file gives. The `wireless-regdb` tarball is
`wireless-regdb-2026.05.30.tar.xz`, sha256
`8a27bfc081bafed8c24dd70fab0d96f098e5a0bfcd08d3da672595f225ab8993`, licence
`LICENSE`, ISC, sha256
`678b0df753c86198fc496d1f1033429bbd57f101472132ee7eaaf9f5e0a7fae1` (Buildroot's
`package/wireless-regdb/wireless-regdb.hash`).

`scripts/build-rg35xxsp-kernel.sh` fetches the same pins when it builds the
kernel alone, and stops on a hash it did not expect; the Buildroot build takes
them from the packages' own sources, which Buildroot has already checked.

### Bluetooth: not shipped, not built

The RTL8821CS carries a Bluetooth radio and the unit's own device tree wires
it to uart1, but this card has no way to use it, so neither its firmware nor
the kernel's Bluetooth stack is built:

- `rg35xxsp_defconfig` selects no BlueZ and no other Bluetooth userspace;
- the kernel's Bluetooth support was only modules (`CONFIG_BT=m`, with
  `CONFIG_BT_RTL=m` and `CONFIG_BT_HCIUART=m`), and nothing on the card loads
  them;
- neither device tree in `dts/` has a `bluetooth` node, so no HCI device is
  ever created.

`rtl_bt/rtl8821cs_fw.bin` and `rtl_bt/rtl8821cs_config.bin` (linux-firmware's
Realtek Bluetooth blobs, which the old `CONFIG_EXTRA_FIRMWARE` embedded) are
therefore gone from this board, and `CONFIG_BT` is off in the fragment. A
future port that wants Bluetooth adds the node, the driver and the two blobs
back together, and a licence entry for them.

## The boot loader

`bootloader/u-boot-sunxi-with-spl.bin` is committed, and is what `genimage.cfg`
writes 8 KiB into the card. It is Trusted Firmware-A's BL31 for the H616 with
U-Boot built around it, from

- Trusted Firmware-A `lts-v2.14.2`, commit
  `aa1793fff49a1b5a6a877c278a0df0a188e2b1f2`, BSD-3-Clause, `PLAT=sun50i_h616`;
- U-Boot v2026.04, commit `88dc2788777babfd6322fa655df549a019aa1e69`,
  GPL-2.0-or-later, `anbernic_rg35xx_h700_defconfig` with
  `u-boot/u-boot-rg35xxsp.fragment`, and two patches
  (`u-boot/patches/0001-h700-dram.patch`, from ROCKNIX's H700 U-Boot package,
  and `0002-axp717-charge-only-boot.patch`), both GPL-2.0-or-later as U-Boot
  is.

`scripts/build-rg35xxsp-bootloader.sh` builds it with both commits and their
sha256 sums pinned; `THIRD-PARTY.md` credits them. `make rg35xxsp-bootloader`
rebuilds it.

## The patches

`patches/linux/README` says which patches are ROCKNIX's, from which folder,
and which are plastron's or regenerated for 7.2.0. ROCKNIX's stack is pinned
to the commit above, the same one the panels come from; the files whose text
is ROCKNIX's are byte-identical to that commit's.
