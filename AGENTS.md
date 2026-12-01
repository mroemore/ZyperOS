# Notes for coding agents

Read [CONTRIBUTING.md](CONTRIBUTING.md) first. Its rule "Root cause, not
workarounds" is binding for every change here:

- Prove the cause from evidence before a fix, and say proven or likely.
- Check how upstream Linux, the stock firmware and the other firmwares for
  the handheld do it, and do the same.
- No delays or grace periods against races, no retry loops, no restart
  watches, no ignored errors, no limits lowered by guess, no device names in
  shared conditions, no checks turned off.
- If only a workaround is possible, stop and ask the maintainer first, and
  name it as a workaround in the pull request.
- Fill in every section of the pull request template.
