CHECKS += check-loadstate
#| A game's loading picture (DESIGN.md 11.73), the launcher and Diatom together: the real launcher
#| in desk mode's dummy window with Diatom's desktop build and its stub core as the NES's, as the
#| Pixel 2 and as the Brick. A 2 s load asks for its picture as it starts, the launcher draws and
#| writes it, the panel is the picture from the hold while it loads and the game's frame after;
#| Reset from the in-game menu taking 1.5 s gets the resume's picture with Zyper, the paused game
#| dimmed under it; a start inside the hold has the launcher stop at its RUNNING, nothing written
#| and nothing shown

# A game's loading picture end to end (tools/loadstate-check.py): Diatom and
# its stub built first. Skipped without SDL2.
check-loadstate: native
	@if pkg-config --exists sdl2 2>/dev/null; then \
		$(MAKE) --no-print-directory -C diatom $(NATIVE_J) all stub >/dev/null && \
		python3 tools/loadstate-check.py; \
	else echo "check-loadstate: skipped, no SDL2"; fi
