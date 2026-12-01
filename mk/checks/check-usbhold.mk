CHECKS += check-usbhold
#| a port that is a USB host by default (src/usbport.h, the R36S's): a host at boot, its 5 V on, no question at a
#| plug; File Transfer's hold makes usbrole turn its 5 V off, then the device role, and only then is the link bound;
#| its close unbinds, then lets go, and the port is a host, its 5 V on, once the computer's session is gone; a crash
#| comes back to host (at once, or at the next launcher's start with a computer on); a usbrole restart keeps a
#| living launcher's hold; the R36S's tree gives the controller its 5 V (vcc_host, the OTG port's own switch on GPIO0_B7, not always on, PWM0 off its pin) to turn off
