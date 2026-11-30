CHECKS += check-lid
#| the lid's policy (src/lid.h): a closed lid runs the sleep path, an open one the wake path, a
#| suspend that does not take falls back to screen-off sleep and says so, a lid that is not there
#| does nothing, and the two-second rule for a write that returns too soon
