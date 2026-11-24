# The Transcended merge

Deus Ex: Transcended (installed by the Community Update) and DXController each ship their own `DeusEx.u`, the package holding the game's UnrealScript, and the game loads only one. This merge builds a single `DeusEx.u` carrying both mods' changes, plus a `DXController.u` adapted to Transcended's Revision Framework, so the game keeps Transcended's fixes and gains full gamepad support. [Building the overhaul](building.md) covers the build itself.

## What each mod changes

- **Transcended** rewrites a large part of the stock game code (AI, combat, exploits, augmentations, menus, quality-of-life features) and ships Revision Framework (`RF.u`, `RF.dll`), which replaces several stock windows at runtime and supplies the console, root window and player class (`RF.RFJCDentonMale`).
- **DXController** edits stock classes to add gamepad hooks (new variables and functions on `DeusExPlayer`, plus menu, conversation, terminal and save-list changes), ships its own package of navigation controllers and wheels, and replaces the launcher with a fork of Kentie's Deus Exe that reads the pad through SDL3.

Installed side by side, Transcended's `DeusEx.u` wins and DXController's hooks are missing, so neither its controls nor its menus work.

## How the merge is built

The merge works from source, which both mods' packages still embed. Hanfling's HTK `FullBatchExport` commandlet, shipped with the Community Update, exports every class with its default properties; UCC's own `batchexport` aborts partway because the DLLs register classes that exist only in C++ and have no script.

**Three-way merge of the classes both mods edit.** Each class is merged with stock as the base, Transcended's version as one side and DXController's as the other. Where both mods insert at the same point, Transcended's lines go first, so a `local` declaration precedes DXController's statements. The result is stored as patches against Transcended's export (`merge/DeusEx/patches`), so none of Transcended's classes is published whole; [the third-party notices](../THIRD-PARTY-NOTICES.md) give each source's terms. Those patches also carry the overhaul's later edits, to these classes and to others Transcended ships. `MenuSettings` stays Transcended's version, because Transcended's main menu opens its own `TranscendedMenuSettings` instead; DXController's Controller and Autosave buttons are ported there.

**DXController rebased onto Revision Framework.** DXController's launcher forces `Console=DXController.ControllerConsole` and `Root=DXController.ControllerRootWindow`, and its source needs Visual Studio to rebuild, so those class names stay and their parents change to `RF.RFConsole` and `RF.RFRootWindow`. Every function both sides override already calls `Super`, so Revision Framework's behavior runs underneath DXController's. Two lookups that matched windows by exact class gain a subclass fallback, because Revision Framework swaps in subclasses such as `RFMenuScreenLoadGame`; the persona-tab lookup keeps DXController's exclusion of the medbot screens. `ConWindowActive2` extends `RFConWindowActive` and passes gamepad keys through, since RF's key handler replaces the stock one without calling `Super`, and the root window swaps RF's conversation window for it.

**Only two packages are rebuilt.** `RF.u` embeds 26 interface textures that its source never imports, so a source rebuild would drop them. Keeping `RF.u` and `OpenAugTree.u` as shipped works because UE1 links imports by name and computes property offsets at load; the build verifies every name they import still exists.

**Build environment.** The Community Update's `IpDrv.u` changes `BindPort()` from `int` to `bool`, which stock code fails to compile against. Transcended's shipped package was built against stock `IpDrv.u` and runs on the Community Update's, so the build compiles against the stock copy the Community Update keeps in `System\1112fm DeusEx\`. Two Transcended classes name `TranscendedUI` textures without the package prefix, which only resolves when that package is already loaded, so the build adds an `#exec OBJ LOAD` to those classes; `TranscendedModels` is listed ahead of `DeusEx` in the compile order for the same reason. DXController's textures come from the release package, converted from the exporter's BMP output to the PCX files its imports name.

## What the build verifies

Every build runs five checks, none of which needs the game running, and each was shown to fail on a known-bad input. "The overlay" below means the classes this repository changes or adds: the patched and new `DeusEx` classes, and the `DXController` classes that differ from upstream.

| Check | What it confirms | What it rules out |
| --- | --- | --- |
| Re-export | The rebuilt `DeusEx.u` re-exports to exactly the source it was compiled from | Code or default values lost in compilation |
| Release | `DXController.u` matches the release except the overlay's classes | Accidental changes to DXController outside the rebase |
| Binding | Classes outside the overlay export the same objects as Transcended's package, no import disappears, and every added import is named in the overlay's source | An unqualified name binding to a different texture, sound or class. The import tables are package-wide, so a rebind of a name another class still imports shows up only as an added import, and an added name the overlay never mentions fails the check. |
| Link | Every object other packages and maps import from `DeusEx` exists with its class | Revision Framework, OpenAugTree, conversation packages, Confix or a map failing to link |
| Layout | `DeusExPlayer`'s new variables follow every stock variable | Shifting the layout `DeusEx.dll`'s C++ code relies on |

Default values are compared case-insensitively outside quoted strings, because UnrealScript names are case-insensitive and the exporter prints whichever casing a package's name table stored first.

## At runtime

Revision Framework's startup runs inside `ControllerRootWindow`, Transcended's Settings menu shows the Controller and Autosave buttons, and Revision Framework's Load Game screen opens with controller navigation attached.

The `[DeusExe] SubtitleFix` hook, in Kentie's launcher and DXController's alike, replaces the engine's window-creation function without calling Revision Framework's, so none of RF's replacement windows appear while it's on. Turning it off loses nothing, since Transcended carries its own 16:9 subtitle fix; Setup turns it off in the overhaul's own ini.

## How it reaches players

Transcended states no license, so no release carries its code compiled. Setup carries the same patches this repository holds and builds `DeusEx.u` on the player's machine from their own Transcended file, with the Community Update's UCC and HTK: `build.py`'s steps for `DeusEx`, without the checks, which the release script has already run on the same inputs. It stamps the release's package GUID into the result and compares its SHA-256 with the release's. On the tested Transcended the two match. A different Transcended gets a build attempt, a warning before it and a note after it, and Setup stops only when the patches don't apply or the compile fails.

`DXController.u` holds none of Transcended's code, so Setup carries it as the release built it.

The packages go to `Optional Files\Gamepad Overhaul\`, which the overhaul launcher's own ini lists ahead of Transcended's folder. The game started from the overhaul's launcher loads the merged `DeusEx.u`; Transcended's file stays as shipped, and the Community Update's launcher still starts plain Transcended. [The installed layout](building.md#the-installed-layout) lists every file Setup adds.

## Known gaps

- **The layout check covers one module.** It compares the class against stock `DeusEx.dll` only; whether `RF.dll` or another native module reads the layout too is unconfirmed.
- **Transcended's own options screens have no gamepad navigation.** `MenuTranscendedOptions` is list-based, unlike the screens DXController's options navigator drives.
- **The Settings frame art shows a seam** around the Controller row, because Transcended drew it for a shorter menu.
