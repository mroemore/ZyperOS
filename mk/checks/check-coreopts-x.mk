CHECKS += check-coreopts-x
#| X is Quit on the in-game menu's Core Settings, Player 2 and Link Cable pages, as on its rows
#| (DESIGN.md 11.28, 11.43, 11.65, 11.72): the real launcher in desk mode's dummy window with Diatom's
#| desktop build and its stub core as the NES's and the Game Boy's Gambatte, as the Brick and as the
#| Pixel 2 (the Link Cable as the Pixel 2 alone, the USB-C cable's joiner). Each page opens from the
#| menu, B goes back to the menu with the game still paused, X closes the page and ends the game as
#| Quit does

# X on the in-game menu's pages end to end (tools/coreopts-x-check.py): Diatom
# and its stub built first. Skipped without SDL2.
check-coreopts-x: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 tools/coreopts-x-check.py; \
	else echo "check-coreopts-x: skipped, no SDL2"; fi
