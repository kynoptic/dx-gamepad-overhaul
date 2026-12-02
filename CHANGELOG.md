# Changelog

What changes for players in each release of Deus Ex Gamepad Overhaul. Build and tooling changes are in [the engineering log](DEVLOG.md).

## [Unreleased]

### Added

- **Added weapon cycling on the D-pad.** Pressing a direction again while you hold that slot's weapon draws the next weapon of the same role, and the slot keeps it.
- **Added holstering with a quick double-tap on the D-pad.**
- **Added a weapon picker on a held D-pad direction.** The right stick chooses among that slot's role weapons; taps now act when you let go.
- **Added a quick-throw on R3.** A tap throws and puts your weapon back; a hold picks the grenade or knives to throw.
- **Added ammo switching on a held reload button.** With nothing to interact with, a tap of Square now reloads when you let go.

### Changed

- **The HUD belt shows only the D-pad slots and the R3 throwable on a pad.** The full row returns when you use the keyboard or mouse.

### Fixed

- **The "too heavy to lift" message no longer repeats.** It showed again and again while you looked at something too heavy.

## [0.9.0] - 2026-11-28

The first public beta: everything the overhaul adds on top of DXController.

### Added

- **Added rumble cues for combat, movement, tools and low health.** A wired DualSense plays each cue as an HD haptic waveform instead.
- **Added adaptive trigger effects for each weapon class.** They need a DualSense.
- **Added held-item sounds on the DualSense's speaker.** The Sound page has on/off, volume and delay settings.
- **Added a weapon wheel and an augmentation wheel.** Time slows while a wheel is open.
- **Added a modern pad layout.** The layout is fixed in this version. The right stick also turns slower while your aim rests on a hostile.
- **Added a belt the game fills and keeps in order.**
- **Added inventory arrange, weapon rotation and automatic ammo switching.**
- **Added PlayStation and Xbox button prompts, including an interact prompt.**
- **Added contextual tools, keypad bypass and known-code entry.** Known Codes is off by default; both have settings under Game Options.
- **Added a one-file installer that sits beside Transcended.** Setup changes none of Transcended's files, and Windows' Installed apps removes it.

[Unreleased]: https://github.com/kynoptic/dx-gamepad-overhaul/compare/v0.9.0...HEAD
[0.9.0]: https://github.com/kynoptic/dx-gamepad-overhaul/releases/tag/v0.9.0
