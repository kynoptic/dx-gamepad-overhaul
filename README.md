# Deus Ex Gamepad Overhaul

DualSense haptics, adaptive triggers, item and augmentation wheels, PlayStation button prompts and a modern pad layout for *Deus Ex: Game of the Year Edition*, played with the Community Update, a community patch, and [Transcended](https://www.moddb.com/mods/deus-ex-transcended), the fixes mod it installs.

It is a fork of [DXController](https://github.com/dsgls/DXController), which adds full gamepad support to the original game, rebuilt to run alongside Transcended. Everything DXController does still works; [DXController's README](docs/dxcontroller.md) covers it. The story, maps and balance are untouched.

## What it adds

Everything here comes on top of DXController's own features. [The controls page](docs/features.md) and [the haptics page](docs/haptics.md) give the details and settings of each. Every pad SDL supports gets the rumble cues, layout, wheels and prompts; trigger effects, HD haptics and the pad's speaker need a DualSense.

### Haptics, triggers and sound

- **Haptics.** Rumble cues for shots, melee, hits by damage type, footsteps by floor, landings, lockpicking and hacking, augmentations, a heartbeat at low health and more. On a wired DualSense, HD haptics play each cue as a waveform on the pad's actuators.
- **Adaptive triggers.** A trigger wall per weapon class that breaks where the gun fires, a kick after each shot, and a trigger that goes limp while you reload.
- **Sounds in your hand.** Reloads, dry fire, the lockpick and multitool and other held-item sounds can play from the DualSense's speaker, with on/off, volume and delay settings on the Sound page.

### Layout and wheels

- **A modern layout.** Square interacts with what you look at, or reloads, and a hold picks the gun's ammo. A Triangle tap heals with the smallest heal that has no ill effect, and a hold picks the medkit, cell, food or drink a tap uses. R3 draws a grenade, the throwing knives or the PS20 for R2 to throw, and a hold picks which. L3 switches the flashlight, or camo, goggles or another augmentation you pick with a hold. Circle crouches while held, or until the next press after a tap. The touchpad quick-saves, and a hold quick-loads. On the pause menu, Triangle quick-saves and Square quick-loads.
- **Item wheel.** Hold R1, point and let go to use charged gear, binoculars, flares and other items Triangle doesn't cover. A quick R1 tap draws your previous weapon, and time slows while a wheel is open.
- **Augmentation wheel.** Hold L1 for the augmentations you can switch, labelled with their F-keys, and release on one to toggle it.
- **Aim slowdown.** The right stick turns slower while your aim rests on a hostile; it never pulls toward a target.

![The augmentation wheel, with one augmentation highlighted and its name in the middle](screenshots/overhaul-augmentation-wheel.webp)

### Belt, inventory and ammo

- **Curated belt.** The game fills the belt for you. The D-pad slots hold a melee weapon, sidearm, non-lethal weapon and long gun: tap again to cycle, double-tap to holster, or hold to pick from every weapon of that kind, heavy weapons included. On a pad the belt shows just those four, the R3 one-shot, the Triangle item and L3's toggle. The `WhyBelt` console command explains where each item went.
- **Inventory.** Square on the inventory screen arranges the grid, a long weapon turns a quarter turn in move mode, and a pickup that doesn't fit repacks the grid to make room.
- **Ammo switching.** When the loaded ammo runs out, the weapon loads a matching type you carry, such as shotgun sabot after shells. An optional setting draws another weapon when the gun in hand runs dry.

![The pad belt with a strip of three non-lethal weapons above it, the riot prod highlighted and named](screenshots/overhaul-hold-strip.webp)

![The inventory screen, with the belt below it and PlayStation button hints along the bottom](screenshots/overhaul-inventory.webp)

### Prompts

- **Button prompts** for PlayStation or Xbox pads: D-pad glyphs on the belt, hint bars on menus and screens, pad names on the key-binding screen, and the training instructions in the InfoLink display and the conversation log. Settings → Controller → Button Prompts picks the style.
- **Interact prompt.** Whatever you look at shows the interact button and what it does: Open, Pick lock with the tool counts, Enter known code, Take, Search, Talk, Read and more.

![An interact prompt on a sword: the Square button and Take](screenshots/overhaul-interact-prompt.webp)

### Locks, keypads and computers

- **Contextual tools**, with an on/off setting under Game Options. Interact unlocks a door or container whose key you carry, or draws a lockpick or multitool, says how many it needs and how many you have, and uses them on a second press; your weapon comes back afterwards.
- **Keypads and computers.** Triangle on the keypad screen bypasses it with multitools. With the Known Codes setting on (Game Options, off by default), a keypad whose code is in your notes enters it as it opens, and a computer or ATM login fills in an account whose name and password, or number and PIN, are in your notes.

### Beside Transcended

The overhaul has its own launcher, shortcut, settings and log, and changes none of Transcended's files, so the Community Update's shortcut still starts plain Transcended.

## Requirements

- Windows: Setup and the launcher are Windows programs
- *Deus Ex: Game of the Year Edition* (Steam or GOG)
- [Deus Ex Community Update 3.4.1](https://github.com/Defaultplayer001/Deus-Ex-Universe-Community-Update-/releases/tag/3.4.1), installed with Transcended
- A gamepad; a DualSense for the trigger, HD haptic and speaker features

## Install

1. Install the Community Update with its Transcended option ticked.
2. Download `DeusExGamepadOverhaul-Setup-<version>.exe` from [the releases page](https://github.com/kynoptic/dx-gamepad-overhaul/releases) and run it.
3. Choose **Install**, then start the game from the **Deus Ex Gamepad Overhaul** shortcut.

Setup finds the game, builds the overhaul from your own copy of Transcended in about half a minute, and adds its files beside Transcended's without changing them. The Community Update's own shortcut still starts plain Transcended. To remove the overhaul, uninstall **Deus Ex Gamepad Overhaul** from Windows' Installed apps.

Setup isn't code-signed, so Windows may say it protected your PC. Choose **More info**, then **Run anyway**.

## Documentation

For playing:

| Page | What it covers |
| --- | --- |
| [Controls and settings](docs/features.md) | The pad layout, wheels, belt, inventory and button prompts, with their ini settings |
| [Haptics, triggers and the pad speaker](docs/haptics.md) | What each pad gets, every cue and trigger effect, and the settings |
| [DXController's README](docs/dxcontroller.md) | The base mod's controls, settings and renderer notes |
| [Changelog](CHANGELOG.md) | What each release changes for players |

For building and tuning:

| Page | What it covers |
| --- | --- |
| [Haptics tuning reference](docs/haptics-tuning.md) | Cue names, the recipe syntax and the tuning commands |
| [Building the overhaul](docs/building.md) | Building, making a release's Setup, and editing the game scripts |
| [The Transcended merge](docs/controller-merge.md) | Why the build merges two mods and what it verifies |
| [How the haptics are designed](docs/haptics-design.md) | The rules a cue follows: its sources, its cadence, and what goes to the pad's speaker |
| [Haptics sound map](docs/haptics-sound-map.md) | Which game sound plays with each haptic cue |
| [DXController development notes](development.md) | The base mod's architecture and UnrealScript quirks |

## Credits

Built on DXController by dsgls, Deus Exe by Marijn Kentie, Transcended by Hawkbird, and Revision Framework by its authors. The trigger model and the starting values of several haptic recipes come from the [RDR2 DualSense mod](https://github.com/OldKrab/rdr2-dualsense) by OldKrab. PlayStation glyphs are from Kenney's Input Prompts. [The third-party notices](THIRD-PARTY-NOTICES.md) list each one and its license.

An AI coding assistant wrote much of this fork's code, under the author's direction and play-testing.

## License

GPLv3 or later, as DXController is: see [the license text](LICENSE). Files modified from the original game are copyright Ion Storm and no license claim is made for them, the launcher is built on Deus Exe, which states no license, and Transcended's classes are included only as patches. [The third-party notices](THIRD-PARTY-NOTICES.md) give each part's terms.
