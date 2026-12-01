CHECKS += check-update
#| System Update end to end: two fake releases packed and signed with a throwaway key, check,
#| download, a cut download resumed, refused lists and packs, the boot switch and its step back;
#| the update channel from a GitHub-shaped tree and release list: Test takes the newest release
#| candidate over an older stable release and passes by test cards, drafts, kits and a candidate
#| without the device's list, a newer stable release or no list leaves it on the stable one, back
#| on Stable nothing steps back and a staged candidate (folder or system slot) goes, and a look
#| over the cable changes no channel (skips without OpenSSL 3, libcurl or zlib)
