//=============================================================================
// Haptics — config shell for the launcher's [DXController.Haptics].
//
// Controller merge: the launcher (CGamepad::LoadHaptics) owns this section
// and its defaults, and writes any missing key back on startup. This class
// names only the two keys the More Options page edits (MenuChoice_TriggerFeel);
// StaticSaveConfig writes those and leaves the section's other keys alone.
// No defaultproperties, as in ControllerSettings: the launcher's defaults
// are the only ones.
//=============================================================================
class Haptics extends Object
    config
    abstract;

var config bool  TriggerEffects;
var config float TriggerStrength;
