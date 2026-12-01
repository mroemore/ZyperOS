#!/bin/sh
# Every handheld's kernel has SysRq (CONFIG_MAGIC_SYSRQ), for the launcher's
# watchdog: its restart of a frozen handheld is /proc/sysrq-trigger, "s" then
# "b" (src/wdog.h), and a kernel without SysRq has no such file. The Brick's
# and the Smart Pro's had none from patch 0019 to 2026-11-30, and a Smart Pro
# whose GPU locked up said its restart and ran on. Read from the configs the
# builds use: the Pixel 2's linux.config, which the R36S's takes with its
# fragment, and brick_defconfig and smartpro_defconfig as their patch series
# leave them (scripts/build-brick-kernel.sh applies them in this order).
set -u
cd "$(dirname "$0")/.."
B=plastron/buildroot
fails=0
ok() { echo "  ok   $1"; }
bad() { echo "  FAIL $1"; fails=$((fails + 1)); }
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

# A config that sets it, and nothing after that takes it out
has() { grep -qx 'CONFIG_MAGIC_SYSRQ=y' "$1" && ! grep -q -e '^# CONFIG_MAGIC_SYSRQ is not set' -e '^CONFIG_MAGIC_SYSRQ=n' "$1"; }
takes_out() { grep -q -e '^# CONFIG_MAGIC_SYSRQ is not set' -e '^CONFIG_MAGIC_SYSRQ=n' "$1"; }

# 1. The Pixel 2: its linux.config
grep -q '^BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE=.*/board/px2/linux.config"$' $B/configs/px2_defconfig &&
	has $B/board/px2/linux.config && ok "the Pixel 2's kernel (board/px2/linux.config) has SysRq" ||
	bad "the Pixel 2's kernel has no SysRq"

# 2. The R36S: the Pixel 2's linux.config, and its fragment does not take it out
grep -q '^BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE=.*/board/px2/linux.config"$' $B/configs/r36s_defconfig &&
	has $B/board/px2/linux.config && ! takes_out $B/board/r36s/linux-r36s.fragment &&
	ok "the R36S's kernel (the Pixel 2's config, its fragment) has SysRq" || bad "the R36S's kernel has no SysRq"

# 3. The Brick and the Smart Pro: their defconfigs as the patches leave them
patched() { # the folder, then the boards whose patches it takes, in order
	o=$T/$1
	shift
	mkdir -p "$o"
	for d in "$@"; do
		for p in "$PWD/$B/board/$d/linux/patches/"*.patch; do
			(cd "$o" && git apply --include='arch/arm64/configs/*' "$p") || return 1
		done
	done
}
for b in brick smartpro; do
	case $b in brick) n=Brick ;; *) n="Smart Pro" ;; esac
	if [ $b = brick ]; then patched brick brick; else patched smartpro brick smartpro; fi ||
		{ bad "the $n's kernel patches do not apply"; continue; }
	f=$T/$b/arch/arm64/configs/${b}_defconfig
	[ -f "$f" ] && has "$f" && ok "the $n's kernel (${b}_defconfig after its patches) has SysRq" ||
		bad "the $n's kernel (${b}_defconfig after its patches) has no SysRq"
done

# 4. The watchdog restarts through that file
grep -q '"/proc/sysrq-trigger"' src/wdog.c && ok "the launcher's watchdog restarts through /proc/sysrq-trigger" ||
	bad "src/wdog.c no longer names /proc/sysrq-trigger: this check holds the wrong thing"

echo "sysrq: $fails failed"
[ "$fails" = 0 ]
