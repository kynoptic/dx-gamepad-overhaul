# Engineering log

Build, tooling and internal changes in each release of Deus Ex Gamepad Overhaul. What changes for players is in [the changelog](CHANGELOG.md).

## [Unreleased]

- **The issue and pull request templates are this repository's own.** `.github/.no-distribute` keeps the shared copies out; the bug form asks for versions, pad and log, and the story and ADR templates are gone.

## [0.10.0] - 2026-12-09

One window class behind every hold strip, a lint job that runs again, and the pin tooling gone with the pins.

- **`RolePickerWindow` handles the tap, hold and strip of every quick button.** `ControllerConsole` hands it each press and the release decides, so a new strip is a list on `HUDObjectBelt`, not a new window.
- **Gyro aiming was built, played and removed.** The owner judged it by feel in the game and rejected it; the launcher's source is unchanged from 0.9.0.
- **A `Haptics` config class lets a menu edit two launcher keys.** The launcher owns `[DXController.Haptics]` and its defaults; the class names only `TriggerEffects` and `TriggerStrength`, so saving leaves the other keys alone.
- **The pushpin generator and its tests went with the pins.** `merge/tools/make_pin_icon.py` drew a texture nothing loads now.
- **The lockfile names a lint-rules commit that exists.** Its old commit was gone from the rules' repository, so `npm ci` failed in the Markdown Lint job on every push; the job now also runs on Node 24.
- **`.mise.toml` pins Node 24 and Python 3.14.** The lint rules need Node 24, and CI tests on Python 3.14.
- **Changelog sections can repeat their headings.** MD024 checks siblings only, since every release has its own Added and Fixed.
- **`AGENTS.md` gained a private-data rule.** The repository is public, so nothing from another repository or a personal file goes into code, tests or commit text.
- **`development.md` records that UnrealScript names collide across variables and functions.** A variable `throwSlot` beside a function `ThrowSlot()` fails to compile.
- **The pull request template says it is a distributed copy.** Edits belong in the shared source.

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

[Unreleased]: https://github.com/kynoptic/dx-gamepad-overhaul/compare/v0.10.0...HEAD
[0.10.0]: https://github.com/kynoptic/dx-gamepad-overhaul/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/kynoptic/dx-gamepad-overhaul/releases/tag/v0.9.0
