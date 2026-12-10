# Third-party notices

Deus Ex Gamepad Overhaul is built on other people's work. This page lists each part, where it lives in this repository, and its terms.

## DXController

The base of this repository: `DXController/`, `DeusEx/`, `launcher/`, `assets/` and the build scripts, with this repository's changes as commits on top. Source: [DXController on GitHub](https://github.com/dsgls/DXController), at commit `d219e5a` (v1.6.1). This repository has modified DXController since 2026-11-22; its git history from that commit lists every change.

DXController's README states its license as follows:

> GPLv3+
>
> Files modified from the original game are copyright Ion Storm and no license claim is made for them.
>
> This project uses a modified version of Deus Exe by kentie. I did not find any license information for it, but copyright of the original Deus Exe is held by the original author. My modifications are licensed GPLv3 or any license the original author chooses.

This repository's own changes are licensed the same way: GPLv3 or later, the full text of which is in [the license file](LICENSE).

## Deus Exe

The launcher in `launcher/` is DXController's fork of Marijn Kentie's [Deus Exe](https://kentie.net/article/dxguide/). No license statement for Deus Exe has been found; its copyright is held by its author.

## UnrealScript reference

`scripting-reference.txt` is Robert J. Martin's *UnrealScript Syntax*, a quick reference to the language, as DXController's repository includes it. The document names its author and states no license; its copyright is held by its author.

## Deus Ex

Classes under `DeusEx/Classes/` are edited copies of Ion Storm's original classes. They are copyright Ion Storm, and no license claim is made for them.

`launcher/games/DeusEx/` holds the C++ headers and `.lib` files the launcher compiles and links against, as DXController's repository includes them. They are copyright Epic Games and Ion Storm, as each file states, and no license claim is made for them.

## Transcended and Revision Framework

[Transcended](https://www.moddb.com/mods/deus-ex-transcended) is by Hawkbird. This repository's changes to its classes are in `merge/DeusEx/patches/` as unified diffs against the classes exported from Transcended 1.5.6's `DeusEx.u`, as Deus Ex Community Update 3.4.1 installs it. The patches carry only the lines around each change; no Transcended class is included whole, and the build reads Transcended's package from the player's own install. Setup carries the same patches and builds `DeusEx.u` on the player's machine from their own Transcended, so no release holds Transcended's code compiled. Transcended and Revision Framework state no license, and their copyright is held by their authors.

## RDR2 DualSense mod

The trigger effect model (per-zone resistance that breaks where the gun fires, and stepped kicks) and the starting values of several haptic recipes in `launcher/src/Haptics.cpp` and `launcher/src/Haptics.h` follow OldKrab's [rdr2-dualsense](https://github.com/OldKrab/rdr2-dualsense), under the MIT License:

```text
MIT License

Copyright (c) 2026 OldKrab

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Linux hid-playstation driver

The values the launcher sends to turn on the DualSense's speaker (`BuildSpeakerPacket` in `launcher/src/Haptics.cpp`) follow the Linux kernel's [hid-playstation driver](https://git.kernel.org/pub/scm/linux/kernel/git/torvalds/linux.git/tree/drivers/hid/hid-playstation.c), copyright Sony Interactive Entertainment, under the GNU GPL, version 2 or later. No code from the driver is included.

## Kenney Input Prompts

The PlayStation button glyphs in `DXController/Textures/ps5_*.pcx` are converted from Kenney's [Input Prompts](https://kenney.nl/assets/input-prompts) pack, released under CC0 1.0 Universal. The Xbox glyphs under `assets/XboxSeries/` are DXController's own art and carry its license.

## Doctest

The launcher's tests use [doctest](https://github.com/doctest/doctest), copyright Viktor Kirilov, under the MIT License. It is the single header `launcher/tests/doctest.h`, which states its terms, and it is compiled into the test program only.

## SDL3

The launcher links [SDL3](https://libsdl.org), under the zlib License. `launcher/fetch-sdl3.ps1` downloads the pinned version at build time; it is not stored in this repository. Setup carries that version's `SDL3.dll` and installs it when the game has none or an older one.
