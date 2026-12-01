CHECKS += check-hwdog
#| plastron's hwdog against stand-in files: armed at once from init's first line, stopped at a
#| shutdown's TERM (the magic close), nothing with no device, and its two tests (zytest=hang holds
#| init, zytest=stall never pets); and the launcher's heartbeat (`src/wdog.h`), with short times: one
#| that changes, none, or one that goes away is petted on, one that stands still gets sysrq w and no
#| more petting, which a shutdown's TERM no longer undoes; Linux only
