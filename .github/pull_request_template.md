<!--
This repository's own template; .github/.no-distribute keeps the shared one out.

Title: plain English for what the change does, such as "Show the ammo
strip on a held D-pad button". No "feat:" or "fix:" prefix.

Delete each section below that the change doesn't touch. The checklist
check fails on any box left unticked, so what stays is what you checked.
Don't tick a box you didn't check.
-->

## Summary

<!-- What changes, and why. -->

## What a player notices

<!-- The change as someone playing sees, hears or feels it, or "Nothing". -->

## Game scripts

<!-- Keep for a change under merge/ or DXController/. -->

- [ ] `merge/build.py` builds from this branch and every check passes
- [ ] Edits to Transcended's classes are patches in `merge/DeusEx/patches`; no whole class is added
- [ ] Setup's build in `launcher/setup/` still matches how `build.py` builds `DeusEx.u`
- [ ] The pad layout table in `docs/features.md` matches the bindings
- [ ] Tried in the game, on a copy of it

## Launcher, haptics and Setup

<!-- Keep for a change under launcher/. -->

- [ ] `launcher/build-launcher.ps1` builds and its tests pass
- [ ] Every repeated cue is in the cadence test in `launcher/tests/HapticsTests.cpp`
- [ ] Every option has a menu setting
- [ ] Every message Setup shows is in `launcher/setup/SetupFindings.cpp`
- [ ] Each new source or test file has its `.vcxproj` and `.filters` entries

## Python tools

<!-- Keep for a change under merge/ or tools/. -->

- [ ] `py -X utf8 -m unittest discover -s merge -p "test_*.py"` passes, and the same with `-s tools`

## Every change

- [ ] `py -X utf8 tools/check_public.py --all` finds nothing private
- [ ] Nothing comes from another game: no file, no fitted value, no name
- [ ] `CHANGELOG.md` or `DEVLOG.md` has the entry, in one file only
- [ ] The docs that describe the change are updated
