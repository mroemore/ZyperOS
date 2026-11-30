CHECKS += check-lid
#| the lid's policy (src/lid.h): a closed lid runs the sleep path, an open one the wake path, a
#| suspend that does not take falls back to screen-off sleep and says so, a lid that is not there
#| does nothing, the two-second rule and the bounce guard, the real sleep path's order (flush the
#| save, pause, screen off, suspend; resume and light on a real sleep), and POWER's sleep/wake
