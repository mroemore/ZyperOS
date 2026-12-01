CHECKS += check-sysrq
#| every handheld's kernel has SysRq, which the launcher's watchdog restarts a frozen handheld
#| through (`/proc/sysrq-trigger`, `src/wdog.h`): the Pixel 2's `linux.config`, the R36S's (the
#| Pixel 2's, its fragment not taking it out), and `brick_defconfig` and `smartpro_defconfig` as
#| their kernel patches leave them

check-sysrq:
	@sh tools/sysrq-check.sh
