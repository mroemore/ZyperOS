# Diatom's RG35XX SP port (port/rg35xxsp.c): the Pixel 2's libraries and
# shared files, as the R36S's are (port/pixel2.mk), with the SP's keys and its
# display. Its gamma table is a kernel node this board's kernel does not
# expose (/dev/disp), so port/panelgamma.c's sunxi path finds nothing and the
# launcher hides Screen Colors; the rumble is the joypad's force feedback,
# as on the Pixel 2.
include port/pixel2.mk
