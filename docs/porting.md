# Adding a handheld

This is the way to bring ZyperOS to a handheld it does not run on yet, in
the order a port is done. It is written from how the four handhelds it runs
on came in: the GKD Pixel 2 (RK3326S, the first), the TrimUI Brick (A133P),
the TrimUI Smart Pro (A133P, on the Brick's files) and the R36S (RK3326, on
the Pixel 2's). Their commits are the best examples there are:

    git log --reverse --oneline --grep='Smart Pro' --grep=smartpro
    git log --reverse --oneline -i --grep=r36s

Read [CONTRIBUTING.md](../CONTRIBUTING.md) first. Its rule, root cause and
not workarounds, holds for a port as for any change, and a port meets it
more than most: a value guessed for a handheld (a key code, a voltage, a
clock) is a workaround until it is measured or read from the handheld's own
firmware.

Start a "New device" issue (the form asks for what is needed) and come to
the [ZyperOS Discord](https://discord.gg/Ust8sE22Tm): each handheld in
testing gets a channel of its own, where its test cards are passed round.

## The pieces, and where each one lives

`<id>` is the handheld's id: lower case letters and digits only
(`pixel2`, `brick`, `smartpro`, `r36s`). It becomes C names
(`device_profile_<id>`, `<ID>_INPUT`), the card's `.userdata/<id>` folder,
the release's file names (`ZyperOS-v<version>-<id>.img.xz`) and the site's
`?device=<id>`, so pick it once.

| Part | Files | Step |
|---|---|---|
| The list of handhelds | `config/handhelds` → `src/device/handhelds.h` (`make device-files`) | 1 |
| The system image | `plastron/buildroot/board/<board>/` with its `<id>.flavor`, `plastron/buildroot/configs/<id>_defconfig`, a target in `plastron/Makefile` | 1 |
| The build and the card's layout | `src/device/<id>_build.c` → `config/device/<id>.mk`, `<id>.system` (`make device-files`) | 1 |
| The card's script | `sd/<id>/device.sh` | 1 |
| The keys | `src/device/<id>_input.h` | 1 |
| What the handheld is | `src/device/<id>_profile.c` | 2 |
| What it does at run time | `src/device/<backend>.c`, `<backend>_hw.c`, `<backend>_levels.h` | 1, 4 |
| Diatom, over a game | `diatom/port/<port>.c`, `diatom/port/<port>.mk` | 3 |
| The drawing for the tutorial and Controls | `src/device/<id>_model.c`, its art in `src/tourdevice.c` | 5 |
| The site's 3D model | `tools/build-<id>-model.py` → `site/models/<id>.glb` and its pictures | 5 |
| The site and the README | `site/devices.json`, `README.md` | 9 |
| The installer | one row of `DEVICES` in `installer/src-tauri/src/cards.rs`, and its copy in `installer/ui/app.js` | 8 |
| Its page | `docs/devices/<id>.md` | all |

The Smart Pro's `<backend>` and `<port>` are `brick`: a handheld whose board
is another's says so in its `_build.c` and runs that one's files.

## The rule for device code

Everything that is one handheld's lives in that handheld's own files, behind
the shared hooks (`plat_*` in `src/platform.h`, `diatom_port_*` in
`diatom/include/diatom_port.h`). Shared code asks the profile what the
handheld has (`plat_profile()`, `plat_has_rumble()`) and the platform what
it is doing. It never asks which handheld it is: no `if` on a device's name
in `src/` outside `src/device/`, in plastron's shared packages or in
`sd/zyperos/`. `make check-devices` runs `tools/devices-lint.py`, which
fails on that.

Where a new handheld needs something no profile field or hook says yet (a
lid that closes, a second screen, a shape of screen not seen before), add
the field or the hook, give every existing profile its value, and use it
from shared code by what it is, never by the device. Say so in the pull
request.

## Pick the device to copy

Copy the handheld closest to yours, part by part. The board (boot loader,
kernel, device tree) and the platform layer (display, GPU, sound, power)
may come from different ones.

| Your handheld | Its board, from | Its platform layer and Diatom port, from |
|---|---|---|
| Rockchip RK3326 on a mainline kernel (ROCKNIX's) | `r36s` (the Pixel 2's system, its own kernel fragment, device trees and boot partition) | `src/device/r36s.c` and `diatom/port/r36s.c`: each sets the `RK_*` switches and includes the Pixel 2's file |
| Allwinner A133 or A133P on Allwinner's 4.9 kernel, PowerVR GPU | `smartpro` (the Brick's files with its own device tree, boot loader and panel) | `brick` (the Smart Pro runs the Brick's files: `ZYDEV_BACKEND = brick`) |
| Another chip on a mainline kernel with DRM/KMS and Panfrost, for example the Allwinner H700 as ROCKNIX runs it | a new board, laid out as `r36s` is (a defconfig, a kernel fragment, the device tree, `boot-slots.cmd`, `genimage.cfg`, `post-image.sh`), with the chip's own U-Boot | the Pixel 2's display, GPU and input path (KMS, GBM, EGL, evdev) fits; its sound, backlight and battery are the RK817's, so a new `src/device/<id>.c` that copies what fits is cleaner than `#include "pixel2.c"` with new switches |

A switch inside a platform file names a feature (`RK_JACK`, `RK_STICKS`,
`RK_DMC`), never a device. That keeps the file shared and the rule above
true.

## 1. Boot, display, input

Goal: the card starts, the screen shows the launcher, every key reaches it.

**The image.** plastron builds it with Buildroot in Docker
([plastron/README.md](../plastron/README.md)). Copy the closest board:

- `plastron/buildroot/board/<board>/`: `genimage.cfg` (the card's
  partitions), `boot-prelude.cmd` and `boot-slots.cmd` (or the Brick's
  `boot-slot.cmd`: the start, and System Update's two system slots, A and
  B, which `board/zyperos/post-image-slots.sh` lays out for every
  handheld), `post-image.sh`, the kernel fragment (`linux-<id>.fragment`)
  or the kernel's patches, `dts/` (the device tree), and
  `rootfs-overlay/etc/default/*` for the board's own defaults (the data
  partition, the USB role, the jack, the crash log).
- `plastron/buildroot/configs/<id>_defconfig`, with
  `BR2_PLASTRON_DEVICE="<id>"`.
- Its flavor file, `plastron/buildroot/board/<board>/<id>.flavor`: plain
  `KEY=value` lines that `plastron/scripts/flavor.sh` reads and explains
  (`DEVICE=<id>`, `NAME`, `SOC`, `DEFCONFIG=<id>_defconfig`, `FRAGMENTS`,
  `OUTPUT=/work/output-<id>`). The shared scripts (`build.sh`,
  `release.sh`, `third-party.py`, the kernel scripts) read it and name no
  device; what is one chip's is keyed on `SOC`. `make -C plastron` builds
  it with `FLAVOR=<id>`. Add a target in `plastron/Makefile`, as `r36s` has.
- The boot animation's facts in the defconfig, or in the board's fragment
  when the splash comes from one, as on the R36S (`BR2_PACKAGE_SPLASH_FB`,
  `_FRAMES`, `_FRAMES_LIGHT`, `_PICTURES`, `_SLOW`;
  `package/splash/Config.in` says each). The Pixel 2's are the defaults.
- The boot partition's FAT label, at most 11 capitals (`R36SBOOT`,
  `SMARTBOOT`): the profile's `boot_label` and the installer read it.

The first build takes hours (the whole toolchain).

**The build.** `src/device/<id>_build.c` (`src/device/build.h`) says the
architecture, the platform layer and Diatom port it runs, the card's
partition numbers and the helpers its payload carries. Start with
`DEV_HELPER_UPDATE` and add the rest (ports, Home, Player 2) when each is
tried on one: the R36S's first card carried Home and System Update only.

**The list.** Add the id to `config/handhelds`, the one list of the
handhelds in the tree, then `make device-files`: it writes
`src/device/handhelds.h` (the C lists' X-macro) and `config/device/<id>.*`.
Nothing else lists it by hand: the Makefile, `src/profile.c`, the
generator, `check-device-compile` and the shot checks all read it.
`make check-devicegen` fails while a profile, a build, a card folder or a
`config/device` file disagrees with the list. A handheld listed there has
its build and its profile (step 2) both, so the first pull request carries
the two.

**The card's script.** `sd/<id>/device.sh` is sourced by
`sd/zyperos/launch.sh`: the card folder and the `HAS_*` switches for what
is on. Copy the closest one and turn off what is not tried.

**The keys.** `src/device/<id>_input.h` (`src/device/devinput.h`) is the
one table of the key codes and sticks the handheld sends, each mapped to a
logical button (`src/inmodel.h`). The launcher, Diatom
(`diatom/port/padmap.h`) and Home all read it. The codes come from
`evtest` on a real unit, or from its stock device tree until then; say which
in a comment.

**The platform layer.** `src/device/<backend>.c` (and its `_hw.c`) is what
the launcher asks the handheld. Every hook in `src/platform.h`,
`src/device.h`, `src/usbpeer.h`, `src/usbport.h` and `src/hwreport.h` ends
in one mark:

- `/* required */`: the platform file defines it (the display and its
  present, input, the levels, the backlight, the battery, the cable's
  address, the power key). About 27; nothing links without them.
- `/* optional: <default> */`: `src/platform_default.c` gives a weak
  default that says the handheld lacks the part, until the platform file
  defines its own. Add each when that part works.
- `/* shared: <file> */`: that file defines it for every handheld; a
  platform file never does.

Start with the required ones and add the rest part by part.
`make check-platform-hooks` finds each backend from `config/device/*.mk`
and fails on a required hook it lacks.

Checks: `make check-devicegen`, `make check-platform-hooks`, `make
check-plastron-flavors`, `make check-inmodel`, and on Linux `make
check-device-compile`. A first card is good when the screen, the keys
and the log come back (step 10).

## 2. The device profile

`src/device/<id>_profile.c` (`src/device/profile.h`) is plain data: facts,
never guesses, each with where it came from.

- **Name:** `name` as people call it, `short_name` as one handheld names
  another, `kernel` for About's thanks.
- **Folders:** `userdata` (the id) and `boot_label`.
- **Screen:** the panel's pixels as it scans, its `turn`, the lit area in
  millimetres, the aspect. The canvas follows from it (`src/canvas.h`):
  768 units high and as wide as the shape, 1024 on 4:3, 1368 on 16:9, any
  shape from 1:1 to 2:1 (`check-devices` takes what the canvas takes).
- **Buttons as printed** (`dev_button`): every control once, its label as
  the case prints it ("FN" where the R36S's MENU says FN), its cap (round,
  pill, rocker, d-pad, shoulder, stick) and its mark (DESIGN.md 11.9). A
  vendor's logo is never a mark: the key is then its word, as the Brick's
  MENU.
- **Chords** (`dev_chords`): how brightness is changed (keys of its own,
  or MENU with a volume key), MENU seen when let go, Home on MENU+START, the
  battery's lights on L2+R2, a left stick that moves as the d-pad.
- **Input:** `.input = <ID>_INPUT`, and `sdl_pad` for PICO-8 where known.
- **What it has:** Bluetooth, Wi-Fi (none, adapter, built in), GPU shaders
  and GPU cores, one speaker or two, a mute switch, rumble, Screen Colors,
  Player 2 and the Link Cable. A feature is on when it was tried on one, not
  before.
- **Power:** `thermal_zones` by the device tree's names, `batt_empty_mv`.
- **Model:** `.model = &td_model_<id>`, or `NULL` until step 5.

With its id in `config/handhelds` (step 1), the host build links it,
`--device <id>` wears it and every check that poses each handheld takes
it. Give it its facts in `tools/devices-check.c`, as each handheld there
has. Look at it on the computer:

    build-native/zyperos --shot /tmp/tour.png --device <id> --tour menu 2000

Checks: `make check-devices`, `make check-inmodel`.

## 3. Diatom

`diatom/port/<port>.c` is Diatom's side of the handheld: the
`diatom_port_*` functions in `diatom/include/diatom_port.h`. They are the
picture (`present`, the GPU path, the planes, the overlay and the border),
the sound (`audio_write`, `audio_set`, mute), the keys and sticks
(`input_poll`, `input_state`, `input_axes`), rumble, the volume and
brightness bar (`level_*`), the power and clock (`power`, `fast_clock`)
and the low battery. A port on another's board is that one's file with its
own keys, as `diatom/port/r36s.c` is. Its libraries and extra sources go
in `diatom/port/<port>.mk` (a port on another's hardware includes that
one's, as `r36s.mk` includes `pixel2.mk`); `diatom/Makefile` names no
port. Add the port's line to `check-device-compile`'s Diatom part.

Checks: Diatom's own (`make -C diatom check`), and `make
check-device-compile` on Linux.

## 4. Audio, power, battery, charging

These live in the platform layer, `src/device/<backend>.c`, with the
numbers in `src/device/<backend>_levels.h` (the Pixel 2's and the Brick's
say how each was found):

- **Volume:** which mixer control, the window the 21 positions span for the
  speaker and the headphones (set by ear on a unit, a game playing), the
  boost cells past the top, and how the jack is read, if it is.
- **Brightness:** the backlight's rungs and the boost over the top (a
  gamma table where the display has one, as the R36S's tree adds).
- **Battery:** the fuel gauge or the PMIC's level, the empty voltage under
  load, charging from the charger's own state.
- **Charging while off, the charge limit, the side lights:** plastron's
  `gauge` and `lastoff` packages, with the board's defaults in
  `rootfs-overlay/etc/default/`.
- **The log pack's report:** `src/device/<backend>_hw.c`, `plat_hw_facts`.

Every number comes from the handheld's stock firmware (its device tree, its
scripts, its kernel's driver) or from a measurement on a unit, said where it
is used. Copy the mechanism the stock firmware uses, as CONTRIBUTING.md
says.

Checks: `make check-battempty`, `make check-devices`, and on Linux `make
check-device-compile`.

## 5. The 3D model and the drawing

There are two models of a handheld, and each wants calipers and photos of a
real one (the R36S's came from the maker's photos and iFixit's teardown;
`docs/devices/r36s.md`, "Measurements" and "Photos" say what to send).

**The launcher's drawing** (the tutorial beside its lessons, the Controls
tab, desk mode's window and the Simulator): `src/device/<id>_model.c`
(`src/device/td_model.h`). It holds each key's place on its face in
millimetres, the views the tutorial turns to, the kept boxes for its
textures, and `flat`, the handheld drawn flat for the two windows. Its body
is drawn by code in `src/tourdevice.c`, chosen by the model's `art`: the
Brick and the R36S share one art (a slab with a back ledge) with their own
measures, the Pixel 2 and the Smart Pro have their own. A handheld shaped
like one of them takes that art with its own measures; another shape needs
an art of its own there. Then `make handhelds` writes the Simulator's copy.

Checks: `make check-model` (every key once, the views, the kept boxes; add
the handheld's facts in `tools/model-check.c`), `make check-handhelds`,
`make check-tour-shots`, and `make check-keymap` for a button no handheld
had before.

**The site's model:** `tools/build-<id>-model.py`, a Blender script, writes
`site/models/<id>.glb` and its poster, thumb and music pictures
(`site/models/README.md` says how the Pixel 2's was made and reviewed). The
site's hero picker reads `site/devices.json` (step 9) and puts that model
on the stage. `video/device/render-device.py` renders it for the videos.

## 6. Controls, tutorial chords, glyphs

Nothing here is written per handheld: the screens draw from the profile.

- **Glyphs** (DESIGN.md 11.9): a screen names a button by its id's name
  ("A", "SELECT", "L1") and the glyph is the one this handheld prints, from
  its `buttons` table. A chord is named by what it does
  (`dev_role_keys`), so each handheld says its own.
- **MENU > Controls and a game's Controls tab** (DESIGN.md 11.28):
  `src/controls.c`, drawn in this handheld's glyphs beside its drawing.
- **The tutorial** (DESIGN.md 11.10): every lesson answers from the input
  engine (`src/inengine.h`), with this handheld's chords and its MENU word.
- **Hotkeys** (DESIGN.md 11.61): the capture screens read the logical
  buttons.

Look at each on the computer with `--device <id>`, in both themes, and in
desk mode (`tools/desk run --device <id>`).

Checks: `make check-inmodel` (every code, stick, chord and lesson),
`make check-controls`, `make check-controls-shots`, `make
check-tour-chords`, `make check-capture-glyphs`, `make check-hotkeys`.

## 7. Strings and shots

A string must fit on every handheld it is drawn on. `tools/i18n-shots.py`
shoots every screen in every language as each handheld in
`config/handhelds`, and so do the other shot checks (`about-shot-check`,
`confirm-fit-check`, `capture-glyphs-check`, `tour-chords-check`,
`saver-place-check`, `tour-shot-check`'s Leave a Game): they read the
list through `tools/handhelds.py`, so a handheld is shot from the day it
is listed. The boot screen's checks (`tools/bootslow-check.c`,
`tools/bootword-check.py`) keep a row of facts a handheld (its frames,
their folder, turned or not) and fail on a listed handheld with none. A
line that
names the handheld's own key goes through the profile (`dev_menu_word`),
never a new string per device. A handheld with a new canvas (a 16:9 or a
square screen) needs its layouts looked at too: `--controls-fit` and the
shots say what is cut.

Checks: `make check-i18n-shots`, `make check-about-shots`, `make
check-confirm`. They are heavy: run them under a heavy slot
(`python3 tools/check-run.py check-i18n-shots`).

## 8. The installer

ZyperOS Installer ([installer/README.md](../installer/README.md)) knows
each handheld from one row of `DEVICES` in
`installer/src-tauri/src/cards.rs`: its id, its name as the profile says
it, its name in a sentence ("the R36S"), the line under its button, its
boot label, the variable that names a test image (`ZYPEROS_<ID>_IMAGE`),
whether it runs the Brick's system (the Brick's card layout, closed files
and update), and its boards where a card differs by board. Nothing else in
the installer names a device. Add the row, and the same words in
`installer/ui/app.js`'s `DEVICES`, which draws the page's device buttons.
The tests hold the row to the profile's `name` and `boot_label` and to
`ZYDEV_BACKEND` in `config/device/<id>.mk`, and the page's copy to the row.

A handheld whose boards differ in a way the card must know (the R36S's
panels) has a module of its own for the choice, as
`installer/src-tauri/src/r36s.rs` is, named in its row's `boards`. The
installer offers a test device only for an image file the tester picks,
until a release carries it. At that first release its id joins
`config/devices` and the `CARRIED` list in `app.js`.

Checks: `make check-installer`, and the Rust tests (`cargo test --locked`
in `installer/src-tauri`, which CI runs).

## 9. The site and the README

- `site/devices.json`: one entry a handheld, with `"test": true` until a
  release carries it. Copy the R36S's: its name, size, color, model and
  pictures, captures, facts, what it is missing and why, and its own lines.
  `make check-site-devices` builds the site with made-up handhelds added
  and opens it in headless Chrome at a computer's and a phone's width.
- `README.md`: its line under the handhelds, saying plainly what works and
  what does not yet.
- `docs/devices/<id>.md`: its page, laid out as
  [docs/devices/r36s.md](devices/r36s.md) is: tried on a real unit (a
  table, part by part), what is done, which boards there are, the hardware
  with where each fact comes from, the boot loader, the kernel, a test card
  (building, flashing, what differs from a release, logs back), what is
  left in order, what to ask a tester, and what only a real unit can
  answer.

## 10. Release and test cards

**A test card** is one image built to test a change on one handheld:

    make -C plastron <id> DEV_KEYS=

It writes `plastron/out/<id>-sdcard.img`. Testers get it in the handheld's
Discord channel, with a short list of what changed, what to test and how
to write it (ZyperOS Installer, Image file). The maintainer publishes it as
a pre-release of its own; it is never a release. The card's log is in
`zyperos-setup.txt` on the boot partition and in `.userdata/<id>/logs/` on
the games partition; File Transfer's **Download logs** gets them too.

**A release** carries a handheld from the version a tester has passed it:
it joins `config/devices` then, never before, and stays. It needs its
`res/update/min-system-<id>` for System Update; in its flavor file
`RELEASE=1`, `SYSTEM_BOOT` for the boot files System Update's system pack
carries beside the kernel, and `IMAGE_NEEDS` for the programs the image
must carry; a `board/<board>/release-sources.sh` that lists what is built
outside Buildroot (even nothing; `release.sh` refuses a released board
without one); a `release-<id>` target in `plastron/Makefile`; and a
`Tested on <id>: <who, on what>` line in the release notes
(`docs/releases/README.md`). `third-party.py` takes its name from the
flavor's `NAME`. A handheld that
needs closed files (the Brick's GPU and Wi-Fi) has them fetched by the
installer onto the player's card, never in the image or the release.

Checks: `make check-plastron-flavors`, `make check-release-devices`,
`make check-third-party-rows`.

## 11. The checks

Run the checks for what you changed (`make check-<name>`; each one's row is
in [docs/building.md](building.md)). For a new handheld:

| Check | What it holds |
|---|---|
| `check-devices` | the profile whole, and no device by name in shared code |
| `check-devicegen` | `config/device/<id>.*` is what its `_build.c` says, and `config/handhelds` agrees with every other list |
| `check-platform-hooks` | the platform layer defines every required hook |
| `check-plastron-flavors` | the flavor files agree with the configs |
| `check-device-compile` | every device file compiles (Linux, CI's `devices` job) |
| `check-inmodel` | every key, stick, chord and tutorial lesson |
| `check-model`, `check-handhelds` | the drawing and the Simulator's copy |
| `check-tour-shots`, `check-tour-chords` | the tutorial on it |
| `check-controls`, `check-controls-shots`, `check-capture-glyphs` | Controls and Hotkeys in its glyphs |
| `check-i18n-shots`, `check-about-shots`, `check-confirm` | every string fits |
| `check-site-devices` | the site with its entry |
| `check-installer` | the installer |
| `check-release-devices` | at its first release |
| `check-building-doc` | after adding a check |

A board may need its own check, as `check-smartpro-board` (the Smart Pro's
board is the Brick's but for its own lines) and `check-splash-r36s` (its
boot pictures are the Pixel 2's, turned) do: each is one file in
`mk/checks/`, with its row.

## Known gaps

What a porter still meets that is not made from the profile or the lists
yet. Each is said here so a port does not take it for a rule.

- **The drawing's body is code per shape.** `td_model.h`'s `td_art` and
  the art switch in `src/tourdevice.c` (`slab_draw`, `smartpro_draw`, the
  Pixel 2's) name each art. A handheld shaped like one of them takes that
  art with its own measures; a new shape adds an art there (step 5).
- **A lid has hooks now; a clamshell's close is still its own decision.**
  The lid is three optional hooks (`plat_lid_present`, `plat_lid_event` and
  `plat_lid_suspend`, src/platform.h) and one policy (src/lid.h): MP4 playing
  locks MP4's screen and the sound goes on, a game saves and suspends, a menu
  or the shelf suspends. The switch's bounce belongs in its device tree's
  `debounce-interval`, and a node that may probe late is looked for again
  rather than read once. A clamshell whose stock firmware treats a close
  differently (a download, a port) is a change to that policy, said in the
  "New device" issue; its platform file gives the three hooks and nothing
  else, and no lid's name reaches shared code.
- **Some of plastron's packages still name a device:** `package/usbdrive`
  takes the Brick's facts with `-DUSBDRIVE_BRICK` and `USBDRIVE_SMARTPRO`
  (`devices-lint` counts those six conditions as known, so they only go
  down), `package/diatom/diatom.mk` picks the GPU libraries on `brick`,
  `package/zyperos/zyperos.mk` installs the SSH tools on `pixel2` alone,
  and `plastron/Makefile` has a target a handheld. A new board reads what
  it needs from its own files; one of these that does not fit is moved
  into the board's files in the port, not given one more case.
- **Lists that stay by hand:** `check-device-compile`'s Diatom lines (one a
  port, each with its own libraries), `tools/desk`'s devices and panels,
  and the checks that test one feature on the handhelds that have it
  (`ingame-colors`, `loadstate`, `mp4views`, `coreopts-x`). Facts a
  handheld (`devices-check.c`, `model-check.c`, the boot screen's rows) are
  facts, not lists, and are given in the port.

## What makes a port mergeable

- **Root cause, not workarounds** (CONTRIBUTING.md). No delay against a
  race, no retry loop, no restart watch, no value lowered by guess.
- **Modular device code.** Its own files behind the shared hooks; no
  device name in a shared condition. `make check-devices` passes.
- **Evidence for every hardware fact.** A key code, a voltage, a panel, a
  clock or a GPIO says where it comes from: the stock firmware's device
  tree or scripts (with its version), upstream Linux, another firmware for
  it (ROCKNIX, Knulli, muOS, ArkOS) at a named commit, or a measurement on a
  unit. A fact not yet seen on a real unit is said to be untried.
- **No closed files beyond what the repository already accepts.** Closed
  firmware that a project redistributes under its own license (Rockchip's
  rkbin, linux-firmware) is listed in `plastron/THIRD-PARTY.md`. Closed
  libraries that ZyperOS may not pass on are never in the image or the
  release: the installer fetches them onto the player's card, as for the
  Brick. A port that needs a new one says so first.
- **Licenses.** Every source file has its SPDX line; code taken from another
  project keeps its license and its credit in `plastron/THIRD-PARTY.md` or
  `THIRD-PARTY-LICENSES.md`; art that is not ours never goes in.
- **A test card for testers,** and its results on the handheld's page.
- **The pull request's sections** (the template): Root cause ("Not a fix"
  for a new handheld), Why this is the proper fix (how the stock firmware
  and the other firmwares do it), Workaround?, What changes, Checked (the
  checks and the real unit), Not checked.

A port can come in parts, each a pull request that leaves every handheld
building: the board and a first test card, then the profile and the input,
then Diatom, then the drawing, and so on.
