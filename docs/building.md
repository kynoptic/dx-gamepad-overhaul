# Building the overhaul

How to build `DeusEx.u`, `DXController.u`, the launcher and the haptics probe from this repository, install the result by hand, and change the game scripts. [The Transcended merge](controller-merge.md) covers why the build works this way.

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

Once the overhaul is installed, `Optional Files\Transcended\DeusEx.u` is the merged package and the build refuses it. Keep Transcended's original beside it when you install, and pass it with `--transcended-deusex "<game>\Optional Files\Transcended\DeusEx.u.orig"`.

## Build the launcher

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File launcher\build-launcher.ps1
```

It fetches the SDL3 package the launcher pins, builds `launcher.sln` and the probe, runs the launcher's unit tests, and prints the paths and SHA-256 of `launcher\Release\DeusEx.exe` and `launcher\probe\Release\hapticsprobe.exe`. It installs nothing. The repository root's `build.ps1` is upstream's script; it builds and installs straight into a game folder.

## Install by hand

The launcher's ini lists `Optional Files\Transcended\` before `System\` on its package paths, so:

| File | Goes to | Replaces |
| --- | --- | --- |
| `out\DeusEx.u` | `Optional Files\Transcended\DeusEx.u` | Transcended's `DeusEx.u` (keep it as a backup) |
| `out\DXController.u` | `System\DXController.u` | nothing |
| `SDL3.dll` from the extracted DXController release | `System\SDL3.dll` | nothing |
| `launcher\Release\DeusEx.exe` | `System\Deus Ex Community Update.exe` | Kentie's launcher of that name |
| `launcher\probe\Release\hapticsprobe.exe` | `System\hapticsprobe.exe` | nothing |
| optional: pad-speaker sounds | `System\PadSounds\` | nothing |

The launcher takes its ini name from its own filename, so keeping `Deus Ex Community Update.exe` keeps the Community Update's ini, `Documents\Deus Ex\System\Deus Ex Community Update.ini`. Set `[DeusExe] SubtitleFix=False` there, or Revision Framework's replacement windows don't appear.

The pad-speaker sounds come from your own install; without them, held-item sounds stay on the TV. From the repository root, with `<folder>` a new folder outside the game folder:

```powershell
py -X utf8 tools\extract_game_sounds.py --game "<game>" --out <folder>
```

```powershell
py -X utf8 tools\build_pad_sounds.py --sounds <folder> --out "<game>\System\PadSounds"
```

The first command copies the sounds out of your install and the second fills `System\PadSounds` from them.

The game code works with either launcher. With DXController's release launcher it asks once every five seconds whether haptics exist, gets no answer, and sends nothing else.

## Run the tests

```powershell
py -X utf8 -m unittest discover -s merge -p "test_*.py"
py -X utf8 -m unittest discover -s tools -p "test_*.py"
```

They cover the patch tool, the texture and glyph converters, the package reader, the upstream comparison, the verification logic, the pad-sound tools and the private-file check, all on synthetic inputs, so they don't need the game installed. The launcher's own tests run inside `launcher\build-launcher.ps1`.

## Set up the commit checks

Before your first commit, turn on the repository's checks. They need [pre-commit](https://pre-commit.com) (`pip install pre-commit`), Node.js for the Markdown lint, and Git for Windows, whose bash runs the commit-message check:

```powershell
pre-commit install --hook-type pre-commit --hook-type commit-msg --hook-type pre-push
```

```powershell
npm install
```

The checks refuse a commit or push that carries game binaries, audio, a personal path or a file over 2 MiB (`tools\check_public.py`), a commit message that isn't in Conventional Commits form (`<type>: <description>`, 50 characters at most, body lines starting with `-`), and Markdown that fails the lint. `npm run lint:md:fix` repairs most lint findings; read its diff before committing, since it can lowercase a name in a heading.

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
- **Regenerate the wheel's pushpin** with `py -X utf8 merge\tools\make_pin_icon.py DXController\Textures\PinIcon.pcx`. The pin is drawn in the script, so it has no source image.
- **Update the pad layout table** in [the controls page](features.md#pad-layout) when a binding in `ControllerConsole` changes.
- **Check Revision Framework first.** If Revision Framework (RF) replaces the class you're editing at runtime (`RFRootWindow.MutateNewChild`) or overrides the function without calling `Super`, the parent class's version, a base-class edit never runs; port the change into DXController instead, as `ConWindowActive2` does.
- **Keep the carried-object edit in `DeusExPlayer`.** `PutCarriedDecorationInHand` skips the translucent carry style under the D3D9DrvRTX and Echelon renderers (`UsingRemixRenderer`), because RTX Remix renders that style as a light emitter.

## Traps

The check names below are the rows of [the merge page's check table](controller-merge.md#what-the-build-verifies).

- **The build compiles the working tree, not a commit.** Uncommitted edits in `merge\`, `DXController\Classes` or `launcher\` go into the packages. To build exactly one commit, check it out on its own with `git worktree add <dir> <sha>` and build there. A `git archive` copy fails, because the upstream comparison needs a clone.
- **A changed default on an existing DXController class fails the release check** ("defaults differ"). The check lets a changed class differ from the release in code only, so set a new value at runtime instead: in `InitWindow` before `Super.InitWindow()`, as `TranscendedMenuSettings` and `MenuScreenController` do.
- **A default on a `transient` variable in a new class fails the re-export check.** The exporter doesn't write it back, so initialise it at runtime.
- **The binding check can pass an import it never confirmed.** It matches each added import's last name as a bare word anywhere in the changed source, comments included, so a one-letter name such as `core.object.color.a` passes trivially. Confirm that kind by reading the code.
- **Package hashes change between builds of the same source.** UCC's output isn't byte-reproducible. Compare builds by re-export, and install `DeusEx.u` and `DXController.u` as a pair from one build.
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
