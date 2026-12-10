# Changelog

What changes for players in each release of Deus Ex Gamepad Overhaul. Build and tooling changes are in [the engineering log](DEVLOG.md).

## [Unreleased]

### Fixed

- **Footstep haptics now play.** No release sent them, because Transcended's player has its own footstep code; a crouched step is silent there and has no cue. Stone is one sharp tick, tile two, wood a rounder knock and metal a tick with a ring; carpet is a faint swell, and earth or grass a gritty scatter; each step waits for its sound, by the Controller Speaker Delay.
- **The nanokey ring's rattle now plays on the pad's speaker.** It always played on the TV, though the haptics page listed it with the pad's sounds.

## [0.10.0] - 2026-12-09

Every weapon moves to the D-pad and R3, and a held button picks what its tap does.

### Added

- **Added weapon cycling, holstering and a weapon picker on the D-pad.** Tap a direction again for the role's next weapon, double-tap to holster, or hold to pick from the whole group.
- **Added one-shot weapons on R3.** A tap draws a grenade, the throwing knives or the PS20, and R2 throws it; a hold picks which.
- **Added hold-to-pick strips for consumables, ammo and L3's switch.** Hold Triangle to pick the consumable a tap uses, Square for the gun's ammo, and L3 for the augmentation or charged gear it switches.
- **Added a crouch toggle, quick load and an augmentation repeat.** A Circle tap keeps you crouched, a held touchpad quick-loads, and an L1 tap repeats your last augmentation switch.
- **Added carry and swap holds on interact.** Hold Square to lift a body, dropping its items, or to swap a weapon you have no room for.
- **Added auto pickup and trigger effect strength to the settings.** Auto pickup is off by default; it takes ammo, credits, nanokeys and more of the medkits, cells, tools and food you carry.
- **Added ATM logins to known codes.** An ATM fills in an account number and PIN that your notes hold; you still press Login.

### Changed

- **The HUD belt shows only what the pad reaches.** On a pad it holds the D-pad slots and the R3, Triangle and L3 picks; the full row returns with the keyboard or mouse.
- **The R1 wheel now holds items only.** Every weapon is on the D-pad or R3, and medkits, cells, food and drink are on Triangle.
- **Quick heal now uses the smallest heal with no ill effect.** A Triangle tap uses candy bars and soda first, then soy food, then medkits.
- **Taps on buttons that have a hold now act on release.** That covers Square, Triangle, L3, R3 and the D-pad; the press waits to see whether it becomes a hold.

### Removed

- **Removed pins from the item wheel.** The wheel and belt now show what the game decides, and R3 and Triangle do nothing while the wheel is open.
- **The pad no longer leans.** The keyboard's lean keys still work.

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

[Unreleased]: https://github.com/kynoptic/dx-gamepad-overhaul/compare/v0.10.0...HEAD
[0.10.0]: https://github.com/kynoptic/dx-gamepad-overhaul/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/kynoptic/dx-gamepad-overhaul/releases/tag/v0.9.0
