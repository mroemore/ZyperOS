CHECKS += check-plastron-flavors
#| plastron's flavors (`plastron/buildroot/board/<board>/<flavor>.flavor`, `plastron/scripts/flavor.sh`),
#| which plastron's build, release and package list and `tools/release.sh` read in place of a list of
#| devices: each one's defconfig and fragments are there; a handheld's flavor names the device its
#| system's `BR2_PLASTRON_DEVICE` says, with its name and SoC family; one flavor a handheld and one for
#| every `config/device/<id>.mk`; every device in `config/devices` has one with `RELEASE=1`, whose
#| board has its `release-sources.sh`

check-plastron-flavors:
	@python3 tools/plastron_flavors.py
