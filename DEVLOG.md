# Engineering log

Build, tooling and internal changes in each release of Deus Ex Gamepad Overhaul. What changes for players is in [the changelog](CHANGELOG.md).

## [Unreleased]

## [0.9.0] - 2026-11-28

The fork's build, installer and checks, set up from DXController's source.

- **`DeusEx.u` is built from Transcended's export plus patches.** Transcended states no license, so its classes go in only as patch context; `merge/build.py` verifies the result five ways before it counts as built.
- **Setup repeats the `DeusEx` build in C++ on the player's machine.** The download then holds no Transcended code; `merge/release.py` refuses a release unless Setup's package is byte for byte the developer build.
- **A release that names a Windows user folder is refused.** The first 0.9.0 build carried the build folder's path in debug-file and `__FILE__` strings, so the projects now record both without their folders.
- **The launcher's pure-unit layer gained haptics and installer test suites.** A repeated cue has to finish before the game fires it again, and only a cadence test catches a recipe that outlasts its trigger.
- **A haptics probe ships beside the launcher.** Cues can be played and tuned on the pad without starting the game.
- **`tools/check_public.py` gates every commit and push.** It refuses personal paths, large or binary files, and each clone's own private patterns; a credential scan runs beside it.
- **CI runs the private-file check, the Python tests and the Markdown lint.** Upstream's build workflow is gone because it needs upstream's private build tree; CI builds nothing.
- **`AGENTS.md` replaces upstream's `CLAUDE.md` as the agent instructions.** Upstream's quirks list stays in `development.md`, kept close to upstream so merges stay clean.
- **Versions follow SemVer, as upstream's tags do.** Players read the number as how finished the mod is, which a date would not tell them.

[Unreleased]: https://github.com/kynoptic/dx-gamepad-overhaul/compare/v0.9.0...HEAD
[0.9.0]: https://github.com/kynoptic/dx-gamepad-overhaul/releases/tag/v0.9.0
