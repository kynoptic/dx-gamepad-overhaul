# Deus Ex Gamepad Overhaul

A fork of DXController, based on upstream commit `d219e5a`, rebuilt to run
alongside Transcended.

Read `docs/building.md` first for the build and for where an edit goes.
`development.md` is upstream's reference for the base mod: the launcher,
the `DXController` package, the input pipeline and the UnrealScript quirks
list. Much of the modern UnrealScript material online does not apply to
this UE1-era engine; `scripting-reference.txt` is the fuller language
rundown. Where `development.md` and this file disagree, this file wins.

## What differs from upstream

- **`DeusEx/Classes/` is not compiled here.** It is upstream's set of
  edited stock classes, kept untouched as the reference for three-way
  merges. This fork builds `DeusEx.u` from Transcended's export plus
  `merge/DeusEx/patches` and `merge/DeusEx/Classes`.
- **Build with `merge/build.py` and `launcher/build-launcher.ps1`; make
  a player's Setup with `merge/release.py`.** None writes to a game
  folder. Upstream's `build.ps1`,
  `launcher/build.sh` and `nix run .#sync-and-build` build against the
  stock game and install into it; don't use them for this fork. Upstream's
  `build.yml` workflow, which `development.md` lists, is not kept: it
  needs upstream's private build tree. CI here runs `checks.yml`, the
  private-file check and the Python tests, and builds nothing.
- **"README" in `development.md` means `docs/dxcontroller.md`.** The root
  `README.md` is this fork's landing page.
- **A code comment that cites `CLAUDE.md` for a quirk means
  `development.md`.** Upstream moved its quirks list there, and this
  file replaced upstream's `CLAUDE.md`.
- **Upstream's sister repos aren't here.** `development.md` cites
  `../deusex-scripts/` and `deusex-native-re`. For stock and Transcended
  source, read a build's `<work>\export\` folder instead.

## Ownership map

| Component | Where | Modifiable? |
| --- | --- | --- |
| Launcher, gamepad backend, haptics, WinDrv runtime patches | `launcher/` | yes |
| Setup, the player's installer, and its C++ port of the `DeusEx` build | `launcher/setup/` | yes |
| `DXController.u` classes and textures | `DXController/` | yes |
| New `DeusEx` classes | `merge/DeusEx/Classes/` | yes |
| Edits to Transcended's `DeusEx` classes | `merge/DeusEx/patches/`, through `merge/uc_patches.py` | yes, as patches only |
| Upstream's stock-class copies | `DeusEx/Classes/` | no (merge reference) |
| `Engine.dll`, `Core.dll`, `Extension.dll`, `WinDrv.dll`, `Render.dll`, `RF.u`, stock `.u` packages | the game install | no (in-memory patches only, via the launcher) |

## Never commit

`tools/check_public.py` runs through pre-commit on commit and push. When
it refuses something, change the content; never weaken the check to pass.
It checks file types, file size and personal paths, plus the patterns each
clone keeps in its own git configuration (`docs/building.md`); a clone with
none checks no name or host. The Transcended and other-game rules below
are not automated, so check them by reading the diff.

- **No whole Transcended class.** Transcended states no license, so its
  code goes in only as patch context.
- **Nothing from another game.** No waveform, sound or other file, no
  haptic recipe fitted to one, and no other game's name in code, comments
  or docs. The RDR2 DualSense mod is the one named source of haptic
  values; its credit stays in `THIRD-PARTY-NOTICES.md`.
- **No game binaries or audio**, and no personal paths or host names.

Releases, visibility changes, messages to other mods' authors, installing
into a game folder and launching the game are the owner's call: ask first.

## Quality gates

```bash
npm install
pre-commit install --hook-type pre-commit --hook-type commit-msg --hook-type pre-push
```

Commits are checked for private files, for credentials and for
Conventional Commits format; Markdown is linted against `markdownlint-styleguide`. Run
`npm run lint:md:fix` to auto-fix findings, and read its diff: it can
lowercase a name in a heading. Upstream's own Markdown files are left out
of the lint (`.markdownlint-cli2.jsonc`), and the whitespace hooks skip
upstream's files and the patches, whose context lines must keep their
trailing whitespace.

## Build gotchas

`docs/building.md` has the full list under Traps. The ones that bite most:

- **The build compiles the working tree, not a commit.** Another
  session's uncommitted edits ship in your packages. When `git status`
  shows changes that aren't yours, build from `git worktree add <dir> <sha>`.
- **`--work` must not exist yet**, and after a hand install, which
  replaces Transcended's `DeusEx.u` with the merge, the build needs
  `--transcended-deusex` pointing at the original, or it fails against
  the merged copy. Setup's install leaves Transcended's file as shipped.
- **No `defaultproperties` change on an existing DXController class, and
  no default on a `transient` variable in a new class.** Both fail the
  checks; set the value at runtime.
- **A new variable on `DeusExPlayer` goes after every stock variable.**
  `DeusEx.dll` reads the class by offset.
- **Package hashes differ between builds of the same source**, in the
  header GUID only. Compare by re-export; install `DeusEx.u` and
  `DXController.u` as a pair.
- **Setup repeats `build.py`'s `DeusEx` steps in C++.** Change both
  together; `release.py` refuses a release when their outputs differ.
- **Build a release from a clean checkout of its tagged commit.** The
  launcher's version comes from `git describe`; an edited tree ships `.dirty`.
- **Versions are SemVer, tagged `v<version>`. Push that tag by name, never
  `git push --tags`:** a clone that fetched upstream holds upstream's tags.

## Setup conventions

`docs/building.md` covers Setup's switches and the installed layout.

- **Every message Setup shows lives in `launcher/setup/SetupFindings.cpp`.**
  Each says what happened, whether the game was changed, and the one
  next step, in plain words; `SetupFindingsTests.cpp` rejects jargon.
- **Only a problem that makes the install impossible stops it.** Anything
  that might still work is a warning, with Install as the default.
- **Setup replaces none of the game's files.** It adds files beside
  Transcended's, keeps a backup of any different file in its way, and
  records everything in its install manifest for uninstall.
- **Try installs on a copy of the game**, with Setup's `/payload` and
  `/silent-*` switches; an install also adds shortcuts and an Installed
  apps entry.

## Haptics and controls conventions

`docs/haptics-design.md` explains each of these.

- **A repeated cue finishes before the game fires it again.** Check how
  often `PadHaptics.uc` fires it, and add a new repeated cue to the
  cadence test in `launcher/tests/HapticsTests.cpp`.
- **Hook per-shot feedback at `GenerateBullet` as well as `Fire`**, never
  on a timer: `Fire` runs only for a burst's first bullet.
- **A value that follows the RDR2 DualSense mod says so** in its comment.
- **The pad's speaker gets only sounds from the item in the hand**, in
  place of the TV, with the TV as the automatic fallback.
- **Every option works and has a menu setting.** Don't leave an in-game
  option that saves but changes nothing, or a pad-audio behaviour that
  only an ini can switch.
- **A binding change in `ControllerConsole` updates the pad layout table**
  in `docs/features.md` in the same commit.

## Tests

- **Python tools:** `py -X utf8 -m unittest discover -s merge -p "test_*.py"`
  and the same with `-s tools`.
- **Launcher:** `launcher/tests/` is a doctest suite over the
  launcher's pure-unit layer (see `development.md` for what belongs there
  and how to add a unit) and Setup's pure units in `launcher/setup/`.
  `launcher/build-launcher.ps1` runs it. To re-run the tests
  alone without rebuilding: `launcher/tests/Release/tests.exe`
  (`-tc="<name>*"` filters by test case).

Adding a launcher source or test file needs an explicit `.vcxproj`
(+ `.filters`) entry — nothing is globbed.

## Keep the documentation current

Update the relevant file as you learn things, not "eventually".

| File | Scope |
| --- | --- |
| `README.md` | Landing page: what the overhaul adds, its status, requirements |
| `CHANGELOG.md`, `DEVLOG.md` | Per release: what a player notices, and the build and tooling changes. One file per change, never both |
| `docs/features.md` | The pad layout, wheels, belt and prompts, with their settings |
| `docs/haptics.md` | For players: what each pad gets, cues, trigger effects, pad speaker, launcher settings |
| `docs/haptics-tuning.md` | Cue names, recipe syntax, recorded waves, probe and console commands |
| `docs/haptics-design.md` | The rules a cue follows, the engine behaviour behind them, and how a sound reaches the pad |
| `docs/building.md` | Building, releases and Setup's switches, the installed layout, editing the scripts, traps, updating to a new upstream |
| `docs/controller-merge.md` | Why the merge is built this way and what the checks rule out |
| `docs/haptics-sound-map.md` | Which game sound plays with each cue; re-trace a row when its hook moves |
| `THIRD-PARTY-NOTICES.md` | Every outside source and its terms |
| `development.md` | Upstream's developer reference. Add UE1 language or engine quirks there, each with a concrete file reference; keep other edits small so upstream merges stay clean |
| `docs/dxcontroller.md` | Upstream's README, kept as written |

Document only high-level information or things that are not obvious and
not easily discoverable by reading the code.

## Flag, don't compensate

**User-owned native code:** the launcher executable and its gamepad
backend in `launcher/`, plus the runtime byte patches it applies to
stock DLLs at startup (`launcher/src/BytePatch.cpp`). Fixed at the
source.

**Stock native code:** `Engine.dll`, `Core.dll`, `Extension.dll`
(including `XInputExt` aka `Extension.InputExt`), `WinDrv.dll`,
`Render.dll`. Not user-owned, but the launcher can ship more in-memory
patches if a stock-side fix is needed.

If a behaviour looks like a bug in *either* category — events that
shouldn't fire, events that should fire but don't, values in the wrong
range, missing edges — **do not build a UScript workaround.** Surface
the observation: what the script-side sees (with concrete sequences /
values from the game log if available), which native component is the
likely owner, what the expected behaviour would be. Then stop. For
user-owned code the user fixes it directly; for stock code the user
decides whether to add a runtime patch. A UScript band-aid hides the
real defect and can mask further changes on the native side.

## Private data

Never copy text from another repository, a personal file, or an archive into this repo — not into code, tests, fixtures, docs, commit messages, or PR text. That covers names, email addresses, employer terms, home-directory paths, and private repo names, even where a real one would make a test more realistic. Invent an example of the same shape instead: `Morgan` for a name, `ACME` for an employer, `team-list@example.org` for an address, `/Users/someone/` for a home path.
