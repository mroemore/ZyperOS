CHECKS += check-lid
#| the lid's policy (`src/lid.h`): what a close does in each state (MP4 plays and the screen
#| locks with the sound on, a game saves then suspends, a menu or the shelf suspends, an open
#| lid and POWER ask nothing of the policy), the states (no lid, open, closed, a real sleep, a
#| suspend the kernel refused, the lock, a switch that appears after the start), no bounce guard
#| (the device tree's `debounce-interval` holds it), the sleep path's order (flush the save, stop
#| the game, screen out, suspend; resume and light on a real sleep), and against a fake
#| `/sys/power`: `mem` into `state` with `deep` into `mem_sleep` - a test that fails on the
#| `deep` the old path wrote - plus the kernel's count as proof of a real sleep and the errno of
#| a refusal
