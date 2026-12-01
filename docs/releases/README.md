# Releases

Every ZyperOS version is one release on GitHub, tagged `v<version>`, with
these files for each device in [`config/devices`](../../config/devices)
(`<id>` is its id: `pixel2`, the GKD Pixel 2, today):

| File | What |
|---|---|
| `ZyperOS-v<version>-<id>.img.xz` | The device's card image |
| `ZyperOS-v<version>-<id>-sources.tar` | The licenses and sources of everything in it; for the libretro cores that `mk/fetch-vendor.sh` fetches, its `CORES-SOURCE.txt` points to the cores release |
| `ZyperOS-v<version>-<id>-update.zpk` | System Update's pack: every file of the image's ZyperOS folder (docs/updates.md) |
| `ZyperOS-<id>-update.txt` | System Update's list of those files, signed; no version in its name, so `releases/latest/download/` finds the newest |
| `ZyperOS-v<version>-<id>-system.zpk` | System Update's pack of the system itself (root, kernel, device tree), for a card with two system slots |
| `ZyperOS-<id>-system.txt` | Its list, signed, also with no version in its name |

and once for the release:

| File | What |
|---|---|
| `ZyperOS-Installer-<version>-macOS.zip` | ZyperOS Installer for macOS (Apple Silicon and Intel) |
| `ZyperOS-Installer-<version>-Windows.exe` | ZyperOS Installer for Windows 10 and 11 |
| `ZyperOS-Installer-<version>-amd64.deb` | ZyperOS Installer for Debian, Ubuntu and Mint |
| `ZyperOS-Installer-<version>-x86_64.rpm` | ZyperOS Installer for Fedora |
| `ZyperOS-Installer-<version>-macOS-update.tar.gz` and `.sig` | The macOS app again, for the installer's own update, with its signature |
| `ZyperOS-Installer-<version>-Windows.exe.sig` | The Windows exe's signature, for the installer's own update |
| `latest.json` | What the installer's own update reads (`releases/latest/download/latest.json`): the version, and each update file with its signature |
| `ZyperOS-v<version>-qemu.tar.xz` | The release in QEMU, for the [Simulator](../simulator.md) without plastron's build: `sdcard.img`, `Image` and `u-boot.bin`, with no SSH key in it (from 1.1.0; never in a test kit). `tools/qemu-run.sh fetch` downloads the latest release's, checked against `SHA256SUMS` ([qemu.md](../qemu.md)) |
| `ZyperOS-v<version>-qemu-sources.tar` | The sources of what only the QEMU image has: px2sim, and the kernel's and U-Boot's configuration for QEMU. Its other packages' are the Pixel 2's sources tar's, at the same versions; `tools/qemu-sources-check.sh` makes sure of it before the release is written |
| `SHA256SUMS` | The checksums of all of them |

The installer has ZyperOS's version and downloads the newest published
release's image, checked against its `SHA256SUMS`. A draft or a pre-release
(a version with a hyphen, `0.2.0-beta.1`) is never offered, but to a test
kit's own installer (Test kits, below), and a test card to none (Test cards,
below).

## The devices

`config/devices` lists the devices a release carries, one id a line. A device
joins it with its first release, never before, and then stays: System Update
and the installer read `releases/latest`, so a release without a device's
files would leave that device with nothing to find. Each listed device has
its profile (`src/device/<id>_profile.c`) and its `res/update/min-system-<id>`,
the oldest system image its ZyperOS folder runs on (`make
check-release-devices` checks both). From the list:

- `tools/release.sh` builds each device with plastron's `make release-<id>`,
  names, signs and checks its files, and writes one `SHA256SUMS` over all of
  them.
- The release workflow refuses a draft whose `SHA256SUMS` lacks a listed
  device's image.
- ZyperOS Installer offers the devices the newest release has an image
  (`ZyperOS-v<version>-<id>.img.xz`) for, and zyperos.com's download page has
  a card image button for each; a device with no image there is not offered.
- The Pages workflow counts every listed device's image downloads for the
  README's badge, every hour, a test card's left out.

The TrimUI Brick is not listed yet: its test kits have to pass first.

## Tested on

A release waits until each listed device passed its device test for that
version, on a real device with the release's own files. The release notes
say so, one line a device:

```
Tested on <id>: <who tested it, and on what>
```

for example `Tested on pixel2: Tarik, the release image on two Pixel 2s and
an update from 1.0.5`. The line starts at the beginning of its line, with no
list mark: "Tested on", the id exactly as `config/devices` has it, a colon, a
space, then the words. Put the lines in a `## Tested` section before Thanks,
a blank line between them. Both `--publish` forms of `tools/release.sh`
refuse a release whose notes lack the line for any listed device, name a
device that isn't listed, or have a "Tested on" line in another form
(`tools/release-devices.sh tested docs/releases/v<version>.md` says the same
without publishing). The section stays on GitHub: the Discord post leaves it
out, as it does Install and Thanks.

## Making one

1. Set the version: `tools/set-version.sh 0.2.0` (the Makefile's `VERSION`,
   and the installer's `Cargo.toml` and `Cargo.lock`; `make check-installer`
   says when they disagree). Merge it to main.
2. Write the release notes in `docs/releases/v<version>.md` and merge them.
   Their Thanks section names the sources tar, and the cores release
   (`https://github.com/tarikbc/ZyperOS/releases/tag/<CORES_TAG>`, the tag in
   `mk/fetch-vendor.sh`) for the libretro cores' sources.
3. On the Mac, in the main checkout on main, with plastron's checkout on its
   main: `make release` builds each listed device's image from this commit
   with plastron's release build (clean, so it takes a while, holding
   `/tmp/plastron-build-lock`) into `out/release/v<version>/`, signs System
   Update's lists when the key is there, and checks them. Nothing leaves the
   Mac. Try those exact files on each device: File Transfer's "Update
   ZyperOS" takes the update packs and lists from the computer. Each device
   that passes gets its `Tested on` line in the notes, merged to main.
   Then `tools/release.sh --publish-built` publishes the files as they are,
   with no second build, as step 4 does: it refuses unless they were built
   from main as GitHub has it now, or from the commit before main's changes
   to the notes' `Tested on` lines and nothing else, and still match their
   `SHA256SUMS`. If other work went into main after the build (build
   tooling, say), the release stays the commit that was built and tested:
   put the `Tested on` lines on a branch of that commit, run
   `tools/release.sh --publish-built` there, and merge the branch into main
   after. It refuses a branch whose commit isn't on main as GitHub has it.
4. Or `make release PUBLISH=1` builds them again the same way (the notes need
   their `Tested on` lines before it starts), signs System Update's lists
   with the key in `~/.config/zyperos/update-signing-key.pem`
   (`ZYPEROS_UPDATE_KEY`; it refuses without it once `res/update/keys` has a
   key), makes a **draft** release `v<version>` with each device's image, its
   sources, its update packs and lists, and `SHA256SUMS`, and pushes the
   tag. If a device's ZyperOS folder needs something new from its system
   image (a library, a driver), raise its `res/update/min-system-<id>` to
   this version first: devices with an older image are then told to use the
   installer.
5. The tag starts **Release** on GitHub (`.github/workflows/release.yml`): it
   builds the installer for macOS, Windows and Linux with its tests, signs
   the macOS and Windows update files with the installer's updater key (the
   `INSTALLER_UPDATER_KEY` secret; see `installer/README.md`), checks those
   signatures against the key the installer carries, adds the files and
   `latest.json` to the draft, puts them in `SHA256SUMS`, and publishes the
   release. A tag pushed with no draft waiting is refused, and so is one
   whose update files don't check out against that key.
6. `tools/release.sh` waits for that, then posts the notes in the Discord's
   #releases (`tools/discord-release.py`, with Zyper's token from
   `~/.config/zyperos/discord-bot.token`): the first paragraph, What's new,
   Updating and Good to know, with the release's link for the rest. If the
   wait was stopped, `tools/discord-release.py v<version>` posts them.

## Test kits

A test kit is how a device is tested before it joins `config/devices`: a
GitHub **pre-release** with a version like `1.0.6-kit.2`, for the devices
it names. GitHub never makes a pre-release the latest, so System Update
(its Test channel takes release candidates only), zyperos.com and every
installer pass it by; the kit's own installer
(version `1.0.6-kit.2`) offers that kit and nothing else, and updates
itself to the next release once there is one.

1. On a branch of its own off main: `tools/set-version.sh 1.0.6-kit.2`, and
   the kit's notes in `docs/releases/v1.0.6-kit.2.md`. Nothing else
   changes, and the branch is never merged: the tag keeps it.
2. `make release KIT=brick` (`tools/release.sh --kit brick`) builds those
   devices' images from it as step 3 does, into `out/release/v<version>/`,
   with no System Update files: no channel of System Update offers a kit.
3. `tools/release.sh --kit brick --publish-built` publishes those files,
   also after a change to only the notes, the installer, the workflows or
   the docs, none of which goes into the image; or `make release KIT=brick
   PUBLISH=1` builds them again first. Both refuse a
   version with no hyphen and a commit that changes more than the version
   and the notes from main; neither needs `Tested on` lines (the kit is the
   test) or posts in #releases (a kit's testers get it in its own thread).
   The Release workflow builds its installer as for a release, but for an
   `.rpm` (Tauri CLI 2.12 hands the version to the rpm crate as it is, and
   RPM versions can't have a hyphen), and checks that the draft has an image
   of at least one device.

## Release candidates

A release candidate is the version testers try before a release: a GitHub
**pre-release** tagged `v<version>-rc.<n>` (`1.1.1-rc.8`), for every device
in `config/devices`. GitHub never makes it the latest, so Stable's System
Update, zyperos.com and a release's installer pass it by. System Update's
**Test** channel offers it (docs/updates.md, "Channels"), so each candidate
carries System Update's packs and signed lists as a release does: a
candidate without them is passed by, as every one put up by hand before
`--rc` was (images, sources and `SHA256SUMS` only).

1. On a branch of its own off main: `tools/set-version.sh 1.1.1-rc.8`, and
   its notes in `docs/releases/v1.1.1-rc.8.md`, committed on that branch
   (until now a candidate's notes were only on its GitHub page). Their
   "## What's new" points are the update lists' What's New on the device
   (`tools/update-pack.py --notes`; with no such heading, every point of the
   file, Which file's included), so put the changes there. Nothing else
   changes, and the branch is never merged: the tag keeps it.
2. `make release RC=1` (`tools/release.sh --rc`) builds every listed
   device's image, packs and lists from it as step 3 does, into
   `out/release/v<version>/`, signed with the System Update key, and no QEMU
   image (fetch reads the latest). Try those files on the devices: File
   Transfer's "Update ZyperOS" takes the packs and lists from the computer.
3. `tools/release.sh --rc --publish-built` publishes those files as they
   are, also after a change to only the installer, the workflows, this
   script or the docs other than its notes (which are in its lists: a change
   to them builds again); or `make release RC=1 PUBLISH=1` builds them again
   first. Both refuse a version that is not `<a.b.c>-rc.<n>`, and a commit
   that changes more than the version and the notes from main; neither needs
   `Tested on` lines (the candidate is the test) or posts in #releases (its
   testers get it in the devices' channels). The draft is a pre-release; the
   tag starts the Release workflow, which builds its installer as for a kit
   (no `.rpm`, its version has a hyphen) and publishes it.
4. A version like `1.1.1-rc.8` is refused by a plain `tools/release.sh`
   and by `--kit`: only `--rc` makes one.

A test card (`tools/test-card.sh`, a tag `test/v<version>`) is never a
release candidate: the Test channel takes only tags `v<a.b.c>-rc.<n>`.

## Test cards

A test card is one card image made to try a change on one device before it
goes into a release: a fix for a tester's R36S, a memory test for a Pixel 2.
Each card is a GitHub **pre-release** of its own, named by its version, and
a release's, a release candidate's or a kit's page carries only its own
files, never a card's. (1.1.1-rc.1's page had R36S test.7 and the Smart Pro's
pad cards on it, which read as "it's rc7, but under rc1".)

- **Version:** `<x.y.z>-<words>`, like `1.1.1-r36s-test.7`,
  `1.1.1-memtest.2` or `1.1.1-smartpro-pads.4`: never a release's, a release
  candidate's (`-rc.N`) or a kit's (`-kit.N`). A new card is a new version.
- **Tag:** `test/v<version>` (`test/v1.1.1-memtest.2`), at the exact commit
  the card was built from, which is on the branch `test/<version>` on GitHub.
  The branch is pushed from that commit when it isn't there yet: a new
  branch, never a force push, never main. Never `v<version>`: a pushed tag
  runs the Release workflow (tags `v[0-9]*`) as the tagged commit has it,
  and a card's commit is often older than any rule in that workflow could
  be, so a card's tag must never match its trigger. The tag is not the
  branch's name either (`test/v1.1.1-memtest.2`, `test/1.1.1-memtest.2`), so
  neither name is ambiguous to git.
- **Title:** `ZyperOS <version> (test card for <device>)`, the device as its
  `src/device/<id>_profile.c` names it.
- **Files:** the image, `ZyperOS-v<version>-<id>.img.xz`, and a `SHA256SUMS`.
- **Notes:** a first line that it is a test card for that device, not a
  release, then the notes file's `## What changed` (a list), `## What to
  test` and `## How to write it`, which says ZyperOS Installer and Image file
  (for an R36S, also to pick its board on the installer's page), and last the
  commit, its branch and the image's checksum.

`tools/test-card.sh` does all of it in one step:

```
tools/test-card.sh [--dry-run] [--worktree DIR] [--commit REV] [--version V] IMAGE DEVICE NOTES
```

for example, in the worktree the card was built in:

```
tools/test-card.sh --dry-run ~/Documents/ZyperOS/images/ZyperOS-v1.1.1-r36s-test.7-r36s.img.xz r36s notes.md
```

It checks the image (`xz -t`, and its `.sha256` or the `SHA256SUMS` beside
it), the version, the tag (`git check-ref-format`, and no release trigger),
the notes and the commit (the worktree's HEAD, with no
changes not committed, or `--commit`), and stops when the tag or the release
is there already. Then it pushes the branch if needed, makes the pre-release
with `gh release create --prerelease --latest=false`, reads the files' sizes
back from GitHub and prints the release's address. `--dry-run` does the
checks and prints what it would do, changing nothing; `--version` names the
version of an image whose name doesn't say it, and the image goes up under
its release name. `make check-test-card` runs it against a git remote in a
temporary folder and a stand-in `gh`.

No installer and no System Update offers a card. System Update and
zyperos.com read `releases/latest`, which GitHub never makes a pre-release
(and the card is made with `--latest=false`, and has no update files). A
release's installer takes only a published release with no hyphen in its
version. A release candidate's or a kit's installer reads its own tag
(`v1.1.1-rc.7`) and nothing else, so a card beside it changes nothing for it.
The card's tag starts no workflow: the script refuses a tag that `v[0-9]*`
or the tag patterns in the commit's own `release.yml` would take. Its
release does start the Pages workflow on a commit from before #555, whose
`pages.yml` still runs at each release: that run fails at the github-pages
environment, which deploys from main alone, and changes nothing. The
downloads badge leaves a card's image out.

Why the image is built on the Mac and the installer on GitHub: the image's
inputs are on the Mac (the cores in `vendor/`, part fetched by
`mk/fetch-vendor.sh` and part built, and plastron's build volume), and the
installer builds anywhere, so GitHub's machines build it on all three
systems, the Mac's own included.
