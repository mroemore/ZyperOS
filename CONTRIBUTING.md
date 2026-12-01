# Contributing to ZyperOS

Thank you for helping. ZyperOS runs on handhelds people rely on, so every
change aims at a correct system, not one that only seems to work.

## Root cause, not workarounds

Every fix goes at the root cause, done the way the platform does it.

1. **Prove the cause first.** A log line, a measurement, a trace or the code
   path that shows what goes wrong. Say whether it is proven or only likely.
2. **Look at how others do it.** Upstream Linux and its drivers, the
   handheld's stock firmware, and the other firmwares for it (NextUI, MinUI,
   Knulli, ROCKNIX, muOS). Copy the proper mechanism, not a guess.
3. **Fix that cause.** One owner for each job, the right order of events,
   the right version of a driver or firmware.

These are workarounds. They are not accepted as fixes:

- a sleep, a delay or a grace period that only makes a race rarer
- a retry loop around something that should not fail
- a watch that restarts a stuck service, driver or device
- an error that is caught and ignored
- a clock, a limit or a size lowered by guess
- a device name in a shared condition (device behavior lives in its own
  files behind shared hooks; `make check-devices` runs devices-lint)
- a check, a test or a warning turned off to make a change pass

If the proper fix is not possible yet (no source, no hardware to test on),
say so in the pull request: what the workaround is, why the proper fix has to
wait, and what the proper fix is. A workaround is merged only with the
maintainer's explicit OK, and it is named as one in its title.

## Pull requests

The template asks for the root cause, why the fix is the proper one, and
whether any part is a workaround. A check (`.github/workflows/pr-body.yml`)
refuses a pull request whose description leaves those out. For a new feature
with nothing to fix, write "Not a fix" under Root cause.

Run the checks that cover what you change (`make check-<name>`; the Makefile
lists them), and say in the pull request what you checked on a real handheld
and what you did not.

## Adding a device

A new handheld follows [docs/porting.md](docs/porting.md): the steps in the
order a port is done, which handheld to copy for each part, the files and
checks of each step, and what makes a port mergeable. Open a "New device"
issue first, with its chip, its boards and its stock firmware, and say what
already works on a real unit. Every hardware fact in a port says where it
comes from, and its device code stays in its own files.
