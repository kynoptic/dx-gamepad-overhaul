# Deus Ex Gamepad Overhaul

DualSense haptics, adaptive triggers, weapon and augmentation wheels, PlayStation button prompts and a modern pad layout for *Deus Ex: Game of the Year Edition*, played with the Community Update, a community patch, and [Transcended](https://www.moddb.com/mods/deus-ex-transcended), the fixes mod it installs.

It is a fork of [DXController](https://github.com/dsgls/DXController), which adds full gamepad support to the original game, rebuilt to run alongside Transcended. Everything DXController does still works; [DXController's README](docs/dxcontroller.md) covers it. The story, maps and balance are untouched.

> [!NOTE]
> Not released yet. There is no installer, so the only way to try it today is to [build it from source](docs/building.md).

## What it adds

- **Haptics.** Rumble cues for shots, hits by damage type, footsteps by floor, landings, lockpicking and hacking, a heartbeat at low health and more. On a wired DualSense, HD haptics play each cue as a waveform on the pad's actuators.
- **Adaptive triggers.** A trigger wall per weapon class that breaks where the gun fires, a kick after each shot, and a trigger that goes limp while you reload.
- **Sounds in your hand.** Reloads, dry fire, the lockpick and multitool and other held-item sounds can play from the DualSense's speaker, with on/off, volume and delay settings.
- **Wheels.** Hold R1 for a weapon wheel with ammo switching, pins and a tools page; hold L1 for an augmentation wheel. Time slows while a wheel is open.
- **Button prompts** for PlayStation or Xbox pads across the HUD, menus, training text and the conversation log, with an interact prompt on whatever you look at.
- **A modern layout.** Quick heal, lean, flashlight, quick save, a curated belt with D-pad weapon roles, and inventory auto-arrange and item rotation.

Every pad SDL supports gets the rumble cues, layout, wheels and prompts. Trigger effects, HD haptics and the pad's speaker need a DualSense.

## Requirements

- *Deus Ex: Game of the Year Edition* (Steam or GOG)
- [Deus Ex Community Update 3.4.1](https://github.com/Defaultplayer001/Deus-Ex-Universe-Community-Update-/releases/tag/3.4.1), installed with Transcended
- A gamepad; a DualSense for the trigger, HD haptic and speaker features

## Documentation

For playing:

| Page | What it covers |
| --- | --- |
| [Controls and settings](docs/features.md) | The pad layout, wheels, belt, inventory and button prompts, with their ini settings |
| [Haptics, triggers and the pad speaker](docs/haptics.md) | What each pad gets, every cue and trigger effect, and the settings |
| [DXController's README](docs/dxcontroller.md) | The base mod's controls, settings and renderer notes |

For building and tuning:

| Page | What it covers |
| --- | --- |
| [Haptics tuning reference](docs/haptics-tuning.md) | Cue names, the recipe syntax and the tuning commands |
| [Building the overhaul](docs/building.md) | Building, installing by hand, and editing the game scripts |
| [The Transcended merge](docs/controller-merge.md) | Why the build merges two mods and what it verifies |
| [How the haptics are designed](docs/haptics-design.md) | The rules a cue follows: its sources, its cadence, and what goes to the pad's speaker |
| [Haptics sound map](docs/haptics-sound-map.md) | Which game sound plays with each haptic cue |
| [DXController development notes](development.md) | The base mod's architecture and UnrealScript quirks |

## Credits

Built on DXController by dsgls, Deus Exe by Marijn Kentie, Transcended by Hawkbird, and Revision Framework by its authors. The trigger model and the starting values of several haptic recipes come from the [RDR2 DualSense mod](https://github.com/OldKrab/rdr2-dualsense) by OldKrab. PlayStation glyphs are from Kenney's Input Prompts. [The third-party notices](THIRD-PARTY-NOTICES.md) list each one and its license.

## License

GPLv3 or later, as DXController is: see [the license text](LICENSE). Files modified from the original game are copyright Ion Storm and no license claim is made for them, and Transcended's classes are included only as patches.
