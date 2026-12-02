CHECKS += check-spfeatures
#| the RG35XX SP's own: its 8%/10% default brightness on its 0..2499 ladder, the H616 codec's
#| "DAC Playback Volume" and its window, the DAC, line-out and speaker switches, its own
#| asound.conf, the codec node's headphone switch deleted, the lid's 300 ms debounce in the tree, wpa_supplicant/hostapd/alsa-lib/dropbear
#| in its board config, and the sunxi gamma path and gate on the PREPROCESSED launcher and profile
#| (a comment or a dead #if cannot satisfy them); the gate's behaviour is tested with a real node
#| (no node, no Screen Colors; a readable/writable node offers them). Diatom's is check-device-compile's.
