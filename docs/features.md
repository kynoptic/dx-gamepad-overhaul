# Controls and settings

The pad layout, wheels, belt, inventory and button prompts Deus Ex Gamepad Overhaul adds on top of DXController, and the settings that control them. Rumble, trigger effects and the pad's speaker are on [the haptics page](haptics.md). DXController's own features and settings are in [DXController's README](dxcontroller.md).

Buttons are named as on a DualSense. On an Xbox pad, Cross is A, Circle is B, Square is X, Triangle is Y, L1 and R1 are LB and RB, L2 and R2 are LT and RT, L3 and R3 are the stick clicks, and Create and Options are View and Menu.

## Pad layout

The layout is fixed in code. The launcher rewrites its pad bindings in `User.ini` on every start, so an edit there doesn't last.

| Button (DualSense) | In play | Item wheel open (R1 held) |
| --- | --- | --- |
| Cross | Jump | Confirm |
| Circle | Crouch while held; a tap under 0.3 s keeps you crouched until the next Circle | Close without a change |
| Square | Interact with what you look at, or put down a carried body or crate; on a body or weapon with a hold, [hold to carry or swap](#interact-holds). With nothing to interact with: tap to reload (on release); hold past 0.3 s to pick the held gun's ammo ([ammo strip](#ammo-strip)) | Nothing (with `bStockWheel`, step the highlighted gun's ammo type) |
| Triangle | Tap (acts on release): heal with your picked consumable, else the smallest heal that has no ill effect. Hold past 0.3 s: pick the consumable a tap uses ([consumables](#consumables)) | Pin or unpin |
| R2 / L2 | Fire / scope or laser | Confirm / scope or laser |
| L1 | Augmentation wheel while held; Circle closes it without a change. Tap under 0.3 s with nothing pointed at: switch the augmentation you switched last | Nothing (with `bStockWheel`, flip weapons and items) |
| R1 | Press: open the [item wheel](#item-wheel). Tap under 0.3 s with nothing highlighted: previous weapon (on release) | Release: equip the highlighted entry, or close without a change when nothing is highlighted |
| L3 | Tap (acts on release): switch [L3's toggle](#l3-toggle) on or off, the flashlight unless you picked another. Hold past 0.3 s: pick it | Nothing |
| R3 | Tap (acts on release): draw your one-shot; again, the next kind; twice within 0.25 s, holster. Hold past 0.3 s: pick from all of them ([one-shots](#one-shots)). R2 throws it | Pin or unpin |
| D-pad | Tap (acts on release): belt slots 1-4 ([roles below](#belt-roles)); again, the role's next weapon; twice within 0.25 s, holster. Hold past 0.3 s: pick from the role's whole group | Nothing (with `bStockWheel`, step the highlighted gun's ammo type: right or down forward, up or left back); never a belt slot |
| Create / Options | Inventory and persona screens / main menu | Same |
| Touchpad press | Tap (acts on release): quick save. Hold past 0.3 s: quick load, through the game's confirmation | Nothing |

Walk and run follow the left stick: under 60% deflection you walk, above it you run (DXController's `GamepadWalkRunThreshold`). The pad has no lean; the keyboard's lean keys still work.

On the in-game pause menu, Triangle quick-saves and Square quick-loads, through the game's own load confirmation; each closes the menu first. The title screen and the settings menus don't offer them.

While a screen owns the foreground (a keypad, terminal or conversation), Cross, Circle, Square, Triangle and the stick clicks reach the screen unchanged, so Circle backs out and Triangle is the keypad's Bypass.

Compared with DXController, R1 and Triangle trade places only in play and on the item wheel. Screens and menus keep the stock buttons: Triangle is still the keypad's Bypass, the inventory's move mode and the pause menu's quick-save, and R1 still steps to the next tab.

### Interact prompt

While HUD prompts are on ([Button prompts](#button-prompts)), the target you look at shows the interact button and what it does, under its info box: Open or Close, Unlock with key, `Pick lock: needs 2, you have 4`, Bypass with the multitool counts, Enter code on a keypad (Enter known code with [Known codes](#known-codes) on and the code in your notes), Take, Search or Carry on a body, Talk, Read, Lift, or Use. A line that only says why a press does nothing useful (no tools, or "Holster to lift" with something in hand) has no button beside it.

## Curated belt

In single-player the game decides what is on the belt, and the number keys and the D-pad follow it. Slot 0 stays the nanokey ring's. An item you assign to the belt yourself is replaced by the next curation pass, so [pin the item](#pins) instead. `bStockWheel` in [the belt and wheel settings](#belt-and-wheel-settings) turns curation off.

### Belt roles

Slots 1–4 are the D-pad's, pressed without looking, so each holds a role and stays put. Each holds the weapon from its group you held last, else the best usable tap weapon, or stays empty; a gun with no usable ammo never takes a role. Between the four slots and R3, every usable weapon you carry has a place, so the item wheel holds no weapons.

Pressing a slot's direction while you hold one of its role's weapons draws the next of its tap weapons, in the order of the table below, and back round to the first; from a weapon only the hold reaches, it draws the first tap weapon. A role with one tap weapon does nothing more. The slot then keeps the weapon you cycled to. Only the D-pad cycles; the number keys draw the slot.

A D-pad tap acts when you let go, so a press can still become a hold. Two quick taps of the same direction, within 0.25 s, holster what's in your hand, so cycling two weapons ahead needs a short pause between taps.

Holding a direction past 0.3 s, on a role whose group has two or more weapons, opens a strip of the whole group above the belt, starting on the one you hold. Every strip looks like a second belt row: the belt's frame and cells, each entry's belt label and count, the darker fill on what's in your hand and the belt's white selection border on the highlighted entry. The right stick steps along it while the view holds still, letting go of the D-pad draws the highlighted weapon, and Circle closes the strip without a change. The highlighted weapon's name shows above the strip.

While you play on the pad, the HUD belt shows only slots 1–4 and, after them, the one-shot R3 uses, marked with R3, the item a Triangle tap uses, marked with Triangle, and L3's toggle, marked with L3. Slots 5–9 and the nanokey ring stay in the inventory screen, and the full row returns as soon as you press a key, click or move the mouse.

| Slot | D-pad | Role | Holds, and taps cycle | The hold's strip adds |
| --- | --- | --- | --- | --- |
| 1 | up | melee | the melee weapon you held last; else Dragon's Tooth, crowbar, sword, combat knife | the crowbar while a Dragon's Tooth supersedes it |
| 2 | left | sidearm | the pistol you held last, so a chosen silenced pistol sticks; else the one that hits harder per shot, the 10mm pistol over the stealth pistol | nothing |
| 3 | right | non-lethal | the non-lethal weapon you held last; else the mini-crossbow while you carry tranquilizer darts, loading them when the slot draws it; else a riot prod with charge, else baton, else pepper spray | the mini-crossbow with any darts, and the baton while a charged riot prod supersedes it |
| 4 | down | long gun | the weapon from its group you held last, else sniper rifle, assault shotgun, sawed-off shotgun, assault rifle | GEP gun, LAW, plasma rifle, flamethrower, and any weapon from another mod |

### Other weapons

Slots 5–9, which the keyboard's number keys and the inventory screen reach, hold the other weapons in this order:

| Order | Weapons |
| --- | --- |
| Melee | Dragon's Tooth, crowbar, sword, combat knife |
| Pistols | stealth pistol, pistol, PS20 |
| Crossbow | mini-crossbow |
| Non-lethal | riot prod, baton, pepper spray |
| Long guns | sniper rifle, assault shotgun, sawed-off shotgun, assault rifle |
| Heavy | GEP gun, LAW, plasma rifle, flamethrower |
| Other | any other weapon |
| Grenades | LAM, gas, EMP, scramble, then throwing knives |

- **Empty guns stay off.** A gun is empty when it has no rounds of any ammo type it takes, counting the loaded clip, and it returns when you pick up ammo it takes. Melee weapons, grenades and other weapons that don't reload are never empty.
- **Superseded weapons stay off.** The crowbar while you carry a Dragon's Tooth, and the baton while you carry a riot prod with charge. A weapon with any mod applied is never superseded. Both pistols stay, since the 10mm pistol hits harder than the stealth pistol.
- **Pins override hiding.** A pinned item always shows, even when it is empty, superseded, one of Triangle's consumables or food while you're healthy.
- **More than five other weapons:** pinned ones keep their place, then the order above decides which make slots 5–9.

### One-shots

R3 holds the one-shots: the grenades, throwing knives and the PS20, which fires once and is gone. A tap of R3 draws one, as a D-pad tap draws a role's weapon, and R2 then throws or fires it; R3 never throws by itself. It draws the one-shot you picked or held last while you still carry it, else the first you carry of LAM, gas grenade, EMP grenade, scramble grenade, throwing knives and PS20. Tapping again while you hold one draws the next kind, two quick taps within 0.25 s holster it, and with nothing to throw R3 says so in the message log. To go back to another weapon, press its D-pad direction.

Holding R3 past 0.3 s, with two or more kinds of one-shot, opens a strip of them above the belt, as a D-pad hold does for a role. The left stick steps along it, since your right thumb is on R3, and you stand still while it's open; letting go of R3 draws the highlighted one, which R3 draws from then on, and Circle closes the strip without a change.

### Consumables

A tap of Triangle, while you're hurt, heals with the smallest heal that has no ill effect: a candy bar or soda can (+2), then soy food (+5), then a medkit on the most damaged body part. Wine and liquor heal too but make you drunk, so a tap never uses them. With nothing to heal with, or no damage, it says so in the message log.

Holding Triangle past 0.3 s, with two or more kinds of consumable, opens a strip above the belt of medkits, bioelectric cells, and food and drink, alcohol included. The left stick steps along it, since your right thumb is on Triangle, and you stand still while it's open; letting go of Triangle makes the highlighted one what a tap uses from then on, without using it, and Circle closes the strip without a change. A tap uses your pick while you carry it, a bioelectric cell while your bioenergy is below full and anything else while you're hurt; with none left, the tap goes back to the smallest heal with no ill effect. The pad belt's Triangle cell shows what a tap will use. Cigarettes and drugs stay in the inventory screen.

### Interact holds

Two targets act on a Square release, so a hold past 0.3 s can do something else, and the prompt under them says so:

- **A body with items on it** shows "Search, hold to carry". A tap searches it. A hold drops everything on it to the floor around it, holsters what's in your hand and lifts the body, since the game loses whatever a lifted body still holds.
- **A weapon you have no room for** shows "Take, hold to swap", while you hold a weapon. A tap tries to take it, as before. A hold drops the weapon in your hand in front of you and takes the new one; if the new one still doesn't fit, you take the old one back.

### Ammo strip

Holding Square past 0.3 s, with nothing to interact with and a gun in hand that has two or more ammo types with rounds, opens a strip of them above the belt, starting on the loaded type, with the rounds of the highlighted type beside its name. The left stick steps along it, and you stand still while it's open. Letting go loads the highlighted type, and Circle closes the strip without a change.

### L3 toggle

A tap of L3 switches its toggle on or off: the flashlight (Light augmentation) until you pick another. Holding L3 past 0.3 s opens a strip of the augmentations you can switch, in hotkey order, then your charged gear: thermoptic camo, tech goggles, ballistic armor, rebreather and hazmat suit. Letting go makes the highlighted one L3's toggle, without switching it, and Circle closes the strip without a change. Single-use gear can't be switched off once on, as in the inventory screen. The pad belt shows the toggle after the Triangle cell, dimmed while it's off.

An L1 tap, released within 0.3 s with nothing pointed at, switches the augmentation you switched last on the pad, from L3 or the augmentation wheel.

## Item wheel

Pressing R1 opens the item wheel at once, and it stays open while you hold R1: the right stick points, and letting go of R1 uses or equips the highlighted item. The D-pad and R3 reach every weapon, so the wheel holds items only. With `bStockWheel=True`, which turns belt curation off, the wheel opens on a weapon page of belt slots 0–9 instead, L1 flips between it and the items, and the page has Holster in slot 0 and [ammo choice](#ammo-on-the-wheel). Cross or R2 confirms it too without waiting for the release, and Circle closes the wheel without a change.

- **The highlight stays.** The wheel keeps the last entry you pointed at after the stick returns to centre, so letting go of a recentred stick still equips it. A release with nothing highlighted, because you never pointed at an entry on this page, closes the wheel without a change.
- **R2 never fires from the wheel.** R2 held for fire when the wheel opens stops firing and has to be released before it can confirm, and an R2 confirm never fires.
- **A tap draws the previous weapon.** An R1 tap shorter than 0.3 seconds with nothing highlighted draws the weapon you held before, on release. The wheel still flashes up, and the game slows, for the length of the tap.
- **Holster** with a quick double-tap of a D-pad direction. Confirming an empty slot changes nothing.
- **Time slows.** While any wheel is open, game time runs at a quarter of normal speed.

### Ammo on the wheel

On the weapon page that `bStockWheel=True` brings back, Square or D-pad right or down steps the highlighted gun to its next ammo type you carry rounds for, and D-pad up or left to the previous one, any type including explosives, shown in the accent colour under its icon; confirming that gun draws it with that type loaded. The D-pad steps ammo with the right thumb still pointing, and never draws a belt slot while the wheel is open. With the curated belt, hold Square with a gun in hand to step its ammo instead. Every gun on the weapon page shows its loaded type and count under its icon.

### Pins

Clicking the right stick, or pressing Triangle, while the wheel is open pins or unpins the highlighted item's type. A pinned item always makes the cut while it is usable, and it shows a pushpin on its icon in the wheel and `PINNED` in the centre readout. Pins are saved at once and apply to every save.

### Items

The wheel lists, in order: charged items (rebreather, ballistic armor, thermoptic camo, tech goggles, hazmat suit), binoculars, flares and fire extinguishers.

- **Medkits, bioelectric cells, and food and drink don't appear** unless you pin them: Triangle uses them, and holding Triangle picks one ([consumables](#consumables)). With `bStockWheel=True` the items page lists medkits and cells first, and food and drink only while a body part is below full health and you carry no medkit.
- **Lockpicks and multitools don't appear:** with [contextual tools](#contextual-tools) on, interacting with a lock or device draws them; with it off, equip them from the inventory screen. A keypad offers Bypass on its own screen whenever you carry a multitool.
- **Keys, upgrade canisters, weapon mods, cigarettes and drugs never appear.**
- **Confirming** cells, charged gear, food, drink or flares uses them where they are, as the inventory screen's Use does, and leaves your weapon in hand. Binoculars go in hand.
- **A medkit quick-heals:** it uses one medkit on the most damaged body part, with ties going to the head, then torso, legs and arms.

### Augmentation wheel

The augmentation wheel (hold L1) shows only installed augmentations you can switch, packed in hotkey order and labelled with their F-keys. Releasing L1 on one toggles it; Circle closes it without a change.

## Where the settings live

The overhaul runs beside the Community Update under its own launcher, `Deus Ex Gamepad Overhaul.exe`, which names its ini and log after itself. The ini files are in `Documents\Deus Ex\System\`. Edit them with the game closed.

| File | Holds |
| --- | --- |
| `Deus Ex Gamepad Overhaul.ini` (the main ini, named after the launcher) | `[DeusEx.HUDObjectBelt]`, the stick settings, and the launcher's `[DXController.Haptics]` |
| `DeusEx.ini` | `[DXController.ControllerGlyphs]` |
| `User.ini`, shared with the Community Update's launcher | The pad-speaker switch, volume and delay |

`ControllerSettings` stores the stick settings in the main ini, where the launcher reads them. Only game code reads the glyph section, so it stays in `DeusEx.ini`.

## Belt and wheel settings

The settings live in `[DeusEx.HUDObjectBelt]` in the main ini (`Deus Ex Gamepad Overhaul.ini`):

| Key | Default | Effect |
| --- | --- | --- |
| `bStockWheel` | `False` | `True` turns belt curation off. Pickups are then placed by `bStockBeltPlacement`, and the item wheel opens on a weapon page again, with L1 flipping to the items. |
| `bStockBeltPlacement` | `False` | Only with `bStockWheel=True`. `False` places each pickup in a category slot: weapons in the first empty of 1–4, grenades in 5 or 6, the lockpick in 7, the multitool in 8, the medkit in 9, then the first empty of 5–9 for each, and other items only in 5–9. `True` restores the stock first-empty-slot placement. |
| `bKeepEmptyWeapons` | `False` | With `bStockWheel=True`, `False` dims an empty gun on the belt and makes next/previous belt item skip it. `True` restores stock. |
| `bSwitchOnEmpty` | `False` | `True` draws another weapon when the gun in hand runs dry (its loaded type is out and no matching type is left), once the last shot or dry reload finishes: the weapon you held before if it can fire, else the best pistol, long gun, then melee weapon. It never draws heavy weapons, grenades or throwing knives, and keeps the dry gun when nothing qualifies. Drawing a dry gun yourself doesn't trigger it. |
| `bContextualTools` | `True` | `True` makes the interact button help with locks and devices; see [Contextual tools](#contextual-tools). Settings → Game Options → Contextual Tools switches it. |
| `bKnownCodes` | `False` | `True` enters a keypad code and fills in a computer or ATM login that your notes hold; see [Known codes](#known-codes). Settings → Game Options → Known Codes switches it. |
| `WheelTimeScale` | `0` | Game speed while a wheel is open. `0` means `0.25`; `1` turns the slowdown off. |
| `AimSlowScale` | `0` | How fast the right stick turns while a ranged weapon's line of fire rests on a living hostile, as a fraction of normal. `0` means `0.6`; `1` turns the slowdown off. It only slows the stick and never pulls toward a target; the mouse is never slowed. |
| `bNoPickupRepack` | `False` | `False` repacks the inventory grid when a pickup doesn't fit, takes the item if that made room, and puts every item back where it was if it didn't. `True` restores stock, which refuses the pickup. |
| `bNoHapticSteps` | `False` | `True` turns the footstep cue off. Every other haptic setting belongs to the launcher; see [the haptics page's launcher settings](haptics.md#launcher-settings). |
| `bHapticDetect` | `False` | `True` adds a pulse that quickens while a security camera that has seen you counts down to its alarm. Off by default because the stock game gives no such warning. |
| `PinnedItems[0]`–`[15]` | empty | Pinned item types by class name, such as `DeusEx.WeaponGEPGun`. Pinning on the wheel writes them. |

### Contextual tools

With Contextual Tools on (Settings → Game Options, or `bContextualTools`, on by default):

- **A door or container whose key is on your nanokey ring** unlocks and opens.
- **A pickable lock or a hackable device:** the first press draws a lockpick or multitool and says how many it needs and how many you have; a second press on the same target, with the tool in hand, uses them. Firing with the tool in hand also uses it, as stock.
- **Your weapon comes back.** The weapon you held goes back in your hand once the lock opens or the device is hacked, the tools run out, or you look away for a second; drawing something else cancels that.
- **Keypads** still open for typing, as they do with the setting off: with Known Codes on, a code from your notes is entered for you ([Known codes](#known-codes)), and while you carry a multitool, Triangle offers Bypass, says how many multitools the keypad takes and how many you have, then closes the screen and hacks it.

## Ammo switching

When the loaded ammo type runs out and you carry rounds of a type that behaves the same way, the weapon loads that type and reloads, with the game's "now loaded" message. It happens at the end of a magazine and on a dry trigger pull, with auto-reload on (`bAutoReload`, the stock default), and skips empty types without a message.

| Weapon | Switches automatically | Never switches automatically |
| --- | --- | --- |
| Assault shotgun, sawed-off shotgun | shells and sabot, either way | |
| Assault rifle | | into 20mm HE |
| GEP gun | | between rockets and white phosphorus rockets |
| Mini-crossbow | | between tranquilizer and regular darts, or into flare darts |

Holding Square, or the keyboard's change-ammo key, still loads any type by hand. The stock game switched only away from a weapon's secondary types, and into any of them, explosives included.

## Known codes

Off by default: Settings → Game Options → Known Codes switches it (`bKnownCodes`). With it on, a keypad whose code appears in your notes, as a whole word, enters and checks it the moment it opens, through the same path a hacked keypad uses. A computer login fills in the first account whose user name and password both appear in your notes, and an ATM the first account whose number and PIN both do; you still press Login. Only your notes count: a datacube you read, a conversation that added a note, and an email or bulletin once you press Add to Log on it. A code you only saw or heard isn't known.

## Inventory arrange and rotation

On the inventory screen, Square repacks the grid. Items are laid out first-fit from the top-left, weapons before other items and larger items first within each group. If that order can't fit everything, a plain largest-first order is tried. If neither fits, every item stays where it was and a message appears when you leave the screen. Arrange keeps each weapon's rotation.

In move mode (Triangle), Square turns the held weapon a quarter turn when its footprint isn't square: the crowbar, sword, sawed-off shotgun, sniper rifle, LAW, Dragon's Tooth, GEP gun, flamethrower and plasma rifle. Circle restores both the original cell and the original orientation. The rotation survives saves and level changes.

## More options

Settings → Controller → More Options (the bottom-bar button) holds two settings, each applied at once:

| Row | Values | Default | Effect |
| --- | --- | --- | --- |
| Trigger effects | Off, 25%, 50%, 75%, 100% | 100% | How hard a DualSense's triggers resist and kick; Off leaves them free. It writes `TriggerEffects` and `TriggerStrength` on [the haptics page's launcher settings](haptics.md#launcher-settings). |
| Auto pickup | Off, On | Off | Picks up, without pressing Square, what's within reach: ammo, credits, nanokeys, and more of the medkits, bioelectric cells, lockpicks, multitools and food and drink you already carry. It skips anything you couldn't take all of, the first copy of any other item or weapon, since choosing what to carry is part of the game, and anything someone owns, since taking that is stealing. Datacubes, books and newspapers stay manual. It writes `bAutoPickup` in `[DeusEx.HUDObjectBelt]`. |

## Button prompts

Button prompts follow `[DXController.ControllerGlyphs]` in `DeusEx.ini`. In game, Settings → Controller → Button Prompts (the bottom-bar button) edits all three keys and applies them immediately. All three are optional:

| Key | Values | Default | Effect |
| --- | --- | --- | --- |
| `GlyphStyle` | `Auto`, `PlayStation`, `Xbox` | `Auto` | `Auto` uses PlayStation glyphs and names when the launcher reports a PS3, PS4 or PS5 pad, and Xbox for any other pad. It keeps the last answer while no pad is connected. |
| `bTintPlayStationGlyphs` | `True`, `False` | `True` | Tints the white PlayStation glyphs to the text beside them. The Xbox glyphs keep their own colours. |
| `bHUDPrompts` | `True`, `False` | `True` | `False` keeps the HUD's belt numbers and augmentation F-keys, and the training text, on their keyboard labels even with a pad connected. |

The key-binding screen names gamepad keys in the configured style whether or not a pad is connected, and DXController's menu hints use it whenever they draw. The HUD's belt glyphs and hidden augmentation F-keys, and the rewritten training text, in the InfoLink display and the Conversations log, appear only while `bHUDPrompts` is on, a pad is connected and DXController is in gamepad mode.

## Belt diagnostics

Type `WhyBelt` in the console to list every carried item with where it is and why: its belt slot or tools-page entry, the reason it's hidden (no ammo, superseded, on Triangle's strip, food while healthy), a full page, or that the wheels never offer its kind. The lines appear on screen and in the game log, `Documents\Deus Ex\System\Deus Ex Gamepad Overhaul.log`, tagged `WhyBelt`.
