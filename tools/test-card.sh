#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Publish a test card: one card image made to test a change on one device,
# as a GitHub pre-release of its own (docs/releases/README.md, "Test cards").
#
#   tools/test-card.sh [--dry-run] [--worktree DIR] [--commit REV]
#                      [--version VERSION] IMAGE DEVICE NOTES
#
#   IMAGE    the card image, ZyperOS-v<version>-<device>.img.xz. It is
#            checked with xz -t, and against IMAGE.sha256 or a SHA256SUMS
#            beside it when there is one
#   DEVICE   its device id (r36s, smartpro, pixel2): the commit's
#            src/device/<id>_profile.c names the device
#   NOTES    the notes, with a "## What changed" list, a "## What to test"
#            and a "## How to write it" that says ZyperOS Installer and
#            Image file (and, for an R36S, to pick the board). The page
#            starts with the line that it is a test card, not a release,
#            and ends with the commit, its branch and the image's checksum
#   --worktree DIR  the checkout the card was built in (default: here)
#   --commit REV    the commit it was built from (default: the worktree's
#                   HEAD, which then has to have no changes not committed)
#   --version V     the card's version, when the image's name doesn't say it
#                   (the image goes up as ZyperOS-v<V>-<device>.img.xz)
#   --dry-run       check everything, change nothing, and print what it would
#                   do
#
# The version is a test card's: <x.y.z>-<words>, like 1.1.1-r36s-test.7 or
# 1.1.1-memtest.2, never a release (1.1.1), a release candidate (-rc.N) or a
# test kit (-kit.N, tools/release.sh --kit). It makes:
#
#   - the branch test/<version> on GitHub at the commit, when the commit is
#     on no such branch yet (a plain push of a new branch: never a force
#     push, never main);
#   - the pre-release tagged test/v<version> at that exact commit, titled
#     "ZyperOS <version> (test card for <device>)", never the latest, with
#     the image and a SHA256SUMS;
#
# The tag is test/v<version>, never v<version>: a pushed tag runs the Release
# workflow (.github/workflows/release.yml, on tags v[0-9]*) as the TAGGED
# commit has it, and a card's commit is often from before any guard there
# could be, so a card's tag must never match that trigger. It refuses one
# that would, by v[0-9]* and by the commit's own release.yml.
#
# then checks the files' sizes on GitHub against the ones here and prints the
# release's address. It stops, changing nothing, when the tag or the release
# is there already. System Update reads releases/latest, which is never a
# pre-release, and ZyperOS Installer takes only a published release (a
# release candidate's installer, its own tag), so neither ever offers a card.
#
# make check-test-card runs it against a git remote in a temporary folder and
# a stand-in gh (tools/test-card-check.sh).
set -eu

REPO=tarikbc/ZyperOS
die() { echo "test-card: $*" >&2; exit 1; }
usage() {
	echo "usage: tools/test-card.sh [--dry-run] [--worktree DIR] [--commit REV] [--version VERSION] IMAGE DEVICE NOTES" >&2
	exit 2
}

DRY=0 DIR=. REV='' VERSION=''
while [ $# -gt 0 ]; do
	case $1 in
	--dry-run) DRY=1 ;;
	--worktree) [ $# -ge 2 ] || usage; DIR=$2; shift ;;
	--commit) [ $# -ge 2 ] || usage; REV=$2; shift ;;
	--version) [ $# -ge 2 ] || usage; VERSION=$2; shift ;;
	-h | --help) sed -n '3,/^set -eu/p' "$0" | sed '$d; s/^# \{0,1\}//'; exit 0 ;;
	-*) usage ;;
	*) break ;;
	esac
	shift
done
[ $# -eq 3 ] || usage
IMAGE=$1 DEVICE=$2 NOTES=$3

# Shown, and run unless --dry-run
run() {
	line=
	for a in "$@"; do
		case $a in *[[:space:]\(\)\!]*) a="'$a'" ;; esac
		line="$line $a"
	done
	echo "  \$$line"
	[ $DRY = 1 ] || "$@"
}

sha256() {
	if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1"; else shasum -a 256 "$1"; fi | awk '{ print $1 }'
}

# --- What is published -------------------------------------------------------

echo "$DEVICE" | grep -Eq '^[a-z0-9]+$' || die "\"$DEVICE\" is not a device id (a-z, 0-9)"
[ -f "$IMAGE" ] || die "no image $IMAGE"
[ -f "$NOTES" ] || die "no notes $NOTES"
# Both as full paths: the git steps run in the worktree
IMAGE=$(cd "$(dirname "$IMAGE")" && pwd)/$(basename "$IMAGE")
NOTES=$(cd "$(dirname "$NOTES")" && pwd)/$(basename "$NOTES")
NAMED=$(basename "$IMAGE" | sed -n "s/^ZyperOS-v\(.*\)-$DEVICE\.img\.xz\$/\1/p")
if [ -z "$VERSION" ]; then
	[ -n "$NAMED" ] || die "$(basename "$IMAGE") is not ZyperOS-v<version>-$DEVICE.img.xz: name its version with --version"
	VERSION=$NAMED
fi

# A test card's version, and nothing else's: a release's, a release
# candidate's and a kit's pages carry their own files, and their installers
# read their own tags
case $VERSION in
*-rc | *-rc[.0-9]* | *-rc-*) die "$VERSION is a release candidate's version, not a test card's: a card is <x.y.z>-<words>, like 1.1.1-r36s-test.7" ;;
*-kit | *-kit[.0-9]* | *-kit-*) die "$VERSION is a test kit's version (tools/release.sh --kit), not a test card's" ;;
*-*) ;;
*) die "$VERSION is a release's version, not a test card's: a card is <x.y.z>-<words>, like 1.1.1-r36s-test.7" ;;
esac
echo "$VERSION" | grep -Eq '^[0-9]+\.[0-9]+\.[0-9]+-[a-z0-9]+([.-][a-z0-9]+)*$' ||
	die "$VERSION is not <x.y.z>-<words> (a-z, 0-9, dots and hyphens), like 1.1.1-r36s-test.7"
TAG=test/v$VERSION
BRANCH=test/$VERSION
ASSET=ZyperOS-v$VERSION-$DEVICE.img.xz
git check-ref-format "refs/tags/$TAG" || die "$TAG is not a tag git takes"
git check-ref-format "refs/heads/$BRANCH" || die "$BRANCH is not a branch git takes"

# The notes: what changed, as a list; what to test; how to write it
section() { awk -v h="## $1" '$0 == h { on = 1; next } /^## / { on = 0 } on' "$NOTES"; }
section "What changed" | grep -Eq '^[-*] ' || die "$NOTES has no \"## What changed\" section with a list"
section "What to test" | grep -q '[^[:space:]]' || die "$NOTES has no \"## What to test\" section"
HOW=$(section "How to write it")
for words in 'ZyperOS Installer' 'Image file'; do
	echo "$HOW" | grep -q "$words" || die "$NOTES has no \"## How to write it\" section that says $words"
done

# --- The image ---------------------------------------------------------------

echo "Checking $IMAGE"
xz -t "$IMAGE" || die "$IMAGE is not a whole xz file"
SUM=$(sha256 "$IMAGE")
SIZE=$(wc -c < "$IMAGE" | tr -d ' ')
HERE=$(dirname "$IMAGE")
if [ -f "$IMAGE.sha256" ]; then
	WANT=$(awk 'NR == 1 { print $1 }' "$IMAGE.sha256")
	[ "$WANT" = "$SUM" ] || die "$IMAGE is $SUM, but $IMAGE.sha256 says $WANT"
	echo "  matches $(basename "$IMAGE").sha256"
elif [ -f "$HERE/SHA256SUMS" ] && WANT=$(awk -v f="$(basename "$IMAGE")" '{ n = $2; sub(/^\*/, "", n) } n == f { print $1 }' "$HERE/SHA256SUMS") && [ -n "$WANT" ]; then
	[ "$WANT" = "$SUM" ] || die "$IMAGE is $SUM, but $HERE/SHA256SUMS says $WANT"
	echo "  matches the SHA256SUMS beside it"
else
	echo "  no checksum beside it to check against"
fi

# --- The commit --------------------------------------------------------------

[ -d "$DIR" ] || die "no worktree $DIR"
cd "$DIR"
git rev-parse --git-dir >/dev/null 2>&1 || die "$DIR is not a git checkout"
if [ -z "$REV" ]; then
	# The worktree's HEAD is the card only when nothing else is in it
	git diff --quiet HEAD -- ||
		die "$DIR has changes not committed: the card is a commit. Commit them, or name the commit the image was built from with --commit"
	REV=HEAD
fi
SHA=$(git rev-parse --verify --quiet "$REV^{commit}") || die "no commit $REV in $DIR"
SHORT=$(git rev-parse --short "$SHA")
PROFILE=src/device/${DEVICE}_profile.c
NAME=$(git show "$SHA:$PROFILE" 2>/dev/null | sed -n 's/^[[:space:]]*\.name = "\(.*\)",[[:space:]]*$/\1/p' | head -n 1)
[ -n "$NAME" ] || die "$SHORT has no $PROFILE with the device's .name: is $DEVICE the device id, and $SHORT the card's commit?"
TITLE="ZyperOS $VERSION (test card for $NAME)"

# The tag starts no release: the Release workflow runs as the tagged commit
# has it, so its tag patterns there, and the v[0-9]* of every version so far,
# must not take it. sh's * also takes a /, so this refuses more than GitHub
# would match, never less
TRIGGERS=$(git show "$SHA:.github/workflows/release.yml" 2>/dev/null |
	sed -n 's/^[[:space:]]*tags:[[:space:]]*\[\(.*\)\][[:space:]]*$/\1/p' | tr ',' '\n' | tr -d " \"'")
set -f
for pattern in 'v[0-9]*' $TRIGGERS; do
	# shellcheck disable=SC2254 # the pattern is a glob, on purpose
	case $TAG in $pattern) die "$TAG would start the Release workflow (tags: $pattern in $SHORT's .github/workflows/release.yml)" ;; esac
done
set +f

# --- GitHub as it is now -----------------------------------------------------

[ $DRY = 1 ] || gh auth status >/dev/null 2>&1 || die "gh isn't signed in"
! git ls-remote --exit-code --tags origin "refs/tags/$TAG" >/dev/null 2>&1 || die "$TAG is already tagged on GitHub"
! gh release view "$TAG" --repo $REPO >/dev/null 2>&1 || die "$REPO already has a $TAG release (a draft counts)"
PUSH=1
TIP=$(git ls-remote --heads origin "refs/heads/$BRANCH" | awk '{ print $1 }')
if [ -n "$TIP" ]; then
	# Its branch is there: the commit has to be on it, as pushed
	git fetch -q origin "refs/heads/$BRANCH" || die "couldn't fetch $BRANCH"
	git merge-base --is-ancestor "$SHA" "$TIP" ||
		die "$BRANCH on GitHub is $(git rev-parse --short "$TIP"), which doesn't have $SHORT: build the card from $BRANCH, or give it a new version"
	PUSH=0
fi

# --- What goes up ------------------------------------------------------------

TMP=${TMPDIR:-/tmp}
STAGE=$(mktemp -d "${TMP%/}/test-card.XXXXXX")
trap 'rm -rf "$STAGE"' EXIT
# The image under its release name, as a link: nothing is copied
ln -s "$IMAGE" "$STAGE/$ASSET"
printf '%s  %s\n' "$SUM" "$ASSET" > "$STAGE/SHA256SUMS"
{
	echo "**A test card for the $NAME, not a release.** ZyperOS $VERSION is one card image, made to try the changes below on the $NAME before they go into a release. System Update and ZyperOS Installer never offer it: write it to a card yourself, as below, to help test it."
	echo
	cat "$NOTES"
	echo
	echo "---"
	echo
	echo "Built from $SHA on [$BRANCH](https://github.com/$REPO/tree/$BRANCH). SHA-256 of \`$ASSET\`: \`$SUM\`"
} > "$STAGE/NOTES.md"

echo
echo "$TITLE"
echo "  $TAG at $SHORT ($SHA), on $BRANCH"
echo "  $ASSET ($SIZE bytes) and SHA256SUMS"
echo
[ $DRY = 0 ] || echo "Dry run: nothing changes. It would run:"
if [ $PUSH = 1 ]; then
	run git -c credential.helper= -c "credential.helper=!gh auth git-credential" push origin "$SHA:refs/heads/$BRANCH"
else
	echo "  ($BRANCH is on GitHub already, with $SHORT)"
fi
run gh release create "$TAG" --repo $REPO --target "$SHA" --prerelease --latest=false \
	--title "$TITLE" --notes-file "$STAGE/NOTES.md" "$STAGE/$ASSET" "$STAGE/SHA256SUMS"
if [ $DRY = 1 ]; then
	echo
	echo "The notes would be:"
	sed 's/^/  | /' "$STAGE/NOTES.md"
	exit 0
fi

# --- As GitHub has it --------------------------------------------------------

UP=$(gh release view "$TAG" --repo $REPO --json assets --jq '.assets[] | "\(.name) \(.size)"')
for f in "$ASSET" SHA256SUMS; do
	want=$(wc -c < "$STAGE/$f" | tr -d ' ')
	got=$(echo "$UP" | awk -v f="$f" '$1 == f { print $2 }')
	[ "$got" = "$want" ] || die "$TAG has $f at ${got:-no} bytes on GitHub, not $want: look at the release before anyone uses it"
	echo "  $f: $got bytes on GitHub, as here"
done
STATE=$(gh release view "$TAG" --repo $REPO --json isPrerelease,isDraft --jq '"\(.isPrerelease) \(.isDraft)"')
[ "$STATE" = "true false" ] || die "$TAG is not a published pre-release on GitHub (pre-release, draft: $STATE)"
echo
gh release view "$TAG" --repo $REPO --json url --jq .url
