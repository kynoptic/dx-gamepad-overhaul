# Deus Ex haptics sound map

Which game sound plays at the moment each haptic cue fires, traced through the merged script source. For each cue in the launcher's `kBuiltins` (`launcher/src/Haptics.cpp`), the table names the hook that fires the cue, the sound objects the game plays there, the class and function that play them, and when the sound starts relative to the haptic.

**Sources.** The cue logic is `merge/DeusEx/Classes/PadHaptics.uc` and its `// Controller merge` callers in the patched classes (`merge/DeusEx/patches`), plus `RadialMenuWindow.uc` in DXController. Classes the merge doesn't override come from the exported vanilla-plus-Transcended source in a build's `export\DeusEx\Classes`. Each sound name below matches a sound `tools/extract_game_sounds.py` copies out of `System\DeusExSounds.u` and `Sounds\Ambient.uax` (one MP3, `Menu_SpeechTest`, isn't a wave and is skipped). Durations are the extracted waves' lengths.

**Not covered by the trace.** Animation notifies (the footstep and melee-hit moments) and engine-native code (zone splashes, inventory pickup sounds) aren't in the exported script, so the timing of those rows says what the script can show and no more. Nothing here was checked in play.

## How to read the timing column

- **Same tick, sound after:** the haptic call and the `PlaySound` run in the same function in that order, so both start in the same frame. The launcher still adds its own output latency to the haptic.
- **Same tick, sound before:** the same, with the `PlaySound` first.
- **Next HUD tick:** the cue comes from `PadHaptics.Tick`, which `HUDObjectBelt` calls every frame and which watches state rather than events. It fires on the first frame that sees the change, so it lands in the same frame as the sound or one frame later.
- A sound marked **loop** is an `AmbientSound`, which plays for as long as the actor holds it rather than once.
- **In hand** marks a sound that comes from the item the player holds, the candidates for [the pad's speaker](#held-item-sounds-on-the-pads-speaker).

## Weapons

`Shot()` runs in `DeusExWeapon.Fire()` just before the view shake, the trace or projectile and `PlayFiringSound()`, so a gun's sound starts in the same tick, after the haptic. The trigger kick (`GamepadTriggerKick`) goes out in the same `Shot()` call. `PlayFiringSound()` plays `FireSound` through `PlaySimSound` with a 2048-unit radius (4096 for the sniper rifle), or `StealthPistolFire` whenever a silencer is fitted. Projectile weapons with no `FireSound` sound from the projectile's `SpawnSound`, which `DeusExProjectile`'s flying state plays on spawn, inside the same `Fire()` call.

**Automatics.** A held automatic (assault rifle, assault shotgun, flamethrower, pepper gun) calls `Fire()` once, then `GenerateBullet()` every `ShotTime` from the `NormalFire` state, and calls `Fire()` again each time the firing animation ends while the trigger is held (`NormalFire.AnimEnd`). Only the `Fire()` calls play the firing sound. Bullets in between are silent, except with a silencer, where `GenerateBullet()` plays the firing sound first. `Bullet()` repeats the shot cue for every bullet of a gun with a trigger kick, so the assault rifle's pad pulses every 0.1 s while its 0.45 s `AssaultGunFire` sounds once per animation cycle. The flamethrower and pepper gun have no kick, so their bullets only keep the trigger buzzing, and `shot_flame` plays on the `Fire()` calls alone, in step with their firing sound.

| Cue | Game moment | Sound objects | Plays from | Timing vs haptic | In hand |
| --- | --- | --- | --- | --- | --- |
| `shot_pistol` | `WeaponPistol` fires | `DeusExSounds.Weapons.PistolFire` (0.76 s) | `DeusExWeapon.PlayFiringSound` (`FireSound`) | Same tick, sound after | Gunshot, too loud for the pad |
| `shot_stealth` | `WeaponStealthPistol` fires, or any gun with a silencer fitted, the sniper rifle included | `DeusExSounds.Weapons.StealthPistolFire` (0.20 s) for every silenced gun | `PlayFiringSound` (hard-coded when `bHasSilencer`) and, on a silenced automatic, `GenerateBullet` | Same tick, sound after; on a silenced automatic's later bullets, same tick, sound before | Yes: quiet enough for the pad |
| `shot_rifle` | `WeaponAssaultGun` fires 7.62 mm | `DeusExSounds.Weapons.AssaultGunFire` (0.45 s) | `PlayFiringSound` | First shot same tick, sound after; then once per firing animation while the pad kicks every bullet | Gunshot |
| `shot_shotgun` | `WeaponAssaultShotgun`, `WeaponSawedOffShotgun` | `DeusExSounds.Weapons.AssaultShotgunFire` (0.53 s); `DeusExSounds.Weapons.SawedOffShotgunFire` (1.02 s) | `PlayFiringSound` | Same tick, sound after; the assault shotgun repeats as an automatic, every 0.7 s | Gunshot |
| `shot_sniper` | `WeaponRifle` without a silencer | `DeusExSounds.Weapons.RifleFire` (1.04 s), 4096-unit radius | `PlayFiringSound` | Same tick, sound after | Gunshot |
| `shot_heavy` | `WeaponGEPGun`, `WeaponLAW`, or the assault rifle on 20 mm | GEP: `DeusExSounds.Weapons.GEPGunFire` (2.17 s), or `GEPGunFireWP` (1.00 s) with WP rockets. LAW: `DeusExSounds.Weapons.LAWFire` (0.47 s) and `DeusExSounds.Robot.RobotFireRocket` (1.72 s) together. 20 mm: `DeusExSounds.Weapons.AssaultGunFire20mm` (0.53 s) | GEP and 20 mm: the projectile's `SpawnSound` (`Rocket`, `RocketWP`, `HECannister20mm`), as the weapon's `FireSound` is None for projectiles. LAW: `FireSound` and `RocketLAW.SpawnSound` | Same tick, sound after | Launch, too loud for the pad |
| `shot_plasma` | `WeaponPlasmaRifle` | `DeusExSounds.Weapons.PlasmaRifleFire` (1.45 s) | `PlayFiringSound` | Same tick, sound after | Partly: its charge-and-hum tail |
| `shot_flame` | `WeaponFlamethrower`, `WeaponPepperGun` | `DeusExSounds.Weapons.FlamethrowerFire` (1.26 s); `DeusExSounds.Weapons.PepperGunFire` (1.14 s) | `PlayFiringSound` on each `Fire()` call | Same tick, sound after, once per firing animation | Pepper gun: yes, a spray can's hiss |
| `shot_dart` | `WeaponMiniCrossbow` | `DeusExSounds.Weapons.MiniCrossbowFire` (0.58 s) | `Dart.SpawnSound` | Same tick, sound after | Yes: a quiet mechanism |
| `shot_prod` | `WeaponProd` | `DeusExSounds.Weapons.ProdFire` (0.84 s) | `PlayFiringSound` | Same tick, sound after | Yes: the prod's crackle |
| `shot_throw` | Throwing a grenade (LAM, gas, EMP, scramble) or a shuriken, through `Swing()`; also the PS20 (`WeaponHideAGun`), which no other `ShotRecipe` branch matches | Throws: none. The grenades and shuriken have no `FireSound`, and the projectile spawns later, at the throw animation's notify, with no `SpawnSound`. PS20: `DeusExSounds.Weapons.PlasmaRifleFire` | PS20: `PlayFiringSound` | Throws: silent at the cue; a grenade's later bounces play `ThrownProjectile.MiscSound` (`DeusExSounds.Generic.MetalBounce1`). PS20: same tick, sound after | n/a |
| `melee_swing` | A melee weapon swings | `DeusExSounds.Weapons.CombatKnifeFire` (0.22 s), `CrowbarFire` (0.28 s), `BatonFire` (0.27 s), `SwordFire` (0.37 s), `NanoSwordFire` (0.37 s) | `PlayFiringSound` in `Fire()`'s hand-to-hand branch | Same tick, sound before | Yes: the swing's whoosh |
| `melee_hit` | The swing's trace hits something: `ProcessTraceHit` on a hand-to-hand weapon | The weapon's `Misc1Sound` on a pawn or carcass (`CombatKnifeHitFlesh`, `CrowbarHitFlesh`, `BatonHitFlesh`, `SwordHitFlesh`, `NanoSwordHitFlesh`), `Misc3Sound` on a decoration (`…HitSoft`), `Misc2Sound` on a wall (`…HitHard`); `DeusExSounds.Generic.GlassHit1` on glass and bottles, `PaperHit1` on cigarettes, `BulletProofHit` on a glass wall | `DeusExWeapon.SpawnEffects`, which `ProcessTraceHit` reaches through `SelectiveSpawnEffects` after the cue | Same tick, sound after. The trace itself runs at the attack animation's notify, partway into the swing, not at the swing cue | No: the sound is at the target |
| `dry_fire` | Fire with an empty clip or no ammo | `DeusExSounds.Generic.DryFire` (0.08 s), every gun's `Misc1Sound` | `PlaySimSound` in `Fire()`, the line before the cue | Same tick, sound before. Firing under water plays the same sound with no cue | Yes |
| `reload_out` | A reload starts: `Reload` state calls `NotifyOwner(True)`, which calls `DeusExPlayer.Reloading` | The weapon's `CockingSound`, the reload-begin sound: `DeusExSounds.Weapons.PistolReload` (1.07 s), `StealthPistolReload`, `AssaultGunReload` (0.45 s), `AssaultShotgunReload`, `SawedOffShotgunReload`, `RifleReload`, `GEPGunReload`, `PlasmaRifleReload`, `FlamethrowerReload`, `PepperGunReload`, `MiniCrossbowReload`, `ProdReload` | `DeusExWeapon` state `Reload`, `Owner.PlaySound(CockingSound)` | Same tick, sound before (then the `ReloadBegin` animation starts) | Yes |
| `reload_in` | A reload ends: `NotifyOwner(False)` calls `DeusExPlayer.DoneReloading` | The weapon's `AltFireSound`, the reload-end sound: `DeusExSounds.Weapons.StealthPistolReloadEnd` (0.17 s), `AssaultGunReloadEnd` (0.80 s), and the matching `…ReloadEnd` of the assault shotgun, sawed-off, rifle, plasma rifle, flamethrower, pepper gun, crossbow and prod. The pistol, GEP gun and LAW have none | `Reload` state, after `Sleep(GetReloadTime())` | **Sound before by the length of the `ReloadEnd` animation**: the state plays the sound, plays `ReloadEnd`, waits for it to finish, then notifies. The animation's length is in the mesh, not the script. Moving the cue beside `PlaySound(AltFireSound)` would align them | Yes |

## Damage

`Hit()` runs in `DeusExPlayer.PlayDXTakeDamageHit` after `PlayHit`, which calls `Human.PlayTakeHitSound`. The pain voice therefore starts in the same tick, before the haptic. `PlayTakeHitSound` skips the sound when the last one played less than 0.5 to 1.5 s ago (random), so in a burst of hits most cues play with no voice. The damage's own source sound (the shooter's gunshot, the grenade's blast) comes from the attacker's or projectile's code, at its own moment.

| Cue | Damage types | Sound objects | Plays from | Timing vs haptic | In hand |
| --- | --- | --- | --- | --- | --- |
| `hit_bullet` | `Shot`, `AutoShot`, `Sabot` | `DeusExSounds.Player.MalePainSmall` (0.44 s), `MalePainMedium` or `MalePainLarge` (0.60 s), a third each; `MalePainSmall` under water. No bullet-impact sound on the player in single player: `BodyHit` is multiplayer only | `Human.PlayTakeHitSound` | Same tick, sound before; throttled | No |
| `hit_blunt` | Everything not listed elsewhere: falls (`fell`), melee, bites, crushing | Pain voice as above | `PlayTakeHitSound` | Same tick, sound before; throttled. A fall also plays the landing's footstep and cues `land` (below) | No |
| `hit_explosion` | `Exploded` | Pain voice; the blast is the projectile's `ImpactSound`: `DeusExSounds.Weapons.LAMExplode` (2.84 s), `DeusExSounds.Generic.SmallExplosion1` (1.50 s, rockets), `LargeExplosion1` (2.84 s, the thrown-grenade default) | Voice: `PlayTakeHitSound`. Blast: `DeusExProjectile.Explode`, which plays the sound before the damage reaches the player | Blast before, same tick or the frames just after; voice same tick, before | No |
| `hit_burn` | `Burned`, `Flamed` | Pain voice | `PlayTakeHitSound` | Same tick, sound before; throttled | No |
| `hit_shock` | `EMP`, `Shocked`, `Stunned`, `NanoVirus` | Pain voice; an EMP grenade's blast is `DeusExSounds.Weapons.EMPGrenadeExplode` (0.78 s) | `PlayTakeHitSound`; the grenade's `Explode` | Same tick, sound before; throttled | No |
| `hit_gas` | `Radiation`, `PoisonGas`, `TearGas`, `HalonGas` | `DeusExSounds.Player.MaleEyePain` (0.89 s) for tear and halon gas, `MaleCough` (0.47 s) for poison gas, the pain voice for radiation; a gas grenade's blast is `DeusExSounds.Weapons.GasGrenadeExplode` (0.79 s) | `PlayTakeHitSound` | Same tick, sound before; throttled | No |
| `hit_poison` | `Poison`, `PoisonEffect` | Pain voice | `PlayTakeHitSound` | Same tick, sound before; throttled | No |
| `hit_drown` | `Drowned` | `DeusExSounds.Player.MaleDrown` (1.88 s), 80% of the time | `PlayTakeHitSound`, water branch | Same tick, sound before; throttled, and one hit in five has no sound | No |

## Movement and body

| Cue | Game moment | Sound objects | Plays from | Timing vs haptic | In hand |
| --- | --- | --- | --- | --- | --- |
| `step_soft` | A footstep on `Textile` or `Paper` | `DeusExSounds.Player.CarpetStep1` to `CarpetStep4`, one at random | `Human.PlayFootStep`, Transcended's, which replaces `DeusExPlayer.PlayFootStep` for the player without calling it: `PlaySound(StepSound, SLOT_Interact)`, the line before `Step()`; the step itself is an animation notify | Same tick, sound before. The sound's volume (speed, mass, Run Silent) is the cue's strength. A crouched step returns before both, so it has no sound and no cue | No |
| `step_earth` | `Foliage`, `Earth` | `GrassStep1` to `GrassStep4` (`DeusExSounds.Player`) | `PlayFootStep` | Same tick, sound before | No |
| `step_metal` | `Metal`, `Ladder` | `MetalStep1` to `MetalStep4` (0.32 s) | `PlayFootStep` | Same tick, sound before | No |
| `step_tile` | `Ceramic`, `Glass`, `Tiles` | `TileStep1` to `TileStep4` | `PlayFootStep` | Same tick, sound before | No |
| `step_wood` | `Wood` | `WoodStep1` to `WoodStep4` | `PlayFootStep` | Same tick, sound before | No |
| `step_stone` | `Brick`, `Concrete`, `Stone`, `Stucco` and any other floor. The cue reads the floor's texture group alone, so it also plays on `Plastic`, a decoration or a body, where Transcended picks another sound | `StoneStep1` to `StoneStep4` (0.25 s) | `PlayFootStep` | Same tick, sound before | No |
| `step_water` | Wading (feet in a water zone) or swimming | Wading: `DeusExSounds.Player.WaterStep1` to `WaterStep3` (0.84 s). Swimming: `Swimming` (1.12 s) or `Treading`, half each | `PlayFootStep` | Same tick, sound before | No |
| `water_enter` | The feet enter a water zone (`FootRegion.Zone.bWaterZone` turns true) | `DeusExSounds.Generic.SplashMedium` (1.55 s), `WaterZone.EntrySound`; then `Ambient.Ambient.Underwater` (loop) while in the zone. A map's own water zone can set other sounds | The engine's zone-change code, not in the exported script | Next HUD tick after the zone change; the splash's exact frame wasn't traceable | No |
| `land` | `DeusExPlayer.Landed`, at a fall speed above 175 (strength 0.25) | The landing footstep for the floor, as the `step_*` rows: `Human.PlayLanded` calls `PlayFootStep`, which also sends that floor's step cue. A fall over speed 700 adds `fell` damage: the pain voice and `hit_blunt`. `DeusExSounds.Player.MaleLand` exists but the landing code never plays it | `Human.PlayLanded` then `PlayFootStep` | Same tick, sound before; the step cue goes out just before the landing cue | No |
| `jump` | **No hook fires this cue.** The matching moment is `DeusExPlayer.DoJump` | `DeusExSounds.Player.MaleJump` (0.21 s), `JCDentonMale.JumpSound` | `DoJump`, `PlaySound(JumpSound)` | n/a until wired | No |
| `heartbeat` | Health 30 or below, every 0.7 to 1.2 s | None: the game plays no low-health sound | n/a | n/a | No |
| `breath` | Head under water with less than 35% air left | None while air runs low. When it runs out, drowning damage plays `MaleDrown` with `hit_drown`; `DeusExSounds.Player.MaleGasp` (3.24 s) is in the package, but no exported script plays it | n/a | n/a | No |

## Tools and augmentations

| Cue | Game moment | Sound objects | Plays from | Timing vs haptic | In hand |
| --- | --- | --- | --- | --- | --- |
| `pick_tick` | Each 0.01 drop in a door's `lockStrength` while `bPicking`, at most every 0.09 s | `DeusExSounds.Generic.LockpickRattling` (1.08 s), **loop** for the whole pick | `SkilledTool` state `UseIt`, `AmbientSound = useSound` (`Lockpick.UseSound`) | No per-tick sound: the cue runs over a steady loop. The strength drops in `DeusExMover.Timer` every 0.1 s and the cue follows on the next HUD tick | Yes |
| `pick_done` | `lockStrength` reaches 0 | No unlock sound; the rattle loop stops (`StopIt` sets `AmbientSound = None`) and a message prints | `DeusExMover.Timer` then `StopPicking` | Next HUD tick; the loop stops within a frame of the cue | Yes, the loop's end |
| `hack_tick` | Each 0.01 drop in a device's `hackStrength` while `bHacking` | `DeusExSounds.Generic.MultitoolUse` (1.46 s), **loop** | `SkilledTool.UseIt` (`Multitool.UseSound`) | As `pick_tick` | Yes |
| `hack_done` | `hackStrength` reaches 0 | No hack sound in `HackableDevices`; the loop stops, and the device's own `HackAction` runs | `HackableDevices.Timer`, `StopHacking`, `HackAction` | Next HUD tick | Yes, the loop's end |
| `aug_on` | The number of active augmentations rises | `DeusExSounds.Augmentation.AugActivate` (1.52 s), shared by every augmentation; `AugLoop` (2.71 s) becomes the player's **loop** when it is the first active one, unless Transcended's `bNoAugIdleHumSound` is set | `Augmentation.Activate` | Next HUD tick | No: in the body |
| `aug_off` | The number falls | `DeusExSounds.Augmentation.AugDeactivate` (1.51 s); `AugLoop` stops with the last one. Running out of energy deactivates them all at once: one sound each, one cue | `Augmentation.Deactivate`; `AugmentationManager` when energy runs out | Next HUD tick | No |

## World and interface

| Cue | Game moment | Sound objects | Plays from | Timing vs haptic | In hand |
| --- | --- | --- | --- | --- | --- |
| `shake` | A view shake no other cue covered in the last 0.15 s: a `ShakeTrigger`, the scripted quakes in missions 9 and 15, a dog's or karkian's bite | No sound of its own: the trigger's map, the mission script or the animal's attack supplies it | `DeusExPlayer.ShakeView` | Depends on the source | No |
| `pickup` | **No hook fires this cue.** The matching moment is the `DoFrob` call in `DeusExPlayer.HandleItemPickup` | Single player plays no pickup sound from the exported script; `DeusExSounds.Generic.WeaponPickup` is multiplayer only. The engine's `Inventory` may play one (not exported) | n/a | n/a until wired | Yes, if one plays |
| `detect` | A camera that has seen the player counts toward its alarm (opt-in, `bHapticDetect`) | `DeusExSounds.Generic.Beep6` (0.40 s), played every frame of the last 0.1 s of each half second, so about two beeps a second; `CameraHum` loops throughout; `Ambient.Ambient.Klaxon2` loops once the alarm trips | `SecurityCamera.Tick` | **Not aligned**: the beep keeps a fixed 2 Hz while the cue speeds up from every 0.55 s to every 0.15 s as the alarm nears | No |
| `ui_tick` | A wheel's highlight moves to a new slot (`RadialMenuWindow`), or a hold strip's highlight steps to another entry (`RolePickerWindow`) | None: `RadialMenuWindow` plays only `DeusExSounds.UserInterface.Menu_Press`, when Square or the D-pad steps ammo on the stock weapon page, and `RolePickerWindow` plays nothing. The stock menus' focus sound is `Menu_Focus` (0.06 s) | n/a | n/a | n/a |
| `ui_confirm` | **No hook fires this cue** | Stock menus confirm with `DeusExSounds.UserInterface.Menu_OK` (0.22 s) or `Menu_Press` | Menu window classes | n/a until wired | n/a |
| `ui_deny` | **No hook fires this cue** | Stock menus cancel with `DeusExSounds.UserInterface.Menu_Cancel` (0.12 s) | Menu window classes | n/a until wired | n/a |

## Held-item sounds on the pad's speaker

The rows marked **in hand** are the sounds a player would hear from the controller if the controller were the item. [The haptics page](haptics.md#sounds-on-the-pads-speaker) has the settings, and [How the haptics are designed](haptics-design.md#what-plays-on-the-pads-speaker) covers the rule and the route a sound takes.

**What moves to the pad.** Every weapon's `SelectSound` (through `DeusExWeapon.PlaySelect`, which wraps the engine's: a LAM's arming beep, `LAMSelect`, is one), the sawed-off's pump, both reload sounds, the dry click, a melee weapon's swing, the GEP gun's `TrackingSound` and `LockedSound`, the `useSound` loop of the lockpick and multitool (`SkilledTool`, one loop slot, stopped by `StopIt`, `DownItem`, the tool's destruction and a map change), and the nanokey ring's `useSound`, `KeysRattling`, once per key use (`NanoKeyRing`'s own `UseIt` state, which replaces `SkilledTool`'s code; the pad's door action uses the ring without putting it in the hand). The routing table for the folder is `PAD_SOUNDS` in `tools/build_pad_sounds.py`.

**Not checked.** Whether a stream carries the speaker's channels to a client's pad is untested, and the speaker's level against the TV is a starting value (`PadSpeakerVolume`).
