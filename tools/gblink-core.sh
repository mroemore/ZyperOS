#!/bin/sh
# Gambatte for this computer, for the Link Cable's checks on it
# (tools/gblink-diatom.py, tools/gblink-loopback.c, tools/link-core-check.py):
# the commit and the source sha256 mk/build-small-cores.sh pins for the
# handhelds, the same mk/patches/gambatte-*.patch, built with this computer's
# compiler (platform=osx on a Mac, unix elsewhere: HAVE_NETWORK=1, the network
# Game Link, on both). Not the release's core: that one is built for the
# devices in Docker and held to its own sha256.
#
# Usage: tools/gblink-core.sh [work dir]   build it, unless it is built
#        tools/gblink-core.sh --path       where it is: nothing and exit 1
#                                          when it is not built
#
# The core lands in this user's own cache, outside every tree, so a core
# built once serves every worktree (the merge train's fresh one too):
# ~/Library/Caches/ZyperOS/gblink on a Mac, $XDG_CACHE_HOME/zyperos/gblink
# or ~/.cache/zyperos/gblink elsewhere (GBLINK_CACHE says another), in a
# folder named for the pinned commit and the patches, so a new pin or a
# changed patch is a new build: <commit>-<patches' sha256, 12>/
# gambatte_libretro.{dylib,so}. One in build-native/gblink/ (where this
# script used to put it) is still taken first.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
line=$(grep '^gambatte|' "$ROOT/mk/build-small-cores.sh")
repo=$(echo "$line" | cut -d'|' -f2)
pin=$(echo "$line" | cut -d'|' -f3)
tar_sha=$(echo "$line" | cut -d'|' -f4)
case $(uname -s) in
	Darwin) platform=osx; ext=dylib; cache=$HOME/Library/Caches/ZyperOS/gblink ;;
	*)      platform=unix; ext=so; cache=${XDG_CACHE_HOME:-$HOME/.cache}/zyperos/gblink ;;
esac
cache=${GBLINK_CACHE:-$cache}
patches=$(cat "$ROOT"/mk/patches/gambatte-*.patch 2>/dev/null | shasum -a 256 | cut -c1-12)
OUT=$cache/$pin-$patches
core=$OUT/gambatte_libretro.$ext

if [ "$1" = --path ]; then
	for p in "$ROOT/build-native/gblink/gambatte_libretro.$ext" "$core"; do
		[ -f "$p" ] && { echo "$p"; exit 0; }
	done
	exit 1
fi
if [ -f "$core" ]; then
	echo "  have   $core ($pin, patched)"
	exit 0
fi

# A work folder of this run's own, and the core put in place whole: two
# worktrees building at once never see half of one
WORK=${1:-$OUT/work.$$}
mkdir -p "$WORK" "$OUT"
tar="$cache/gambatte-libretro-$pin.tar.gz"
if [ ! -f "$tar" ]; then
	curl -sSfL -o "$tar.$$" "https://github.com/$repo/archive/$pin.tar.gz"
	mv -f "$tar.$$" "$tar"
fi
got=$(shasum -a 256 "$tar" | cut -d' ' -f1)
[ "$got" = "$tar_sha" ] || { rm -f "$tar"; echo "!! gambatte source sha256 $got, expected $tar_sha" >&2; exit 1; }
src="$WORK/gambatte-libretro-$pin"
rm -rf "$src"
tar -xzf "$tar" -C "$WORK"
for p in "$ROOT/mk/patches/gambatte-"*.patch; do
	[ -f "$p" ] && patch -s -p1 -d "$src" < "$p"
done
jobs=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
make -C "$src" -j"$jobs" platform=$platform GIT_VERSION="${pin%"${pin#???????}"}" \
	> "$WORK/build.log" 2>&1 || { tail -20 "$WORK/build.log" >&2; echo "!! the build's log: $WORK/build.log" >&2; exit 1; }
cp "$src/gambatte_libretro.$ext" "$core.$$"
mv -f "$core.$$" "$core"
[ -n "$1" ] || rm -rf "$WORK"
echo "  built  $core ($pin, patched)"
