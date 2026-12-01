CHECKS += check-test-card
#| a test card's own pre-release (`tools/test-card.sh`, docs/releases/README.md, "Test cards"),
#| against a git remote in a temporary folder and a stand-in gh on PATH: a dry run changes nothing;
#| a release's, a release candidate's or a kit's version, an image that is not whole xz or that its
#| `.sha256` or `SHA256SUMS` disagrees with, notes without their sections, a device with no profile
#| and a changed worktree are refused; a run pushes `test/<version>` at the commit as a new branch,
#| makes one pre-release that is never the latest, tagged `test/v<version>` there (never
#| `v<version>`, which starts the Release workflow), with the image under its release
#| name and a SHA256SUMS, and reads their sizes back; a second run refuses the tag; a branch there
#| already is used only when it has the commit; a commit whose `release.yml` would take the tag is
#| refused. Shellcheck on both scripts when it is installed

check-test-card:
	@sh tools/test-card-check.sh
