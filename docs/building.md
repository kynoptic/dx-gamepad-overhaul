# Building the overhaul

How to build `DeusEx.u`, `DXController.u`, the launcher, the haptics probe and the player's Setup from this repository, and how to change the game scripts. [The Transcended merge](controller-merge.md) covers why the build works this way and how Setup builds it on a player's machine.

## Prerequisites

- **Windows** with **Python 3.9 or later** (`py`). The Python tools use the standard library only.
- **Deus Ex GOTY with [Community Update 3.4.1](https://github.com/Defaultplayer001/Deus-Ex-Universe-Community-Update-/releases/tag/3.4.1)**, installed with its Transcended option. The Community Update supplies `UCC.exe`, Hanfling's `HTK.dll`, and the stock 1112fm `IpDrv.u` and `DeusEx.u` in `System\1112fm DeusEx\`. The build checks both stock files, and Transcended's `DeusEx.u`, by SHA-256.
- **The DXController v1.6.1 release**, `DXController-v1.6.1.zip` from [its GitHub releases](https://github.com/dsgls/DXController/releases), extracted to a folder. The build reads its `DXController.u` and `DeusEx.u`, which match the upstream commit this repository is based on.
- **For the launcher:** Visual Studio Build Tools with the "Desktop development with C++" workload, and network access to github.com for the SDL3 package.
- **A full clone of this repository.** The build compares `DXController/Classes` with upstream commit `d219e5a` through git.

`<game>` in the commands below is the game folder, such as `C:\Games\Deus Ex`.

## Build the game scripts

From `merge\`, with a `--work` folder that doesn't exist yet (the build refuses one that does, so stale files can't leak in):

```powershell
py -X utf8 build.py --game-dir "C:\Games\Deus Ex" --dxc-release "C:\Mods\DXController-v1.6.1" --work "C:\Build\dxgo"
```

The build never writes to the game folder. It copies `System\` into `--work`, exports Transcended's `DeusEx.u` and the release `DXController.u` with HTK, applies `merge\DeusEx\patches` to Transcended's classes, adds the classes in `merge\DeusEx\Classes`, takes `DXController\Classes` from this repository, compiles with UCC and runs five checks. Exit code 0 means both packages compiled with `Success - 0 Errors, 0 Warnings`, their class counts match, and all five checks printed `PASS`. The packages wait in `<work>\out.unverified\` while the checks run and move to `<work>\out\` only when every check passes, so install from `out\`. UCC and export logs are in `<work>\logs\`.

Setup leaves `Optional Files\Transcended\DeusEx.u` as Transcended shipped it, so the build reads it directly. An older hand install replaced that file with the merged package, which the build refuses: pass Transcended's original, kept beside it, with `--transcended-deusex "<game>\Optional Files\Transcended\DeusEx.u.orig"`.

## Build the launcher

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File launcher\build-launcher.ps1
```

It fetches the SDL3 package the launcher pins, builds `launcher.sln`, the probe and Setup (without a payload, so that copy only runs with `/payload`), runs the unit tests, which cover the launcher's and Setup's pure units, and prints the paths and SHA-256 of `launcher\Release\DeusEx.exe`, `launcher\probe\Release\hapticsprobe.exe` and `launcher\setup\Release\Setup.exe`. It installs nothing. The repository root's `build.ps1` is upstream's script; it builds and installs straight into a game folder.

## Build a release

`merge\release.py` makes the one file a player downloads. From the repository root, with the same inputs as `build.py` and a `--work` folder that doesn't exist yet:

```powershell
py -X utf8 merge\release.py --game-dir "C:\Games\Deus Ex" --dxc-release "C:\Mods\DXController-v1.6.1" --work "C:\Build\release" --version 1.2.3
```

It runs `build.py`, then `launcher\build-launcher.ps1`, then writes Setup's payload: the patches and new classes, the built `DXController.u`, the launcher, the probe, `SDL3.dll`, the launcher's `.int`, and the hashes Setup checks against. The pins and the pad-sound list come from `build.py` and `tools\build_pad_sounds.py` themselves. It builds Setup with that payload inside, has Setup build `DeusEx.u` from this machine's game, and refuses the release unless that file is byte for byte the one `build.py` made. It also refuses a release that names a Windows user folder of the build machine, which a debug file path or a source path would do; the project files record both without their folders. The result is `<work>\release\DeusExGamepadOverhaul-Setup-<version>.exe`. Pass `--transcended-deusex` as for `build.py` once the overhaul is installed by hand.

Setup takes these switches for testing, each with an optional `/payload <file>` that reads the payload from a file, such as `<work>\payload\payload.bin`, instead of its own resources:

| Switch | Does |
| --- | --- |
| `/silent-install "<game>"` | Checks, builds and installs without a window, printing the findings and the report |
| `/silent-uninstall "<game>"` | Removes what the install record lists, without a window. Exits 5 when a file was in use: it stays in the record for another run |
| `/build "<game>" <file>` | Builds `DeusEx.u` only and writes it to `<file>`; the release script's check. Add `/transcended "<DeusEx.u>"` to build from Transcended's original when it isn't in the game's Transcended folder |
| `/preview <page>` | Shows one page with sample text and does nothing; `SetupUi.cpp` lists the page names |
| `/game "<game>"` | Opens the pages for that folder instead of searching for the game |
| `/uninstall` | Opens on the uninstall page; the Installed apps entry runs Setup's installed copy with it |

Try installs on a copy of the game, never on the one you play. Setup also adds a Start menu and a desktop shortcut and an Installed apps entry, and uninstalling removes them.

## The installed layout

Setup adds files beside Transcended's and replaces none of the game's own:

| File | Holds |
| --- | --- |
| `Optional Files\Gamepad Overhaul\DeusEx.u` | The merged `DeusEx.u`, built on the player's machine |
| `Optional Files\Gamepad Overhaul\DXController.u` | `DXController.u` as the release built it |
| `System\Deus Ex Gamepad Overhaul.exe` | The launcher |
| `System\Deus Ex Gamepad Overhaul.ini` | The player's Community Update ini from Documents, or the game's own when that one names a renderer the game lacks, with the overhaul's folder first on `Paths` and `[DeusExe] SubtitleFix=False` |
| `System\Deus Ex Gamepad Overhaul.int` | The window title and status strings, which the launcher reads under its own name |
| `System\hapticsprobe.exe` | The haptics probe |
| `System\SDL3.dll` | Only when the game has none, or an older one |
| `System\PadSounds\` | The pad-speaker sounds, cut from the player's own `DeusExSounds.u` |
| `Gamepad Overhaul\` | Setup's own copy, `install-manifest.txt`, and `backup\` |

The launcher takes its ini and `.int` names from its own filename, and the ini's first `Paths` line makes the game load the overhaul's packages ahead of Transcended's. Its settings live in `Documents\Deus Ex\System\Deus Ex Gamepad Overhaul.ini` after the first run; it shares `User.ini` with the Community Update's launcher. `install-manifest.txt` lists every file with its SHA-256. Uninstall deletes the ones that still match, leaves any that changed, and puts back any file Setup kept in `backup\` because it was there before and differed.

An install moves each file it replaces aside as `<file>.dxgo-old` while it swaps the new one in, and deletes those once every file and the record are in place. When Setup is stopped partway, the next install first deals with each set-aside file, so it backs up the true original rather than its own half-installed copy. Setup's own copy is always Setup's: its set-aside file is deleted when a copy is in place and put back when none is, without comparing contents. The record's set-aside file is deleted when a record is in place, and put back only when the new record is still staged beside it. For a file the record lists as Setup's, the set-aside one is deleted when the file in place matches the record's hash; otherwise it goes back when it matches the record or Setup's backup of the original, or the record shows no original was there. For any other file, the set-aside one is deleted when an identical file is in its place, and goes back when it matches Setup's backup. A set-aside file goes back only over nothing, an identical file, or a file proven Setup's: one the record names with a matching hash, or exactly what this install would write there. Anything else stops the install before it changes anything, as does a check that needs a file's contents and can't read them.

The game code works with either launcher. With DXController's release launcher it asks once every five seconds whether haptics exist, gets no answer, and sends nothing else.

## Run the tests

```powershell
py -X utf8 -m unittest discover -s merge -p "test_*.py"
py -X utf8 -m unittest discover -s tools -p "test_*.py"
```

They cover the patch tool, the texture and glyph converters, the package reader, the upstream comparison, the verification logic, the release script's payload writer, the pad-sound tools and the private-file check, all on synthetic inputs, so they don't need the game installed. The launcher's and Setup's own tests run inside `launcher\build-launcher.ps1`.

## Set up the commit checks

Before your first commit, turn on the repository's checks. They need [pre-commit](https://pre-commit.com) (`pip install pre-commit`), Node.js for the Markdown lint, [git-secrets](https://github.com/awslabs/git-secrets) on your `PATH` for the credential scan, and Git for Windows, whose bash runs that scan and the commit-message check:

```powershell
pre-commit install --hook-type pre-commit --hook-type commit-msg --hook-type pre-push
```

```powershell
npm install
```

The checks refuse a commit or push that carries game binaries, audio, a personal path or a file over 2 MiB (`tools\check_public.py`), an access token, private key or 1Password reference (`build-tools\quality-checks\scan-secrets.sh`, which holds the patterns and fails when git-secrets is missing), a commit message that isn't in Conventional Commits form (`<type>: <description>`, 50 characters at most, body lines starting with `-`), and Markdown that fails the lint. `npm run lint:md:fix` repairs most lint findings; read its diff before committing, since it can lowercase a name in a heading.

`check_public.py` carries only general patterns: a user-profile, downloads or Steam library path and a home LAN address. To have it also refuse your own name or a private host, add each as a pattern in your clone's git configuration, where it never reaches the repository:

```powershell
git config --add checkpublic.pattern "user name=<regex>"
```

The check's closing line says how many general and local patterns it read, so a clone with none shows `0 local pattern(s)`.

## Change the game scripts

Where an edit goes depends on whose class it is:

| Class | Edit it in |
| --- | --- |
| A DXController class | `DXController\Classes\`, directly |
| A new class of this repository's in `DeusEx` | `merge\DeusEx\Classes\` |
| A Transcended class (anything else in `DeusEx`) | a working copy, saved back as a patch |

Transcended's classes are never committed whole. To edit one, from `merge\`:

1. **Build once**, so `<work>\export\DeusEx\Classes` exists.
2. **Write the working copies.** This puts every patched class in `merge\work\DeusEx\`, which git ignores:

   ```powershell
   py -X utf8 uc_patches.py apply --export "C:\Build\dxgo\export\DeusEx\Classes" --out work\DeusEx
   ```

3. **Edit the files there.** To start on a class that has no patch yet, copy its `.uc` file from the export folder first.
4. **Save the patches.** `save` rewrites each class's patch, deletes the patch of a class that matches the export again, and refuses a file the export doesn't have:

   ```powershell
   py -X utf8 uc_patches.py save --export "C:\Build\dxgo\export\DeusEx\Classes" --work work\DeusEx
   ```

5. **Rebuild** with a new `--work` folder to compile and check the change. Patches apply strictly, with no fuzz, so a patch that no longer matches stops the build and names the class.
6. **Delete `merge\work\DeusEx\`** before the next `apply`.

- **Add a DXController texture** by committing the PCX under `DXController\` at the path its `#exec TEXTURE IMPORT` line's `FILE=` names. A committed file wins over the release export.
- **Regenerate the PlayStation glyphs** with `py -X utf8 merge\tools\make_ps5_glyphs.py "<pack>\PlayStation Series\Default" DXController\Textures`, where `<pack>` is the unzipped [Kenney Input Prompts](https://kenney.nl/assets/input-prompts) 1.5 download.
- **Regenerate the rotated inventory icons** (`DXController\Textures\InvRot_*.pcx`, the large icons from `DeusExUI.u` turned a quarter clockwise) from an HTK export of `DeusExUI.u` with `py -X utf8 merge\tools\make_rotated_icons.py "<export>\Textures\Icons" DXController\Textures`.
- **Update the pad layout table** in [the controls page](features.md#pad-layout) when a binding in `ControllerConsole` changes.
- **Check Revision Framework first.** If Revision Framework (RF) replaces the class you're editing at runtime (`RFRootWindow.MutateNewChild`) or overrides the function without calling `Super`, the parent class's version, a base-class edit never runs; port the change into DXController instead, as `ConWindowActive2` does.
- **Check the subclasses in `DeusEx` too.** Transcended's `Human` has its own `PlayFootStep`, so a hook in `DeusExPlayer.PlayFootStep` never ran for the player. Before editing a function, search the export for the same name in the classes below it, and put the edit in the one the player's class runs. A state works the same way: `NanoKeyRing`'s `UseIt` replaces the state code of `SkilledTool`'s.
- **Keep the carried-object edit in `DeusExPlayer`.** `PutCarriedDecorationInHand` skips the translucent carry style under the D3D9DrvRTX and Echelon renderers (`UsingRemixRenderer`), because RTX Remix renders that style as a light emitter.

## Traps

The check names below are the rows of [the merge page's check table](controller-merge.md#what-the-build-verifies).

- **The build compiles the working tree, not a commit.** Uncommitted edits in `merge\`, `DXController\Classes` or `launcher\` go into the packages. To build exactly one commit, check it out on its own with `git worktree add <dir> <sha>` and build there. A `git archive` copy fails, because the upstream comparison needs a clone.
- **A changed default on an existing DXController class fails the release check** ("defaults differ"). The check lets a changed class differ from the release in code only, so set a new value at runtime instead: in `InitWindow` before `Super.InitWindow()`, as `TranscendedMenuSettings` and `MenuScreenController` do.
- **A default on a `transient` variable in a new class fails the re-export check.** The exporter doesn't write it back, so initialise it at runtime.
- **The binding check can pass an import it never confirmed.** It matches each added import's last name as a bare word anywhere in the changed source, comments included, so a one-letter name such as `core.object.color.a` passes trivially. Confirm that kind by reading the code.
- **Package hashes change between builds of the same source, in the GUID only.** UCC writes a fresh package GUID, header bytes 36 to 51, into each build; the rest is identical. Setup stamps the release's GUID into its build before comparing hashes. Compare `build.py` builds by re-export, and install `DeusEx.u` and `DXController.u` as a pair from one build.
- **The export crashes on a long work folder.** HTK's export fails in `UObject::CacheDrivers` once the work folder's `System` path reaches 124 characters (123 works). Keep `--work` short; Setup builds under the short form of `%TEMP%`, or the system drive's root.
- **Setup's build and `build.py` must change together.** Setup's C++ port of the build (`launcher\setup\SetupEngine.cpp`, `UcSource.cpp`, `IniEdit.cpp`) repeats `build.py`'s steps for `DeusEx.u`. A change to how `build.py` assembles or compiles `DeusEx` needs the same change there; `release.py` refuses the release when the two disagree.
- **A script run from `pwsh` breaks `powershell.exe`.** Started from PowerShell 7, a child Windows PowerShell 5.1 inherits a `PSModulePath` that hides 5.1's own modules, and `Get-FileHash` goes missing. `release.py` clears it for the launcher build; do the same when scripting one.
- **A bare package name resolves through the ini's `Paths`.** An export can silently read another copy of `DeusEx.u`. The build isolates the target in its work folder for that reason; when exporting by hand, do the same and confirm the class count.
- **`ScriptText` has no `defaultproperties`.** Only an exporter (HTK or UCC) regenerates them, so a raw parse of a package is code only.
- **The Settings menu is full.** DXController's `buttonDefaults[10]` has no free slot; Controller and Autosave took the last two.
- **`MenuScreenController` has row backgrounds for 6 to 10 and 12 visible rows only.** A new settings page reuses the Autosave page's 3-row background (400x200, `helpPosY` 160); new art needs upstream's `assets/gen-menu-bg.py`, which requires Pillow.
- **`ActionBarNav` treats `actionButtons[1]` as the bar's primary**, the button D-pad down lands on.
- **MSBuild skips a file whose timestamp went backwards.** After restoring a launcher source file from a copy, touch it before rebuilding, or the old object stays and the tests report the previous state.

## Update to a new DXController or Transcended

1. **DXController:** merge the new upstream tag into `main`, resolve conflicts in `DXController\Classes` and `launcher\`, set `DXC_COMMIT` in `merge\build.py` to the new tag's commit, and build against that tag's release zip.
2. **Transcended:** a new Transcended `DeusEx.u` gets a new pin (`TRANSCENDED_DEUSEX_SHA256` in `merge\build.py`). Export the old and new packages, `apply` the patches onto the old export, three-way merge each class (`git merge-file --diff3 <working copy> <old export> <new export>`, with CRLF stripped from the exports first), and `save` against the new export.
3. Rebuild. A failing check names the class or import that broke.
