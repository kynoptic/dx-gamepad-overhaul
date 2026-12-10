# How the haptics are designed

The rules a haptic cue, trigger effect or pad-speaker sound follows in this overhaul, and the engine behaviour behind them. [The haptics page](haptics.md) lists the cues and settings, [the haptics tuning reference](haptics-tuning.md) has the recipe syntax, and [the haptics sound map](haptics-sound-map.md) traces each cue to its game sound.

## Where a cue's values come from

A recipe is this repository's own: the cue's length, its level over time, its pitch over time and its side, in a few layers. The water footstep and the heartbeat follow the RDR2 DualSense mod's recipes, which [the third-party notices](../THIRD-PARTY-NOTICES.md) credit.

A footstep is the quietest cue. The game script sends a full run at strength 0.19 (`PadHaptics.Step`), under half the step recipes' `ref` of 0.45, and carpet is the faintest floor. The level was set by feel: a run at 0.62 and then at 0.31 felt too prominent in play, and at 0.11 carpet and stone were hard to tell apart.

Footsteps come in three families, because by vibration alone a player tells hard, soft and loose ground apart far more reliably than two floors of one family. Inside a family, each floor's attack, length and number of impacts follow the game's own step sounds for it, with the differences widened: at a footstep's low level the pad shows less than the ear hears.

- **Hard floors** (stone, tile, wood, metal) are short. More vibration reads as softer ground, so a hard floor gets little of it: a 95 to 70 Hz tone on stone felt squishy. Felt on the pad at a footstep's level, four floors that differed mostly in pitch were the same step, so they differ in pattern and length instead. Stone is one sharp tick of 20 ms. Tile is two ticks 70 ms apart. Wood is a lower, rounder knock near 90 Hz. Metal is a tick with a 220 ms ring, two tones 17 Hz apart so that it wavers.
- **Carpet** is one steady pitch near 55 Hz with a 30 ms rise and no click, as a soft double swell. A lower sine needs a triangle's harmonics to be felt, and those harmonics made carpet feel like a hard floor.
- **Earth and grass** are loose ground: eleven single-cycle grains at random pitches from 150 to 320 Hz, scattered over 150 ms and drawn anew each step (`n` and `t` in [the recipe syntax](haptics-tuning.md#recipe-syntax)). Random pitch from grain to grain reads as gritty; one steady pitch reads as soft, which is carpet's side of the contrast.

A recipe that samples a wave, fits it point by point, or copies its event timings and levels is a copy of that wave and doesn't go in.

Randomness makes a repeated cue its own: prefer `vary`, or a layer with a random level (`j`), to fixed timing for anything the game plays over and over.

A footstep waits for its sound. The game sends the cue in the tick it plays the sound, but the sound takes the TV's audio path and the haptic doesn't; with a receiver in the chain the gap was measured at 260 ms, most of the 330 ms between a run's steps, so each step was felt nearer the previous step's sound than its own. `PadHaptics.Step` passes the player's Controller Speaker Delay to `GamepadFeel` as a fourth value, and the launcher starts the cue that late (`Haptics::Delayed` for a recipe, a wait for a recorded wave). Cues that answer the trigger or the picture aren't delayed.

## A cue must fit its cadence

The launcher starts a new voice, one playing copy of a recipe, on every cue and drops the oldest at 12. A cue longer than the gap between its starts stacks: ten lock ticks at 90 ms, each a second long, summed to a near-constant buzz. So a cue the game repeats finishes before the game fires it again.

| Cue | The game fires it every |
| --- | --- |
| `pick_tick`, `hack_tick` | 0.09 s at most (`toolTickAt` in `PadHaptics.uc`) |
| `breath` | 0.6 to 1.8 s |
| `shot_rifle` | 0.1 s, one cue per bullet |
| `shot_shotgun` | 0.3 s (sawed-off) or 0.7 s (assault shotgun) |

A test in `launcher/tests/HapticsTests.cpp` holds the ticks to 90 ms, the breath to 600 ms and the rifle shot to 200 ms; a new repeated cue goes into that test. The shotgun cue is longer than both shotguns' cadence and isn't in the test.

Judge a candidate at the game's rate. A cue that feels right played alone, or at a slower gap, can turn to mush in play.

[The recipe syntax](haptics-tuning.md#recipe-syntax) gives a layer's length and the clamps on it.

## How the game paces gunfire

Read from Transcended's `DeusExWeapon`:

- **`Fire()` handles only the first bullet of a burst.** A held automatic's later bullets come from `GenerateBullet()` in the `NormalFire` state (`Sleep(GetShotTime())`, then `GenerateBullet`, then back to the start), and the flamethrower's stream from `GenerateBullet` in `FlameThrowerOn`. A cue hooked only in `Fire()` plays once per trigger press, which is why `PadHaptics.Bullet` exists.
- **Every held gun refires, single-shot ones included.** For the player, `Finish()` calls `Fire` again while the trigger is down. The interval is `GetShotTime()`, which is plain `ShotTime` for the player; the Combat augmentation scales melee only.
- **The real rate sits below `1 / ShotTime`.** A latent `Sleep` ends on the first frame after its time is up and the overshoot is lost, so the rate drops with frame rate: 0.1 s at 60 fps is 6 or 7 frames.

So per-shot feedback is hooked at `GenerateBullet` as well as `Fire`, never run on a timer. A DualSense vibration effect at `1 / ShotTime` Hz drifts against the shots; a pulse per `GenerateBullet` call can't.

| Weapon | `ShotTime` | Automatic |
| --- | --- | --- |
| Assault rifle | 0.1 (1.0 on 20mm, which also turns automatic off) | yes |
| Assault shotgun | 0.7 | yes |
| Flamethrower | 0.1 | yes |
| Pepper gun | 0.075 | yes |
| Pistol | 0.6 | no |
| Stealth pistol | 0.15 | no |
| Sawed-off shotgun | 0.3 | no |
| Sniper rifle | 1.5 | no |
| GEP gun | 2.0 | no |
| LAW | 0.3 | no |
| Mini-crossbow | 0.8 | no |
| Riot prod | 1.0 | no |
| Plasma rifle | 0.5, the default | no |

The delay in play between a bullet and its trigger kick hasn't been measured.

## What plays on the pad's speaker

The speaker should feel like the item in your hand, and sounds from the world need the TV's direction.

- **Only sounds from the object in the hand.** A LAM's arming beep when selected is in hand and goes to the pad. A thrown or placed LAM's fuse, proximity and disarm beeps and its wall clack come from the world and stay on the TV. The nanokey ring is the one exception: its rattle goes to the pad on every key unlock, though the pad's door action never puts the ring in the hand, because the keys are the player's own and the sound has no direction to lose.
- **The pad instead of the TV, never both.**
- **Fall back to the TV by itself.** A sound goes to the pad only when its speaker can play; otherwise the game plays it as stock, with no setting to change.
- **Every pad-audio behaviour has a menu setting.** A switch that lives only in an ini isn't enough.

### How a sound reaches the pad

The pad's audio device has four channels: 1 and 2 feed the speaker, and 3 and 4 the two haptic actuators. The launcher writes one stream for all four, so a pad sound starts in step with its cue's haptic.

`PadSound.uc` asks the launcher with `GamepadSound play <Package.Group.Name> [volume] [pitch] [delay ms]` (or `loop <slot> <sound> [volume] [delay ms]` and `stop <slot>`), and the call site plays the sound on the TV itself unless the launcher answers `pad`. The launcher answers only when `PadSpeaker` is on, the pad's audio device is open and `System\PadSounds` has the sound. AI hearing is `AISendEvent`, separate from playback, so NPCs react as before.

The DualSense plays nothing from its speaker channels on a PC until an effects packet sets the speaker volume and output path, and SDL never sends one. When HD output starts, the launcher sends the setting Linux's `hid-playstation` driver uses (`Haptics::BuildSpeakerPacket`): speaker volume `0x64`, the output path on the speaker and the speaker preamp at +6 dB. That path plays the right channel, so the launcher puts each sound on both.

A loopback recording of the pad's audio device shows sound arriving on channels 1 and 2 whether or not the speaker is on, so loopback can't prove a pad sound is audible. Only the pad can.

The delay slider's test sound is `CombatKnifeHitSoft`, picked for its sharp start, and the launcher counts the delay in audio frames.

## Settings must do something

An in-game option that saves and shows a value but changes nothing reads as applied. When a change leaves an option dead (its target file, folder or code path isn't the one in use), fix the binding. Where that can't be done, as in a compiled package with no source, say so in the docs.
