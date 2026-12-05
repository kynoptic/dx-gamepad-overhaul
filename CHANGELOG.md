# Changelog

What changes for players in each release of Deus Ex Gamepad Overhaul. Build and tooling changes are in [the engineering log](DEVLOG.md).

## [Unreleased]

### Added

- **Added weapon cycling on the D-pad.** Pressing a direction again while you hold that slot's weapon draws the next weapon of the same role, and the slot keeps it.
- **Added holstering with a quick double-tap on the D-pad.**
- **Added a weapon picker on a held D-pad direction.** It lists every weapon of that slot's group, heavy weapons on down; taps now act when you let go.
- **Added one-shot weapons on R3.** A tap draws a grenade, the throwing knives or the PS20, and R2 throws it; a hold picks which.
- **Added a picker for medkits, cells, food and drink.** Hold Triangle and let go on one to make it what a Triangle tap uses.
- **Added an ammo picker on a held reload button.** With nothing to interact with, a tap of Square now reloads when you let go.
- **Added a switch you choose on L3.** It's the flashlight until you hold L3 to pick an augmentation or charged gear.
- **Added quick load on a held touchpad.** A tap still quick-saves.
- **Added a quick tap on L1 that repeats your last augmentation switch.**
- **Added carry and swap holds on interact.** Hold Square to lift a body, dropping its items, or to swap a weapon you have no room for.
- **Added auto pickup as a setting, off by default.** It takes ammo, credits, nanokeys and more of the medkits, cells, tools and food you carry.
- **Added trigger effect strength to the in-game settings.**
- **Added ATM logins to known codes.** An ATM fills in an account number and PIN that your notes hold; you still press Login.
- **Added a crouch toggle on a quick tap.** A Circle tap keeps you crouched; holding Circle still crouches while held.

### Changed

- **The HUD belt shows only the D-pad slots and the R3 and heal items on a pad.** The full row returns when you use the keyboard or mouse.
- **The hold pickers look like the HUD belt.** Each strip is a second belt row, with the belt's labels, counts and selection border.
- **The R1 wheel now holds items only.** Every weapon is on the D-pad or R3, and medkits, cells, food and drink are on Triangle.
- **Quick heal now uses the smallest heal with no ill effect.** A Triangle tap uses candy bars and soda first, then soy food, then medkits.

### Removed

- **Removed pins from the item wheel.** The wheel and belt now show what the game decides, and R3 and Triangle do nothing while the wheel is open.
- **The pad no longer leans.** The keyboard's lean keys still work.

### Fixed

- **The pad belt's frame no longer breaks two-thirds along.** Its top and bottom edges now run straight to the right end.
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
