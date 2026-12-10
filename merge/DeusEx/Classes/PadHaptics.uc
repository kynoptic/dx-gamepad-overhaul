//=============================================================================
// PadHaptics - rumble and adaptive-trigger cues for the controller merge.
//
// The DXController launcher fork plays the effects; this class tells it
// when. It sends four console commands the fork adds: GamepadFeel starts a
// named recipe, GamepadTrigger sets a DualSense trigger effect,
// GamepadTriggerKick plays the kick after a shot, and
// "GamepadHaptics caps" answers whether the launcher has haptics at all.
// With the stock launcher that answer never comes, so nothing here sends
// anything and the game plays as before.
//
// Like PadPrompts, this keeps its state in class defaults, and never holds
// an Actor there: defaults outlive a map, and a stale Actor reference
// would not.
//
// Strength, an off switch and the recipes themselves are the launcher's
// ([DXController.Haptics] and [DXController.HapticRecipes] in the game
// ini). HUDObjectBelt.bNoHapticSteps and bHapticDetect are the two choices
// that belong to the game side.
//=============================================================================
class PadHaptics extends Object
	abstract;

var transient bool   bQueried;        // the launcher has been asked this session
var transient bool   bAvailable;      // it answered
var transient float  lastQuery;
var transient float  lastClock;       // Level.TimeSeconds last tick; a drop means a new map
var transient string trigRight;       // trigger effects last sent
var transient string trigLeft;
var transient float  shakeMuteUntil;  // a named cue already covers the view shake until then
var transient float  autoFireUntil;   // an automatic weapon fired this recently
var transient float  autoFireRate;    // its shots per second
var transient name   toolTarget;      // the lock or panel being worked, 'None' when idle
var transient float  toolStrength;    // its lock or hack strength last tick
var transient float  toolTickAt;      // earliest time of the next tick cue
var transient float  beatAt;          // next heartbeat
var transient float  breathAt;        // next low-air pulse
var transient float  detectAt;        // next camera pulse
var transient float  detectScanAt;    // next look at the cameras
var transient float  detectLevel;     // 0..1 how close the nearest camera is to its alarm; -1 none
var transient int    augCount;        // active augmentations last tick, -1 unknown
var transient bool   bFeetWet;
var transient bool   bWatching;       // ResetWatch has run; transient defaults start at zero

// ----------------------------------------------------------------------
// Ready()
//
// True once the launcher has said it plays haptics. Asks at most every
// five seconds until it does.
// ----------------------------------------------------------------------

static function bool Ready(PlayerPawn p)
{
	local float now;

	if ((p == None) || (p.Level == None) || (p.Level.NetMode != NM_Standalone))
		return False;
	if (default.bAvailable)
		return True;

	now = p.Level.TimeSeconds;
	if (default.bQueried && (now >= default.lastQuery) && (now - default.lastQuery < 5.0))
		return False;
	default.bQueried = True;
	default.lastQuery = now;
	default.bAvailable = (p.ConsoleCommand("GamepadHaptics caps") == "DXCHaptics1");
	return default.bAvailable;
}

// ----------------------------------------------------------------------
// Feel()
//
// Starts a recipe. strength runs 0..2 with 1 as the recipe's own level,
// and pan runs -1 (left grip) to +1 (right grip).
// ----------------------------------------------------------------------

static function Feel(PlayerPawn p, string recipe, float strength, optional float pan, optional float delayMs)
{
	if ((strength < 0.02) || !Ready(p))
		return;
	// delayMs holds the cue back so it lands with a sound the TV plays late.
	p.ConsoleCommand("GamepadFeel" @ recipe @ FClamp(strength, 0.0, 2.0) @ FClamp(pan, -1.0, 1.0)
		@ int(FClamp(delayMs, 0.0, 1000.0)));
}

// ----------------------------------------------------------------------
// SetTriggers()
//
// Sets both trigger effects, sending only what changed.
// ----------------------------------------------------------------------

static function SetTriggers(PlayerPawn p, string right, string left)
{
	if (!Ready(p))
		return;
	if (right != default.trigRight)
	{
		default.trigRight = right;
		p.ConsoleCommand("GamepadTrigger R" @ right);
	}
	if (left != default.trigLeft)
	{
		default.trigLeft = left;
		p.ConsoleCommand("GamepadTrigger L" @ left);
	}
}

// ----------------------------------------------------------------------
// Shot() / Swing() / DryFire() / MeleeHit()
//
// Called from DeusExWeapon as the player's weapon fires.
// ----------------------------------------------------------------------

static function Shot(DeusExWeapon w)
{
	local DeusExPlayer p;

	p = DeusExPlayer(w.Owner);
	if (p == None)
		return;

	// Fire() shakes the view next; the shot recipe is that shake's cue.
	default.shakeMuteUntil = p.Level.TimeSeconds + 0.15;
	if (w.bAutomatic && (w.ShotTime > 0.0))
	{
		default.autoFireUntil = p.Level.TimeSeconds + FMax(0.15, w.ShotTime * 2.5);
		default.autoFireRate = 1.0 / w.ShotTime;
	}
	Feel(p, ShotRecipe(w), FClamp(0.6 + w.recoilStrength, 0.5, 1.4));

	// The trigger kicks back after each shot, automatics included, so the
	// kicks keep step with the bullets at any frame rate. Sprays have no kick:
	// they buzz while they fire (UpdateTriggers).
	if ((TriggerKick(w) != "") && Ready(p))
		p.ConsoleCommand("GamepadTriggerKick R" @ TriggerKick(w));
}

// Called from DeusExWeapon.GenerateBullet for every bullet after the first,
// which Fire() reports: an automatic held down, and the flamethrower's stream.
static function Bullet(DeusExWeapon w)
{
	local DeusExPlayer p;

	p = DeusExPlayer(w.Owner);
	if (p == None)
		return;
	if (TriggerKick(w) != "")
		Shot(w);
	else if (w.bAutomatic && (w.ShotTime > 0.0))
		default.autoFireUntil = p.Level.TimeSeconds + FMax(0.15, w.ShotTime * 2.5);   // keeps a spray's buzz going
}

static function string ShotRecipe(DeusExWeapon w)
{
	if (w.IsA('WeaponProd'))
		return "shot_prod";
	if (w.IsA('WeaponFlamethrower') || w.IsA('WeaponPepperGun'))
		return "shot_flame";
	if (w.IsA('WeaponPlasmaRifle'))
		return "shot_plasma";
	if (w.IsA('WeaponGEPGun') || w.IsA('WeaponLAW') || (Ammo20mm(w.AmmoType) != None))
		return "shot_heavy";
	if (w.IsA('WeaponAssaultShotgun') || w.IsA('WeaponSawedOffShotgun'))
		return "shot_shotgun";
	if (w.IsA('WeaponRifle'))
	{
		if (w.bHasSilencer)
			return "shot_stealth";
		return "shot_sniper";
	}
	if (w.IsA('WeaponMiniCrossbow'))
		return "shot_dart";
	if (w.IsA('WeaponStealthPistol') || w.bHasSilencer)
		return "shot_stealth";
	if (w.IsA('WeaponAssaultGun'))
		return "shot_rifle";
	if (w.bInstantHit)
		return "shot_pistol";
	return "shot_throw";
}

static function Swing(DeusExWeapon w)
{
	local DeusExPlayer p;

	p = DeusExPlayer(w.Owner);
	if (p == None)
		return;
	// A hand-to-hand weapon with a projectile is thrown: grenades, knives.
	if (!w.bInstantHit && (w.ProjectileClass != None))
		Feel(p, "shot_throw", 1.0);
	else
		Feel(p, "melee_swing", 1.0);
}

static function DryFire(DeusExWeapon w)
{
	Feel(DeusExPlayer(w.Owner), "dry_fire", 1.0);
}

static function MeleeHit(DeusExWeapon w)
{
	local DeusExPlayer p;

	p = DeusExPlayer(w.Owner);
	if ((p == None) || !w.bHandToHand)
		return;
	default.shakeMuteUntil = p.Level.TimeSeconds + 0.15;
	Feel(p, "melee_hit", 1.0);
}

// ----------------------------------------------------------------------
// Hit()
//
// The player took damage. The cue names the kind of damage and leans
// toward the side it landed on.
// ----------------------------------------------------------------------

static function Hit(DeusExPlayer p, float damage, vector hitLocation, name damageType)
{
	local string recipe;
	local vector X, Y, Z;
	local float pan;
	local rotator facing;

	if (p == None)
		return;
	default.shakeMuteUntil = p.Level.TimeSeconds + 0.15;

	switch (damageType)
	{
		case 'Shot':
		case 'AutoShot':
		case 'Sabot':
			recipe = "hit_bullet";
			break;
		case 'Exploded':
			recipe = "hit_explosion";
			break;
		case 'Burned':
		case 'Flamed':
			recipe = "hit_burn";
			break;
		case 'EMP':
		case 'Shocked':
		case 'Stunned':
		case 'NanoVirus':
			recipe = "hit_shock";
			break;
		case 'Radiation':
		case 'PoisonGas':
		case 'TearGas':
		case 'HalonGas':
			recipe = "hit_gas";
			break;
		case 'Poison':
		case 'PoisonEffect':
			recipe = "hit_poison";
			break;
		case 'Drowned':
			recipe = "hit_drown";
			break;
		default:
			recipe = "hit_blunt";
			break;
	}

	// Which side of the body: the hit's offset along the player's right.
	facing.Yaw = p.Rotation.Yaw;
	GetAxes(facing, X, Y, Z);
	if (p.CollisionRadius > 0.0)
		pan = FClamp(((hitLocation - p.Location) dot Y) / p.CollisionRadius, -1.0, 1.0);

	Feel(p, recipe, FClamp(0.45 + damage / 40.0, 0.45, 1.5), pan);
}

// ----------------------------------------------------------------------
// Shake()
//
// A view shake nothing else explained: a scripted quake, a bite.
// ----------------------------------------------------------------------

static function Shake(DeusExPlayer p, float rollMag)
{
	if ((p == None) || (p.Level.TimeSeconds < default.shakeMuteUntil))
		return;
	default.shakeMuteUntil = p.Level.TimeSeconds + 0.15;
	Feel(p, "shake", FClamp(0.3 + rollMag / 1400.0, 0.3, 1.3));
}

// ----------------------------------------------------------------------
// Land() / Step()
// ----------------------------------------------------------------------

static function Land(DeusExPlayer p, float velocityZ)
{
	local float strength;

	strength = -velocityZ / 700.0;
	if (strength >= 0.25)
		Feel(p, "land", FMin(strength, 1.3));
}

static function Step(DeusExPlayer p, float loudness)
{
	local string recipe;
	local float s;

	if ((p == None) || class'HUDObjectBelt'.default.bNoHapticSteps)
		return;

	if (p.IsInState('PlayerSwimming') || (p.Physics == PHYS_Swimming) || p.FootRegion.Zone.bWaterZone)
		recipe = "step_water";
	else
	{
		switch (p.FloorMaterial)
		{
			case 'Textile':
			case 'Paper':
				recipe = "step_soft";
				break;
			case 'Foliage':
			case 'Earth':
				recipe = "step_earth";
				break;
			case 'Metal':
			case 'Ladder':
				recipe = "step_metal";
				break;
			case 'Ceramic':
			case 'Glass':
			case 'Tiles':
				recipe = "step_tile";
				break;
			case 'Wood':
				recipe = "step_wood";
				break;
			default:
				recipe = "step_stone";
				break;
		}
	}

	// loudness is the footstep's own volume, 0..1, so a slow or Run Silent
	// step is felt as quieter. Squared for more contrast. Transcended plays
	// no sound for a crouched step and returns before the call, so it has
	// no cue either (Human.PlayFootStep). A run is full loudness, so it
	// plays at 0.19, under half the step recipes' ref of 0.45: a footstep is
	// the quietest cue. Set by feel: 0.62 and then 0.31 were too prominent in
	// play, and at 0.11 carpet and stone were hard to tell apart.
	s = FClamp(loudness, 0.0, 1.0);
	// The step's sound reaches the TV late, by the Controller Speaker Delay the
	// player set, so the cue waits that long. Shots and hits answer the
	// trigger and the picture, and stay instant.
	Feel(p, recipe, 0.05 + 0.14 * s * s, 0.0, class'PadSound'.default.PadSpeakerDelay);
}

// ----------------------------------------------------------------------
// Tick()
//
// Called every frame from HUDObjectBelt. Sets the trigger effects for the
// weapon in hand and watches the states no single function reports:
// lockpick and multitool progress, low health, low air, augmentations,
// water, and (when bHapticDetect is on) a camera closing in.
// ----------------------------------------------------------------------

static function Tick(DeusExPlayer p, float deltaSeconds)
{
	local DeusExRootWindow root;
	local float now;

	if (!Ready(p))
		return;

	now = p.Level.TimeSeconds;
	if (!default.bWatching || (now < default.lastClock))
	{
		ResetWatch();
		class'PadSound'.static.StopLoop(p, 1);		// a tool's loop doesn't outlive its map
	}
	default.lastClock = now;

	// Menus, conversations, death, a pause: the pad goes still.
	root = DeusExRootWindow(p.rootWindow);
	if (((root != None) && (root.GetTopWindow() != None)) || p.IsInState('Conversation') ||
	    p.IsInState('Dying') || (p.Level.Pauser != ""))
	{
		SetTriggers(p, "off", "off");
		return;
	}

	UpdateTriggers(p, now);
	WatchTool(p, now);
	WatchBody(p, now);
	if (class'HUDObjectBelt'.default.bHapticDetect)
		WatchCameras(p, now);
}

static function ResetWatch()
{
	default.bWatching = True;
	default.shakeMuteUntil = 0.0;
	default.autoFireUntil = 0.0;
	default.toolTarget = 'None';
	default.toolTickAt = 0.0;
	default.beatAt = 0.0;
	default.breathAt = 0.0;
	default.detectAt = 0.0;
	default.detectScanAt = 0.0;
	default.detectLevel = -1.0;
	default.augCount = -1;
}

// ----------------------------------------------------------------------
// UpdateTriggers()
//
// R2 takes a resistance curve from the weapon in hand: a wall that rises
// and drops to free at the break, where the launcher moves the fire point.
// L2 gets a light ramp when the weapon has a scope or laser to toggle. A
// reloading gun goes limp; an empty one goes limp or keeps its pull,
// depending on its mechanism (EmptyClicks). The curves and kicks follow the
// RDR2 DualSense mod's weapon classes (THIRD-PARTY-NOTICES.md).
// ----------------------------------------------------------------------

static function UpdateTriggers(DeusExPlayer p, float now)
{
	local DeusExWeapon w;
	local string right, left;
	local int hz;

	right = "off";
	left = "off";
	w = DeusExWeapon(p.inHand);
	if ((w != None) && !p.bInHandTransition)
	{
		if (w.bHasScope || w.bHasLaser)
			left = "weapon 3 5 3";                       // short, light zone

		if (w.bAutomatic && (TriggerKick(w) == "") && (p.bFire != 0) && (now < default.autoFireUntil))
		{
			// A spray buzzes at its rate of fire while it fires; guns kick per bullet instead.
			hz = Clamp(int(default.autoFireRate + 0.5), 4, 40);
			right = "vibration 2 5" @ hz;
		}
		else if (w.IsInState('Reload') || (IsDry(w) && !EmptyClicks(w)))
			right = "off";
		else
			right = TriggerProfile(w);
	}
	SetTriggers(p, right, left);
}

static function bool IsDry(DeusExWeapon w)
{
	if (w.bHandToHand && (w.ReloadCount == 0))
		return False;
	if ((w.ReloadCount > 0) && (w.ClipCount >= w.ReloadCount))
		return True;
	return (w.AmmoType != None) && (w.AmmoType.AmmoAmount <= 0);
}

// A curve is ten resistance levels, trigger at rest to fully pulled; the RDR2
// class each one copies is named. A weapon effect (start zone, end zone,
// strength) was picked for those weapons by feel. The prod and flame weapons
// have no RDR2 counterpart, so theirs are this repo's picks.
static function string TriggerProfile(DeusExWeapon w)
{
	if (w.bHandToHand)
	{
		if (!w.bInstantHit && (w.ProjectileClass != None))
		{
			if (w.IsA('WeaponShuriken'))
				return "curve 0 0 1 2 2 0 0 0 0 0";      // throw_light
			return "curve 0 0 1 2 3 3 0 0 0 0";          // throw_explosive
		}
		return "off";                                    // melee: triggers stay free
	}
	if (w.IsA('WeaponProd'))
		return "feedback 3 4";
	if (w.IsA('WeaponFlamethrower') || w.IsA('WeaponPepperGun'))
		return "feedback 2 4";
	if (w.IsA('WeaponGEPGun') || w.IsA('WeaponLAW'))
		return "curve 0 0 1 2 4 6 0 0 0 0";              // mounted_cannon
	if (w.IsA('WeaponAssaultShotgun'))
		return "weapon 3 6 5";                           // early zone
	if (w.IsA('WeaponSawedOffShotgun'))
		return "weapon 3 6 5";                           // early zone
	if (w.IsA('WeaponRifle'))
		return "weapon 4 8 8";                           // the heaviest guns
	if (w.IsA('WeaponMiniCrossbow'))
		return "curve 0 0 1 2 7 0 0 0 0 0";              // rifle_single_shot
	if (w.IsA('WeaponPlasmaRifle'))
		return "curve 0 0 1 2 6 8 0 0 0 0";
	if (w.IsA('WeaponStealthPistol'))
		return "weapon 3 5 3";                           // short, light zone
	if (w.bAutomatic)
		return "curve 0 1 2 3 3 0 0 0 0 0";              // mounted_auto
	return "weapon 3 6 5";                               // early zone
}

// The kick after a shot: frequency in Hz, milliseconds per step, then the
// strength steps. Empty for weapons with no kick. Most weapons wear another
// weapon's original kick, picked by feel: the RDR2
// class each value came from is named.
static function string TriggerKick(DeusExWeapon w)
{
	if (w.bHandToHand || w.IsA('WeaponProd') || w.IsA('WeaponFlamethrower') || w.IsA('WeaponPepperGun'))
		return "";
	if (w.IsA('WeaponGEPGun') || w.IsA('WeaponLAW'))
		return "18 30 8 8 8 7 5 3 1";                    // mounted_cannon
	if (w.IsA('WeaponSawedOffShotgun'))
		return "28 20 8 7 5 2";                          // shotgun_semi
	if (w.IsA('WeaponRifle'))
		return "18 30 8 8 8 7 5 3 1";                    // mounted_cannon
	if (w.IsA('WeaponMiniCrossbow'))
		return "28 20 8 7 5 2";                          // shotgun_semi
	if (w.IsA('WeaponPlasmaRifle'))
		return "30 20 8 8 5 3 1";                        // rifle_bolt
	if (w.IsA('WeaponStealthPistol'))
		return "60 12 7 4 1";                            // pistol_semi
	if (w.IsA('WeaponAssaultShotgun'))
		return "28 22 8 8 6 3 1";                        // rifle_single_shot
	if (w.bAutomatic)
		return "7 20 6";                                 // mounted_auto: one short bump per bullet
	return "28 20 8 7 5 2";                              // shotgun_semi
}

// True when an empty gun keeps its pull and the hammer falls on nothing;
// false when it goes limp, like a self-loader with its slide locked back.
static function bool EmptyClicks(DeusExWeapon w)
{
	return w.IsA('WeaponRifle') || w.IsA('WeaponSawedOffShotgun') || w.IsA('WeaponGEPGun') ||
	       w.IsA('WeaponLAW') || w.IsA('WeaponMiniCrossbow') || w.IsA('WeaponPlasmaRifle');
}

// ----------------------------------------------------------------------
// WatchTool()
//
// A lockpick or multitool lowers its target's strength a hundredth at a
// time. Each drop is a tick, and reaching zero is the release.
// ----------------------------------------------------------------------

static function WatchTool(DeusExPlayer p, float now)
{
	local DeusExMover door;
	local HackableDevices device;
	local float strength;
	local name target;
	local bool bWorking, bLock;

	door = DeusExMover(p.FrobTarget);
	device = HackableDevices(p.FrobTarget);
	if ((door != None) && door.bPicking)
	{
		bWorking = True;
		bLock = True;
		strength = door.lockStrength;
		target = door.Name;
	}
	else if ((device != None) && device.bHacking)
	{
		bWorking = True;
		strength = device.hackStrength;
		target = device.Name;
	}
	else if ((door != None) && (door.Name == default.toolTarget))
	{
		bLock = True;
		strength = door.lockStrength;
		target = door.Name;
	}
	else if ((device != None) && (device.Name == default.toolTarget))
	{
		strength = device.hackStrength;
		target = device.Name;
	}

	if (target == 'None')
	{
		default.toolTarget = 'None';
		return;
	}

	if (target == default.toolTarget)
	{
		if ((strength <= 0.0) && (default.toolStrength > 0.0))
		{
			if (bLock)
				Feel(p, "pick_done", 1.0);
			else
				Feel(p, "hack_done", 1.0);
		}
		else if ((strength < default.toolStrength - 0.005) && (now >= default.toolTickAt))
		{
			default.toolTickAt = now + 0.09;
			if (bLock)
				Feel(p, "pick_tick", 1.0);
			else
				Feel(p, "hack_tick", 1.0);
		}
	}

	if (bWorking)
		default.toolTarget = target;
	else
		default.toolTarget = 'None';
	default.toolStrength = strength;
}

// ----------------------------------------------------------------------
// WatchBody()
// ----------------------------------------------------------------------

static function WatchBody(DeusExPlayer p, float now)
{
	local int active;
	local bool bWet;

	// A heartbeat under 30 health, quicker and harder as it drops.
	if ((p.Health > 0) && (p.Health <= 30))
	{
		if (now >= default.beatAt)
		{
			default.beatAt = now + 0.7 + p.Health / 60.0;
			Feel(p, "heartbeat", 0.6 + (30 - p.Health) / 60.0);
		}
	}

	// Air: swimTimer counts down from swimDuration while the head is under.
	if (p.HeadRegion.Zone.bWaterZone && (p.swimDuration > 0.0) && (p.swimTimer < p.swimDuration * 0.35))
	{
		if (now >= default.breathAt)
		{
			default.breathAt = now + 0.6 + 1.2 * (p.swimTimer / (p.swimDuration * 0.35));
			Feel(p, "breath", 1.0);
		}
	}

	bWet = p.FootRegion.Zone.bWaterZone;
	if (bWet && !default.bFeetWet)
		Feel(p, "water_enter", 1.0);
	default.bFeetWet = bWet;

	if (p.AugmentationSystem != None)
	{
		active = p.AugmentationSystem.NumAugsActive();
		if (default.augCount >= 0)
		{
			if (active > default.augCount)
				Feel(p, "aug_on", 1.0);
			else if (active < default.augCount)
				Feel(p, "aug_off", 1.0);
		}
		default.augCount = active;
	}
}

// ----------------------------------------------------------------------
// WatchCameras()
//
// Optional (HUDObjectBelt.bHapticDetect): a pulse that quickens while a
// security camera that has seen the player counts down to its alarm. The
// stock game gives no such warning, which is why this is off by default.
// ----------------------------------------------------------------------

static function WatchCameras(DeusExPlayer p, float now)
{
	local SecurityCamera cam;
	local float level;

	if (now >= default.detectScanAt)
	{
		default.detectScanAt = now + 0.25;
		default.detectLevel = -1.0;
		foreach p.AllActors(class'SecurityCamera', cam)
		{
			if (cam.bActive && cam.bPlayerSeen && !cam.bEventTriggered && (cam.triggerDelay > 0.0))
			{
				level = FClamp(cam.triggerTimer / cam.triggerDelay, 0.0, 1.0);
				if (level > default.detectLevel)
					default.detectLevel = level;
			}
		}
	}

	if ((default.detectLevel >= 0.0) && (now >= default.detectAt))
	{
		default.detectAt = now + 0.55 - 0.4 * default.detectLevel;
		Feel(p, "detect", 0.6 + 0.6 * default.detectLevel);
	}
}

defaultproperties
{
}
