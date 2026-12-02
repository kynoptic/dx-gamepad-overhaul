//=============================================================================
// PadPrompts - controller button prompts for the stock HUD and menus.
//
// DXController depends on DeusEx, so DeusEx code cannot name its classes or
// textures at compile time. This class reaches them at runtime instead:
// [DXController.ControllerGlyphs] through "get", the launcher's
// GamepadGetInfo exec, and the glyph textures through DynamicLoadObject.
//
// Refresh() caches the answers in class defaults. Call it from a Tick or an
// init path, never from DrawWindow, the way DXController keeps its launcher
// queries out of draw calls. Without DXController's launcher no pad is ever
// reported, so every prompt here stays off and the stock text shows.
//=============================================================================
class PadPrompts extends Object
	abstract;

const BELT_SLOTS = 10;
const PAD_KEYS   = 26;

var transient bool    bPadPresent;        // the launcher reports a connected pad
var transient bool    bPadIsPlayStation;  // the last connected pad was a PlayStation pad
var transient bool    bPlayStation;       // name and draw PlayStation buttons
var transient bool    bTint;              // tint PlayStation glyphs like text
var transient bool    bHUDPrompts;        // the player allows HUD and training prompts
var transient float   lastRefresh;
var transient Texture beltGlyphs[10];     // D-pad glyph bound to each belt slot
var transient Texture interactGlyph;      // the interact button (Square or X)
var transient bool    bPadInUse;          // the last input in play was the pad (ControllerConsole)
var transient Texture throwGlyph;         // R3, on the pad row's one-shot cell
var transient Texture healGlyph;          // Triangle, on the pad row's consumable cell
var transient Texture gearGlyph;          // L3, on the pad row's toggle cell

// Gamepad keys as the key-binding screen names them, with the button each
// one is on under DXController's default launcher map (SDL south = Joy1).
var string padKeys[26];
var localized string playStationNames[26];
var localized string xboxNames[26];

// ----------------------------------------------------------------------
// Refresh()
//
// Re-reads the glyph style, pad presence and D-pad belt bindings, at most
// once a second unless bForce is set.
// ----------------------------------------------------------------------

static function Refresh(PlayerPawn p, optional bool bForce)
{
	local float now;
	local string info, style;

	if ((p == None) || (p.Level == None))
		return;

	// Level.TimeSeconds restarts at each map load, so a clock behind the
	// last refresh also triggers one.
	now = p.Level.TimeSeconds;
	if (!bForce && (default.lastRefresh > 0.0) && (now >= default.lastRefresh) && (now - default.lastRefresh < 1.0))
		return;
	default.lastRefresh = now;

	// A pad that goes away keeps the last family, so the names and glyphs
	// don't flip while it sleeps (DXController's RefreshPadFamily rule).
	info = p.ConsoleCommand("GamepadGetInfo");
	default.bPadPresent = IsPadFamily(info);
	if (default.bPadPresent)
		default.bPadIsPlayStation = ((info == "PS5") || (info == "PS4") || (info == "PS3"));

	// The same rule as DXController's ControllerButtonHint: GlyphStyle
	// forces a set, and Auto follows the pad family.
	style = p.ConsoleCommand("get ControllerGlyphs GlyphStyle");
	if (style ~= "PlayStation")
		default.bPlayStation = True;
	else if (style ~= "Xbox")
		default.bPlayStation = False;
	else
		default.bPlayStation = default.bPadIsPlayStation;

	default.bTint = !(p.ConsoleCommand("get ControllerGlyphs bTintPlayStationGlyphs") ~= "False");
	default.bHUDPrompts = !(p.ConsoleCommand("get ControllerGlyphs bHUDPrompts") ~= "False");

	RefreshBelt(p);

	// DXController's ControllerConsole sends Joy3 (Square or X) to
	// DeusExPlayer.InteractOrReload in play
	if (default.bPadPresent)
		default.interactGlyph = LoadGlyph("x");
	else
		default.interactGlyph = None;
}

// ----------------------------------------------------------------------
// IsPadFamily()
//
// True for a family name CGamepad::GetInfo reports for a connected pad.
// "None" means no pad, and anything else (an empty string, or the engine's
// unrecognized-command reply when DXController's launcher isn't running)
// counts as no pad too.
// ----------------------------------------------------------------------

static function bool IsPadFamily(string info)
{
	switch (info)
	{
		case "Xbox360":
		case "XboxOne":
		case "PS3":
		case "PS4":
		case "PS5":
		case "SwitchPro":
		case "JoyconLeft":
		case "JoyconRight":
		case "JoyconPair":
		case "GameCube":
		case "Standard":
		case "Unknown":
			return True;
	}
	return False;
}

// ----------------------------------------------------------------------
// RefreshBelt()
//
// Maps each belt slot to the D-pad direction bound to "ActivateBelt <slot>",
// so a rebound D-pad still shows the right glyph.
// ----------------------------------------------------------------------

static function RefreshBelt(PlayerPawn p)
{
	local int i;

	for (i = 0; i < BELT_SLOTS; i++)
		default.beltGlyphs[i] = None;
	default.throwGlyph = None;
	default.healGlyph = None;
	default.gearGlyph = None;

	if (!default.bPadPresent)
		return;

	// the pad row's one-shot, consumable and toggle cells
	// (HUDObjectBelt.throwCell, healCell, gearCell) are R3's, Triangle's
	// and L3's
	default.throwGlyph = LoadGlyph("rs");
	default.healGlyph = LoadGlyph("y");
	default.gearGlyph = LoadGlyph("ls");
	MapBeltKey(p, "JoyPovUp",    "dpad_up");
	MapBeltKey(p, "JoyPovDown",  "dpad_down");
	MapBeltKey(p, "JoyPovLeft",  "dpad_left");
	MapBeltKey(p, "JoyPovRight", "dpad_right");
}

static function MapBeltKey(PlayerPawn p, string keyName, string glyphId)
{
	local string binding;
	local int slot;

	binding = p.ConsoleCommand("KEYBINDING " $ keyName);
	if (!(Left(binding, 13) ~= "ActivateBelt "))
		return;

	slot = Int(Mid(binding, 13));
	if ((slot >= 0) && (slot < BELT_SLOTS))
		default.beltGlyphs[slot] = LoadGlyph(glyphId);
}

// ----------------------------------------------------------------------
// LoadGlyph()
//
// A DXController button texture by its logical id ("dpad_up", ...), from
// the PlayStation or Xbox set. The textures sit in groups, so the path
// names the group.
// ----------------------------------------------------------------------

static function Texture LoadGlyph(string id)
{
	if (default.bPlayStation)
		return Texture(DynamicLoadObject("DXController.PS5.ps5_" $ id, class'Texture'));
	return Texture(DynamicLoadObject("DXController.XboxSeries." $ id, class'Texture'));
}

// ----------------------------------------------------------------------
// Active()
//
// True while prompts should name gamepad buttons: the player hasn't turned
// HUD prompts off, a pad is connected and DXController's root window is in
// gamepad mode. That mode starts on and switches off only when the mouse
// moves in a menu, so it doesn't track keyboard and mouse use during
// gameplay; the HUD prompts setting is the player's override.
// ----------------------------------------------------------------------

static function bool Active(Window w)
{
	local DeusExRootWindow root;

	if ((w == None) || !default.bHUDPrompts || !default.bPadPresent)
		return False;

	root = DeusExRootWindow(w.GetRootWindow());
	return (root != None) && root.IsGamepadCursorMode();
}

// ----------------------------------------------------------------------
// GlyphColor()
//
// The tile color for a glyph drawn beside text in textColor: the text color
// for the white PlayStation masters (when tinting is on), white otherwise.
// ----------------------------------------------------------------------

static function Color GlyphColor(Color textColor)
{
	local Color white;

	if (default.bPlayStation && default.bTint)
		return textColor;

	white.R = 255;
	white.G = 255;
	white.B = 255;
	white.A = 255;
	return white;
}

// ----------------------------------------------------------------------
// KeyLabel()
//
// The button name for a gamepad key name ("Joy1" -> "Cross"), or "" when
// keyName isn't a gamepad key.
// ----------------------------------------------------------------------

static function string KeyLabel(string keyName)
{
	local int i;

	for (i = 0; i < PAD_KEYS; i++)
	{
		if (default.padKeys[i] ~= keyName)
		{
			if (default.bPlayStation)
				return default.playStationNames[i];
			return default.xboxNames[i];
		}
	}
	return "";
}

// ----------------------------------------------------------------------
// KeyFromLabel()
//
// The inverse of KeyLabel, for either button set, so a label shown before
// the style changed still resolves. Returns "" for any other label.
// ----------------------------------------------------------------------

static function string KeyFromLabel(string label)
{
	local int i;

	for (i = 0; i < PAD_KEYS; i++)
	{
		if ((label == default.playStationNames[i]) || (label == default.xboxNames[i]))
			return default.padKeys[i];
	}
	return "";
}

// ----------------------------------------------------------------------
// TrainingText()
//
// Rewrites the training mission's keyboard and mouse instructions for the
// pad while Active(). Each match is a phrase from DeusExConText's training
// lines, identical in the GOTY and Confix (a conversation-fix mod) packages. The voiced lines still
// say the keys.
// ----------------------------------------------------------------------

static function string TrainingText(Window w, string s)
{
	local string useBtn, fireBtn, scopeBtn, menuBtn, augBtn;

	if (!Active(w))
		return s;

	// Default bindings: use is Joy3, the persona menu Joy7; fire, scope and
	// the augmentation wheel are DXController's own trigger and bumper
	// handling.
	useBtn   = KeyLabel("Joy3");
	menuBtn  = KeyLabel("Joy7");
	fireBtn  = KeyLabel("JoyR");
	scopeBtn = KeyLabel("JoyZ");
	if (default.bPlayStation)
		augBtn = "L1";
	else
		augBtn = "LB";

	s = ReplaceText(s, "by clicking the right mouse button.  The right button uses",
	                   "by pressing" @ useBtn $ ".  " $ useBtn @ "uses");
	s = ReplaceText(s, "then click the right mouse button.", "then press" @ useBtn $ ".");
	s = ReplaceText(s, "Right-click on the datacube", "Press" @ useBtn @ "on the datacube");
	s = ReplaceText(s, "with the right mouse button,", "with" @ useBtn $ ",");
	s = ReplaceText(s, "by right clicking.  A second right click",
	                   "by pressing" @ useBtn $ ".  A second press");
	s = ReplaceText(s, "and pressing the left mouse button.", "and pressing" @ fireBtn $ ".");
	s = ReplaceText(s, "by pressing the left bracket key " $ Chr(34) $ "[" $ Chr(34) $ " to turn",
	                   "by pressing" @ scopeBtn @ "to turn");
	s = ReplaceText(s, "Press F1 at any time", "Press" @ menuBtn @ "at any time");
	s = ReplaceText(s, "Press F2 to view your current goals", "Its Goals tab shows your current goals");
	s = ReplaceText(s, "Just press F12, by default.",
	                   "Just hold" @ augBtn @ "and select it on the augmentation wheel.");
	return s;
}

// ----------------------------------------------------------------------
// ReplaceText()
// ----------------------------------------------------------------------

static function string ReplaceText(string s, string from, string to)
{
	local int pos;
	local string result;

	pos = InStr(s, from);
	while (pos != -1)
	{
		result = result $ Left(s, pos) $ to;
		s = Mid(s, pos + Len(from));
		pos = InStr(s, from);
	}
	return result $ s;
}

// ----------------------------------------------------------------------
// ----------------------------------------------------------------------

defaultproperties
{
     padKeys(0)="Joy1"
     padKeys(1)="Joy2"
     padKeys(2)="Joy3"
     padKeys(3)="Joy4"
     padKeys(4)="Joy5"
     padKeys(5)="Joy6"
     padKeys(6)="Joy7"
     padKeys(7)="Joy8"
     padKeys(8)="Joy9"
     padKeys(9)="Joy10"
     padKeys(10)="Joy11"
     padKeys(11)="Joy12"
     padKeys(12)="Joy13"
     padKeys(13)="Joy14"
     padKeys(14)="Joy15"
     padKeys(15)="Joy16"
     padKeys(16)="JoyPovUp"
     padKeys(17)="JoyPovDown"
     padKeys(18)="JoyPovLeft"
     padKeys(19)="JoyPovRight"
     padKeys(20)="JoyX"
     padKeys(21)="JoyY"
     padKeys(22)="JoyZ"
     padKeys(23)="JoyR"
     padKeys(24)="JoyU"
     padKeys(25)="JoyV"
     playStationNames(0)="Cross"
     playStationNames(1)="Circle"
     playStationNames(2)="Square"
     playStationNames(3)="Triangle"
     playStationNames(4)="L1"
     playStationNames(5)="R1"
     playStationNames(6)="Create (Select)"
     playStationNames(7)="Options (Start)"
     playStationNames(8)="L3"
     playStationNames(9)="R3"
     playStationNames(10)="Right Paddle"
     playStationNames(11)="Left Paddle"
     playStationNames(12)="Right Paddle 2"
     playStationNames(13)="Left Paddle 2"
     playStationNames(14)="Mic"
     playStationNames(15)="Touchpad"
     playStationNames(16)="D-Pad Up"
     playStationNames(17)="D-Pad Down"
     playStationNames(18)="D-Pad Left"
     playStationNames(19)="D-Pad Right"
     playStationNames(20)="Left Stick X"
     playStationNames(21)="Left Stick Y"
     playStationNames(22)="L2"
     playStationNames(23)="R2"
     playStationNames(24)="Right Stick X"
     playStationNames(25)="Right Stick Y"
     xboxNames(0)="A Button"
     xboxNames(1)="B Button"
     xboxNames(2)="X Button"
     xboxNames(3)="Y Button"
     xboxNames(4)="LB"
     xboxNames(5)="RB"
     xboxNames(6)="View"
     xboxNames(7)="Menu"
     xboxNames(8)="LS Click"
     xboxNames(9)="RS Click"
     xboxNames(10)="Paddle P1"
     xboxNames(11)="Paddle P3"
     xboxNames(12)="Paddle P2"
     xboxNames(13)="Paddle P4"
     xboxNames(14)="Share"
     xboxNames(15)="Touchpad"
     xboxNames(16)="D-Pad Up"
     xboxNames(17)="D-Pad Down"
     xboxNames(18)="D-Pad Left"
     xboxNames(19)="D-Pad Right"
     xboxNames(20)="Left Stick X"
     xboxNames(21)="Left Stick Y"
     xboxNames(22)="LT"
     xboxNames(23)="RT"
     xboxNames(24)="Right Stick X"
     xboxNames(25)="Right Stick Y"
}
