# Haptics, triggers and the pad speaker

With this repository's launcher, the pad rumbles for what happens to you. A DualSense adds a trigger effect for the weapon in hand, finer vibration (HD haptics) and held-item sounds on the pad's speaker. This page covers what you feel and the settings. The pad layout and wheels are on [the controls page](features.md), and recipes and tuning commands are in [the haptics tuning reference](haptics-tuning.md).

## What each pad gets

A DualSense on a USB cable gets everything. Over Bluetooth it gets rumble and trigger effects. Any other pad gets rumble.

| Feature | Needs |
| --- | --- |
| Rumble cues | Any pad SDL can rumble, including the virtual DualShock 4 a streamed session sees; whether that rumble reaches the client's pad is unchecked |
| Trigger effects | A DualSense connected to the PC itself, over USB or Bluetooth |
| HD haptics and the pad's speaker | The DualSense's audio device: the pad on a USB cable, or an adapter or streaming host that passes the pad's audio through. Bluetooth carries no audio device, so cues play as rumble and sounds stay on the TV |

## Rumble cues

| Event | What you feel |
| --- | --- |
| A shot | A cue for the weapon's class; a silencer has its own. Strength follows the weapon's recoil |
| Melee | A swing, and a hit when the swing connects |
| An empty gun, a reload | A dry click; the magazine out, then in |
| Damage taken | A cue for the damage type, stronger with more damage and weighted toward the side the hit landed on. A hit that armour or an augmentation reduced plays at the damage you took |
| Landing | Stronger with fall speed; small drops are skipped |
| Footsteps | A cue for the floor material. Strength follows the footstep's own volume, so a slow or Run Silent step is quieter. Footsteps are the quietest cue. Stone is one sharp tick, tile two, wood a rounder knock and metal a tick with a ring; carpet is a faint soft swell, and earth or grass a gritty scatter of tiny taps. A crouched step is silent in Transcended, so it has no cue |
| Lockpick and multitool | A tick as the lock or panel weakens, and a release when it opens |
| Low health, low air | A heartbeat that starts at 30 health and quickens as it drops; a breath when air runs low |
| Augmentations | A cue when one turns on or off |
| Entering water | A cue as your feet go under |
| Any other view shake | Scripted quakes, shake triggers, dog and karkian bites |
| Wheels and hold strips | A detent as the highlight moves to a new slot or entry |
| Camera countdown | A pulse that quickens as a camera's alarm nears. Off unless `bHapticDetect` is on |

A pad has two rumble strengths, a heavy one in the left grip and a light one in the right. The launcher plays each part of a cue on one or the other by its frequency, so a low thud and a sharp click feel different.

After a shot or a hit, footsteps and the other everyday cues play at half strength for three seconds.

## HD haptics

A DualSense with its audio device plays each cue as a waveform on the pad's two haptic motors instead of as rumble, which gives a cue a shape, a pitch and a side. Rumble stays off while HD output runs.

The launcher looks for the audio device every five seconds, so plugging in a cable or starting a stream mid-game switches over. The log names the device when HD output starts and the reason when it can't.

## Trigger effects

R2 resists as you pull, then gives way: that drop is the break, and the gun fires exactly there. After each shot the trigger kicks, a short vibration that fades over a few steps.

| Weapon | R2 wall | Fires at | Kick after a shot | Empty |
| --- | --- | --- | --- | --- |
| Pistol and anything unlisted | Firm zone from 30% to 60% of the pull | 64% of the pull | Slow and heavy (28 Hz) | Limp |
| Stealth pistol | Light zone from 30% to 50% | 53% | Quick and high (60 Hz) | Limp |
| Sniper rifle | Full-strength zone from 40% to 80% | 84% | Long and slow (18 Hz) | Keeps its pull |
| Sawed-off shotgun | Firm zone from 30% to 60% | 64% | Slow and heavy (28 Hz) | Keeps its pull |
| Assault shotgun | Firm zone from 30% to 60% | 64% | Slow and heavy (28 Hz), on every shot | Limp |
| Assault rifle and other automatics | Short wall | 50% | A short bump (7 Hz, 20 ms) on every bullet, so the kicks keep step with the shots at any frame rate | Limp |
| GEP gun, LAW | Stiff wall | 60% | Long and slow (18 Hz) | Keeps its pull |
| Mini-crossbow | Late, stiff wall | 50% | Slow and heavy (28 Hz) | Keeps its pull |
| Plasma rifle | Heavy wall | 60% | Slow and heavy (30 Hz) | Keeps its pull |
| Throwing knives, grenades | Light squeeze | 50% and 60% | None | None |
| Riot prod | Steady resistance, no break | Default | None | Limp |
| Flamethrower, pepper gun | Steady resistance, no break | Default | None: buzzes at its rate of fire for as long as the stream runs | Limp |
| Melee | Free | Default | None | None |

- **A zone** resists over one stretch of the pull and snaps at its end; **a wall** resists along a curve that rises and then drops to free.
- **Keeps its pull** means an empty gun still resists and breaks, and the hammer falls on nothing.
- **Limp** means the trigger goes free, like a self-loader with its slide locked back. A reloading gun goes limp.

L2 gets a light zone from 30% to 50% of the pull when the weapon has a scope or laser to toggle. Both triggers go limp in menus, conversations and when the game loses focus, and the launcher clears them on exit. A crash can leave the last effect on the pad; `hapticsprobe reset` clears it.

The walls follow the weapon classes of [the RDR2 DualSense mod](https://github.com/OldKrab/rdr2-dualsense), and the zones were picked by feel. The plasma rifle, stealth pistol, prod and flame weapons have no RDR2 counterpart; theirs are this repository's picks.

## Sounds on the pad's speaker

The sounds of the item in your hand play on the DualSense's own speaker instead of the TV whenever the pad has its audio device:

- a weapon's select sound (a LAM's arming beep, a pistol's slide)
- reloads
- the dry click of an empty gun
- a melee weapon's swing
- the GEP gun's lock-on beeps
- the lockpick and multitool loops
- the nanokey ring's rattle, on every key unlock, with the ring in your hand or not

Every other sound stays on the TV, gunshots and a thrown or placed grenade's beeps included. NPCs hear these sounds as they always did. A headset in the pad's jack doesn't get them.

> [!IMPORTANT]
> The speaker stays silent until `System\PadSounds` exists. Setup builds that folder from your own copy of the game, and tells you when it couldn't. Without it, or over Bluetooth, every sound plays on the TV.

### Speaker settings

Sound Settings has three rows:

| Row | Stored as | Effect |
| --- | --- | --- |
| **Controller Speaker** | `PadSound.bPadSpeakerOff` in `User.ini` | Off keeps every sound on the TV for that player |
| **Controller Speaker Volume** | `PadSound.PadSpeakerVolume`, 0 to 255 | A slider on the game's OFF to MAX scale; the default, 127.5, is the middle of the slider and plays each sound at an eighth of its own level, and MAX at a quarter. It plays the menu's test sound on the pad as it moves |
| **Controller Speaker Delay** | `PadSound.PadSpeakerDelay`, 0 to 500 ms, default 60 | How long the launcher holds each pad sound, and each footstep haptic, back |

The pad's speaker skips the game's mixer and the TV, so without a delay its sounds land ahead of the picture and the TV's sounds. Moving the delay slider plays a soft, low knock on the TV and on the pad at once: set it where the two sound as one.

Footstep haptics wait the same time, so a step is felt when its sound arrives, not before. Every other cue stays instant: a shot or a hit answers your trigger and the picture, which the TV doesn't delay.

## Launcher settings

The launcher's settings are in `[DXController.Haptics]` in the main ini, `Documents\Deus Ex\System\Deus Ex Gamepad Overhaul.ini`. The launcher writes the defaults on first run, and `GamepadReload` at the console re-reads them:

| Setting | Default | Effect |
| --- | --- | --- |
| `Enabled` | `True` | `False` turns every cue and trigger effect off |
| `RumbleStrength` | `1.0` | Scales every rumble cue, 0 to 2 |
| `TriggerEffects` | `True` | `False` leaves the triggers alone. Settings → Controller → More Options → Trigger Effects sets it with `TriggerStrength` |
| `TriggerStrength` | `1.0` | Scales trigger resistance, 0 to 1; the menu offers 25%, 50%, 75% and 100% |
| `HDHaptics` | `True` | `False` keeps every cue on rumble even when the pad has its audio device |
| `HDStrength` | `1.0` | Scales every HD cue, 0 to 2 |
| `HDRecipes` | `True` | `False` plays the rumble recipes as waveforms on HD output instead of the HD set |
| `HDSamples` | `False` | `True` plays [your own recorded waves](haptics-tuning.md#recorded-waves) where a cue has one |
| `PadSpeaker` | `True` | `False` keeps every sound on the TV for the whole install, as the stock game plays it |
| `PadSpeakerVolume` | `1.0` | Scales the sounds on the pad's speaker, 0 to 2 |

The footstep cue and the camera-countdown cue have game-side switches, `bNoHapticSteps` and `bHapticDetect`, in [the belt and wheel settings](features.md#belt-and-wheel-settings).
