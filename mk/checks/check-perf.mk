CHECKS += check-perf
#| tools/perf's Python: RetroArch log fixtures (a complete pass, a short pass, a log ending in a segfault, one with no frame count) judged by the same rule the device uses before it emits a rate, and the per-core option restore never deleting a file it could not snapshot

check-perf:
	@python3 tools/perf/test_parse.py
