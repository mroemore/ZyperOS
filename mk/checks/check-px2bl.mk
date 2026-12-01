CHECKS += check-px2bl
#| the Pixel 2's backlight off and on (src/device/pixel2_backlight.h) against stand-in sysfs files:
#| off is bl_power 4 and brightness 0 with the level kept, so a panel enabled again behind the
#| launcher (bl_power 0) stays dark; on puts the level back, the dim floor or a rung step while dark
#| changing only that level; each change one line with its CLOCK_MONOTONIC ms and who asked, on with
#| how long dark and bl_power before; while dark, a look every 2 s says the files once and writes
#| off again a bl_power or brightness changed behind the launcher. `PX2BL_BEFORE=1` runs
#| 1.1.1-rc.3's, which fails

# The Pixel 2's backlight (tools/px2bl-check.c): plain C against files in a
# folder of its own, no device. PX2BL_BEFORE=1 runs 1.1.1-rc.3's
# plat_backlight in its place, bl_power alone, which fails.
check-px2bl: build-native/px2bl-check$(if $(PX2BL_BEFORE),-before)
	@./build-native/px2bl-check$(if $(PX2BL_BEFORE),-before)

build-native/px2bl-check: tools/px2bl-check.c src/device/pixel2_backlight.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -Werror -O1 -g -o $@ tools/px2bl-check.c

build-native/px2bl-check-before: tools/px2bl-check.c src/device/pixel2_backlight.h FORCE
	@mkdir -p build-native
	$(CC) -std=gnu11 -Wall -Wextra -DPX2BL_BEFORE -O1 -g -o $@ tools/px2bl-check.c
