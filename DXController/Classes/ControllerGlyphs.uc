//=============================================================================
// ControllerGlyphs — config shell for [DXController.ControllerGlyphs].
//
// Picks the button-prompt glyph set ControllerButtonHint draws:
//   GlyphStyle=Auto         follow the active pad (PS3/PS4/PS5 -> PlayStation)
//   GlyphStyle=PlayStation  always PlayStation glyphs
//   GlyphStyle=Xbox         always Xbox glyphs
// bTintPlayStationGlyphs draws the white PlayStation glyphs in the hint
// label colour, the way Deus Ex tints its own HUD icons with SetTileColor.
// bHUDPrompts=False keeps DeusEx's HUD and training text on their keyboard
// labels even with a pad connected (DeusEx's PadPrompts reads it by name).
// Settings -> Controller -> Button Prompts edits all three.
//
// `config(DeusEx)` keeps the keys in DeusEx.ini, apart from the launcher-owned
// [DXController.ControllerSettings] in the main ini; this section is
// script-owned, so it
// carries its own defaultproperties.
//
// bPadIsPlayStation and LastProbeTime are runtime state, written to the
// class defaults by ControllerButtonHint.RefreshPadFamily so its static
// helpers can read them without an instance.
//=============================================================================
class ControllerGlyphs extends Object
    config(DeusEx)
    abstract;

var config string GlyphStyle;
var config bool   bTintPlayStationGlyphs;
var config bool   bHUDPrompts;

var transient bool  bPadIsPlayStation;
var transient float LastProbeTime;

defaultproperties
{
    GlyphStyle="Auto"
    bTintPlayStationGlyphs=True
    bHUDPrompts=True
}
