#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# make check-test-card: tools/test-card.sh, against a git remote in a
# temporary folder and a stand-in gh on PATH, so nothing reaches GitHub.
#
#   1. --dry-run checks and prints, and changes nothing: no branch, no
#      release.
#   2. It refuses a release's version, a release candidate's (1.1.1-rc.7, and
#      the old 1.1.1-rc.1-smartpro-pads), a kit's, an image that is not
#      whole xz, one its .sha256 or SHA256SUMS disagrees with, notes without
#      their sections, a device with no profile at the commit, and a worktree
#      with changes not committed when no commit is named.
#   3. A real run: test/<version> pushed at the commit (a new branch, not a
#      force push), one gh release create as a pre-release that is never the
#      latest, tagged test/v<version> (never v<version>, which starts the
#      Release workflow) at that commit, with the image under its release name
#      and a SHA256SUMS; the sizes read back; the address printed. A second
#      run refuses the tag.
#   4. A branch already there: used when it has the commit, refused when not.
#   5. A commit whose release.yml would take the card's tag: refused.
#
#   sh tools/test-card-check.sh
set -u
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CARD=$ROOT/tools/test-card.sh
T=$(mktemp -d "${TMPDIR:-/tmp}/test-card-check.XXXXXX")
trap 'rm -rf "$T"' EXIT
FAIL=0
bad() { echo "check-test-card: $*" >&2; FAIL=1; }

for tool in git xz; do
	command -v $tool >/dev/null 2>&1 || { echo "check-test-card: skipped, no $tool"; exit 0; }
done
if command -v shellcheck >/dev/null 2>&1; then
	shellcheck "$CARD" "$0" || bad "shellcheck has findings"
fi

# The stand-in gh: what it is asked is in $T/gh.log; a release it made is
# a folder $T/gh/<tag> with its flags and its files' names and sizes
mkdir -p "$T/bin" "$T/gh"
cat > "$T/bin/gh" <<'EOF'
#!/bin/sh
echo "gh $*" >> "$GH_STATE.log"
case "$1 $2" in
"auth status") exit 0 ;;
"release view")
	tag=$3; d=$GH_STATE/$tag
	[ -d "$d" ] || { echo "release not found" >&2; exit 1; }
	case "$*" in
	*"--json assets"*) cat "$d/assets" ;;
	*"--json isPrerelease,isDraft"*) cat "$d/state" ;;
	*"--json url"*) echo "https://github.com/tarikbc/ZyperOS/releases/tag/$tag" ;;
	esac
	exit 0 ;;
"release create")
	tag=$3; shift 3; d=$GH_STATE/$tag; mkdir -p "$d"
	pre=false target=
	: > "$d/assets"
	while [ $# -gt 0 ]; do
		case $1 in
		--prerelease) pre=true ;;
		--latest=false) echo yes > "$d/notlatest" ;;
		--target) target=$2; shift ;;
		--repo | --title | --notes-file) [ "$1" != --notes-file ] || cp "$2" "$d/notes"; [ "$1" != --title ] || echo "$2" > "$d/title"; shift ;;
		-*) echo "stand-in gh: $1 not known" >&2; exit 1 ;;
		*) echo "$(basename "$1") $(wc -c < "$1" | tr -d ' ')" >> "$d/assets" ;;
		esac
		shift
	done
	echo "$pre false" > "$d/state"
	# GitHub makes the tag at the target
	git --git-dir="$GH_ORIGIN" tag "$tag" "$target"
	exit 0 ;;
esac
echo "stand-in gh: $* not known" >&2
exit 1
EOF
chmod +x "$T/bin/gh"
PATH=$T/bin:$PATH
GH_STATE=$T/gh GH_ORIGIN=$T/origin.git
export PATH GH_STATE GH_ORIGIN

# A remote and a checkout of it, with the Pixel 2's profile
G() { git -C "$T/work" -c user.name=check -c user.email=check@example.com -c commit.gpgsign=false "$@"; }
git init -q --bare "$T/origin.git"
git init -q "$T/work"
mkdir -p "$T/work/src/device"
printf 'static const struct profile p = {\n\t.name = "GKD Pixel 2",\n};\n' > "$T/work/src/device/pixel2_profile.c"
G add -A && G commit -q -m one && G remote add origin "$T/origin.git" && G push -q origin HEAD:refs/heads/main
C1=$(G rev-parse HEAD)
echo two > "$T/work/two" && G add two && G commit -q -m two
C2=$(G rev-parse HEAD)

# An image, its checksum beside it, and notes
mkdir -p "$T/img"
IMG=$T/img/ZyperOS-v1.1.1-memtest.2-pixel2.img.xz
head -c 65536 /dev/zero | xz -c > "$IMG"
sum() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | awk '{ print $1 }'; }
echo "$(sum "$IMG")  $(basename "$IMG")" > "$IMG.sha256"
NOTES=$T/notes.md
cat > "$NOTES" <<'EOF'
## What changed

- The memory test runs at every speed

## What to test

Start it and leave it for an hour.

## How to write it

Open ZyperOS Installer, choose Image file and pick the .img.xz.
EOF

# card ARGS...: run it in the checkout, its output in $T/out
card() { (cd "$T/work" && sh "$CARD" "$@") > "$T/out" 2>&1; }
has() { grep -qF -- "$1" "$T/out" || bad "$2: no \"$1\" in what it said: $(cat "$T/out")"; }
refuses() {
	why=$1; shift
	if card "$@"; then bad "$why: it went on"; else has "$why" "$*"; fi
}
nothing_changed() {
	[ -z "$(git --git-dir="$T/origin.git" for-each-ref refs/heads/test refs/tags)" ] || bad "$1: the remote changed"
	! grep -q 'release create' "$GH_STATE.log" 2>/dev/null || bad "$1: a release was made"
}

# 1. A dry run
if card --dry-run "$IMG" pixel2 "$NOTES"; then
	has "ZyperOS 1.1.1-memtest.2 (test card for GKD Pixel 2)" "dry run's title"
	has "push origin $C2:refs/heads/test/1.1.1-memtest.2" "dry run's push"
	has "gh release create test/v1.1.1-memtest.2 --repo tarikbc/ZyperOS --target $C2 --prerelease --latest=false" "dry run's release"
	has "matches ZyperOS-v1.1.1-memtest.2-pixel2.img.xz.sha256" "dry run's checksum"
	has "| **A test card for the GKD Pixel 2, not a release.**" "dry run's notes"
	has "| Built from $C2 on [test/1.1.1-memtest.2]" "dry run's notes"
else
	bad "the dry run failed: $(cat "$T/out")"
fi
nothing_changed "the dry run"

# Another name, with --version: it goes up under its release name
cp "$IMG" "$T/img/pads4.img.xz"
card --dry-run --version 1.1.1-smartpro-pads.4 "$T/img/pads4.img.xz" pixel2 "$NOTES" || bad "--version: $(cat "$T/out")"
has "ZyperOS-v1.1.1-smartpro-pads.4-pixel2.img.xz (" "--version's name"
has "no checksum beside it" "--version's checksum"

# 2. What it refuses
refuses "a release candidate's version" --dry-run --version 1.1.1-rc.7 "$IMG" pixel2 "$NOTES"
refuses "a release candidate's version" --dry-run --version 1.1.1-rc.1-smartpro-pads "$IMG" pixel2 "$NOTES"
refuses "a test kit's version" --dry-run --version 1.0.7-kit.1 "$IMG" pixel2 "$NOTES"
refuses "a release's version" --dry-run --version 1.1.1 "$IMG" pixel2 "$NOTES"
refuses "is not <x.y.z>-<words>" --dry-run --version 1.1.1-Big_Test "$IMG" pixel2 "$NOTES"
refuses "name its version with --version" --dry-run "$T/img/pads4.img.xz" pixel2 "$NOTES"
refuses "has no src/device/r36s_profile.c" --dry-run --version 1.1.1-r36s-test.8 "$IMG" r36s "$NOTES"
cp "$IMG" "$T/img/ZyperOS-v1.1.1-memtest.9-pixel2.img.xz"
echo "$(printf '0%.0s' $(seq 64))  ZyperOS-v1.1.1-memtest.9-pixel2.img.xz" > "$T/img/ZyperOS-v1.1.1-memtest.9-pixel2.img.xz.sha256"
refuses ".sha256 says" --dry-run "$T/img/ZyperOS-v1.1.1-memtest.9-pixel2.img.xz" pixel2 "$NOTES"
mkdir -p "$T/sums"
cp "$IMG" "$T/sums/ZyperOS-v1.1.1-memtest.9-pixel2.img.xz"
echo "$(printf '1%.0s' $(seq 64)) *ZyperOS-v1.1.1-memtest.9-pixel2.img.xz" > "$T/sums/SHA256SUMS"
refuses "SHA256SUMS says" --dry-run "$T/sums/ZyperOS-v1.1.1-memtest.9-pixel2.img.xz" pixel2 "$NOTES"
printf 'not xz' > "$T/img/ZyperOS-v1.1.1-memtest.8-pixel2.img.xz"
refuses "is not a whole xz file" --dry-run "$T/img/ZyperOS-v1.1.1-memtest.8-pixel2.img.xz" pixel2 "$NOTES"
sed '/^- /d' "$NOTES" > "$T/nolist.md"
refuses "\"## What changed\" section with a list" --dry-run "$IMG" pixel2 "$T/nolist.md"
sed 's/Image file/the image/' "$NOTES" > "$T/nohow.md"
refuses "that says Image file" --dry-run "$IMG" pixel2 "$T/nohow.md"
echo changed >> "$T/work/two"
refuses "has changes not committed" --dry-run "$IMG" pixel2 "$NOTES"
card --dry-run --commit HEAD "$IMG" pixel2 "$NOTES" || bad "a named commit in a changed worktree: $(cat "$T/out")"
G checkout -q -- two
nothing_changed "the refusals"

# 3. A real run, against the remote here and the stand-in gh
if card --commit "$C1" "$IMG" pixel2 "$NOTES"; then
	! grep -q -- '--force\|push -f\|+[0-9a-f]\{40\}:' "$T/out" || bad "a force push"
	has "https://github.com/tarikbc/ZyperOS/releases/tag/test/v1.1.1-memtest.2" "the address"
	has "ZyperOS-v1.1.1-memtest.2-pixel2.img.xz: $(wc -c < "$IMG" | tr -d ' ') bytes on GitHub" "the size read back"
else
	bad "the run failed: $(cat "$T/out")"
fi
[ "$(git --git-dir="$T/origin.git" rev-parse -q --verify refs/heads/test/1.1.1-memtest.2)" = "$C1" ] ||
	bad "test/1.1.1-memtest.2 is not at the card's commit on the remote"
[ "$(git --git-dir="$T/origin.git" rev-parse -q --verify "refs/tags/test/v1.1.1-memtest.2^{commit}")" = "$C1" ] ||
	bad "test/v1.1.1-memtest.2 is not at the card's commit"
[ "$(git --git-dir="$T/origin.git" rev-parse refs/heads/main)" = "$C1" ] || bad "main moved"
R=$GH_STATE/test/v1.1.1-memtest.2
[ "$(cat "$R/state" 2>/dev/null)" = "true false" ] || bad "the release is not a published pre-release"
[ -f "$R/notlatest" ] || bad "the release was not made with --latest=false"
[ "$(cat "$R/title" 2>/dev/null)" = "ZyperOS 1.1.1-memtest.2 (test card for GKD Pixel 2)" ] || bad "the title: $(cat "$R/title")"
[ "$(awk '{ print $1 }' "$R/assets" 2>/dev/null | tr '\n' ' ')" = "ZyperOS-v1.1.1-memtest.2-pixel2.img.xz SHA256SUMS " ] ||
	bad "the files: $(cat "$R/assets")"
grep -q "test card for the GKD Pixel 2, not a release" "$R/notes" || bad "the notes have no line that it is a test card"
grep -q "^- The memory test runs at every speed" "$R/notes" || bad "the notes lost what changed"
[ "$(grep -c 'release create' "$GH_STATE.log")" = 1 ] || bad "not one release create"
refuses "test/v1.1.1-memtest.2 is already tagged" "$IMG" pixel2 "$NOTES"

# 4. A branch already on the remote
G push -q origin "$C2:refs/heads/test/1.1.1-memtest.3"
card --dry-run --version 1.1.1-memtest.3 --commit "$C1" "$IMG" pixel2 "$NOTES" || bad "a branch with the commit: $(cat "$T/out")"
has "(test/1.1.1-memtest.3 is on GitHub already" "a branch with the commit"
grep -q "push origin" "$T/out" && bad "a branch with the commit is pushed again"
ORPHAN=$(echo other | git -C "$T/work" -c user.name=check -c user.email=check@example.com commit-tree "$(G rev-parse "$C1^{tree}")")
G push -q origin "$ORPHAN:refs/heads/test/1.1.1-memtest.4"
refuses "which doesn't have" --dry-run --version 1.1.1-memtest.4 --commit "$C1" "$IMG" pixel2 "$NOTES"

# 5. A commit whose Release workflow would start on the card's tag
mkdir -p "$T/work/.github/workflows"
printf 'on:\n  push:\n    tags: ["v[0-9]*", "test/*"]\n' > "$T/work/.github/workflows/release.yml"
G add -A && G commit -q -m trigger
refuses "would start the Release workflow (tags: test/*" --dry-run --version 1.1.1-memtest.5 "$IMG" pixel2 "$NOTES"

[ $FAIL = 0 ] && echo "check-test-card: ok"
exit $FAIL
