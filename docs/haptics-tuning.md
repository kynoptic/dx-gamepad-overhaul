# Haptics tuning reference

The cue names, recipe syntax and commands for changing how a cue feels. [The haptics page](haptics.md) covers what each cue is for and the settings; [How the haptics are designed](haptics-design.md) covers the rules a new recipe follows.

## Cue names

Each cue is a named recipe the launcher plays. A cue has a rumble recipe and an HD recipe.

| Event | Cues | Picked by |
| --- | --- | --- |
| A shot | `shot_pistol`, `shot_stealth`, `shot_rifle`, `shot_shotgun`, `shot_sniper`, `shot_heavy`, `shot_plasma`, `shot_flame`, `shot_dart`, `shot_prod`, `shot_throw` | Weapon class; a silencer picks `shot_stealth` |
| Melee | `melee_swing`, `melee_hit` | |
| An empty gun, a reload | `dry_fire`, `reload_out`, `reload_in` | |
| Damage taken | `hit_bullet`, `hit_blunt`, `hit_explosion`, `hit_burn`, `hit_shock`, `hit_gas`, `hit_poison`, `hit_drown` | Damage type |
| Landing | `land` | |
| Footsteps | `step_soft`, `step_earth`, `step_metal`, `step_tile`, `step_wood`, `step_stone`, `step_water` | Floor material |
| Lockpick and multitool | `pick_tick`, `pick_done`, `hack_tick`, `hack_done` | |
| Low health, low air | `heartbeat`, `breath` | |
| Augmentations | `aug_on`, `aug_off` | |
| Entering water | `water_enter` | |
| Any other view shake | `shake` | |
| Wheels and hold strips | `ui_tick` | |
| Camera countdown | `detect` | |

[The haptics sound map](haptics-sound-map.md) names the code that fires each cue and the game sound that plays with it.

## Recipe syntax

A recipe is one line of text: layers separated by `;`, each a `click`, `tone` or `noise` with a frequency and optional parameters. `tone 95>62` sweeps, `noise 180-420` is a band, and `click 150-320` is the pitch range a click's grains draw from.

| Parameter | Meaning |
| --- | --- |
| `a` | Strength, 0 to 1 |
| `d` | Decay in ms |
| `k` | Rise in ms |
| `h` | Hold at full strength before the decay, in ms |
| `c` | Click length in cycles |
| `p` | Pan, -1 left to 1 right; positive is the right grip |
| `@` | Delay in ms |

A layer lasts its rise plus its hold plus about 3.9 times its decay, which is where the level falls below 2 percent. `d`, `h` and `@` are clamped to 5000 ms without a message.

Nine more parameters act on HD output only:

| Parameter | Meaning |
| --- | --- |
| `w` | A click or tone's shape: 0 sine, 1 triangle, 2 square, 3 stepped noise, a random level each half cycle |
| `l` | A level modulator's rate in Hz |
| `m` | How far the modulator dips the level, 0 to 1 |
| `j` | A random level each modulator period, from 1 minus `j` up to full; 25 Hz when `l` is unset |
| `s` | How much of the cue's pan the layer follows: 1 follows, 0 ignores, -1 mirrors, so a hit can start on its side and hand across |
| `v` | The layer plays only when the cue's strength reaches it; a hit's strength is 0.45 plus a fortieth of the damage |
| `n` | A click's grains, up to 32: that many copies of the click, scattered at random over `t` and drawn anew each start, each at a random pitch in the click's range and, with `j`, a random level. For loose ground such as earth; rumble plays one click |
| `t` | The time in ms the grains scatter over; `n` needs it |
| `g` | A sweeping tone's glide: 0, the default, glides toward the second frequency during the decay; 1 glides in a straight line over the rise and hold and then stays there, for a tail that climbs in pitch as it swells |

Words that apply to the whole recipe:

| Word | Meaning |
| --- | --- |
| `ambient` | Marks the recipe as an everyday cue |
| `combat` | Marks it as one that quiets the everyday cues |
| `alternate 0.85` | HD only: sends each start to the other actuator, panned that far |
| `ref 0.45` | HD only: the strength at which a recorded wave plays at its own level |
| `vary 0.05 0.2` | HD only: gives each start a random pitch within 5 percent either way and a level from 80 percent to full, so a cue that repeats, such as a footstep or a held gun, never plays exactly the same twice |

## Recorded waves

With `HDSamples` on in [the launcher settings](haptics.md#launcher-settings), `System\HapticSamples\<cue>.wav` replaces that cue's HD recipe. This repository ships no waves: the folder is for your own.

- `<cue>.2.wav` and so on are further takes, played at random without repeating one.
- `<cue>@0.85.wav` is a take that plays only from that strength up, so a hit's takes can follow its size.
- Any PCM or float WAV of one or two channels plays at its own rate.
- The HD recipe still supplies the cue's flags, `ref` and `vary`; a varied wave plays faster or slower by its pitch factor, as a sound does.

## Probe commands

`hapticsprobe.exe` shares the launcher's code, so what it plays is what the game plays. Run it from a terminal in the game's `System` folder.

| Command | Does |
| --- | --- |
| `hapticsprobe list` | Prints every built-in recipe |
| `hapticsprobe listhd` | Prints the HD recipes |
| `hapticsprobe feel shot_pistol` | Plays a recipe on the pad |
| `hapticsprobe recipe "click 260; tone 95>62 d26 a0.75"` | Plays a line you type |
| `hapticsprobe trigger R curve 0 1 1 2 4 6 0 0 0 0` | Holds a trigger effect while it prints the pull |
| `hapticsprobe kick R 60 12 7 4 1` | Plays a kick five times |
| `hapticsprobe fire R curve 0 1 1 2 4 6 0 0 0 0 kick 60 12 7 4 1 every 600` | Holds the pistol's curve and fires as the game does when the pull crosses the fire point: a kick after each shot and another shot every 600 ms while held (`auto <hz>` buzzes like the flamethrower instead) |
| `hapticsprobe demo` | Walks through rumble in each grip, a few recipes and both triggers |
| `hapticsprobe hd shot_pistol 1 0 3` | Plays a cue's HD recipe three times on the pad's audio device. It needs no SDL pad, so it works on a streamed pad too; `classic:shot_pistol` plays the rumble recipe as a waveform |
| `hapticsprobe hdwav <file.wav> 1 0 3 600 shot_pistol` | Plays a recorded wave there as that cue would (its `ref` and footstep alternation); leave the cue off to play it plain |
| `hapticsprobe samples "<folder>"` | Loads a sample folder the way the launcher does and lists each take |
| `hapticsprobe render "<recipe>" out.wav 48000 1 stereo` | Writes the waveform at a strength, both actuators with `stereo` |
| `hapticsprobe speaker <file.wav> [volume] [times] [gap ms]` | Turns the pad's speaker on and plays a sound there, the quickest check that the speaker works |
| `hapticsprobe reset` | Clears a trigger effect a crash left on the pad |

A trigger curve is ten resistance levels, one per tenth of the pull. The game's fire points assume those ten zones are spread evenly across the trigger's travel, so tune a break that feels early or late against the shot with `fire <n>` in the curve.

## Game console commands

| Command | Does |
| --- | --- |
| `GamepadHaptics set shot_pistol <recipe>` | Replaces a recipe until the game closes |
| `GamepadHaptics sethd shot_pistol <recipe>` | The same for an HD recipe |
| `GamepadHaptics list`, `listhd` | Print the recipes; `listhd` marks cues with a recorded wave |
| `GamepadHaptics samples` | Reloads `System\HapticSamples` and `System\PadSounds` |
| `GamepadHaptics hdsource samples\|hd\|classic` | Switches what HD output plays for the session |
| `GamepadHaptics status` | Shows the current state |
| `GamepadTrigger R <effect>` | Tries a trigger curve live; the weapon's own profile returns on the next weapon change |
| `GamepadTriggerKick R <hz> <step ms> <strengths>` | Tries a kick live |
| `GamepadReload` | Re-reads the launcher's settings |

## Keeping a tuned recipe

Add `<name>=<recipe>` under `[DXController.HapticRecipes]` in the main ini, or under `[DXController.HDRecipes]` for an HD recipe. The launcher logs and ignores a line it can't read.
