//=============================================================================
// ControllerSettings — config shell for [DXController.ControllerSettings].
//
// Bare `config` puts the keys in the game's main ini, the file the
// launcher's GConfig reads; UE1's `var config` writes to
// [Package.ClassName] which here gives [DXController.ControllerSettings].
// The launcher reads from the same section, initializes any missing keys
// with its baked-in defaults, and writes them back on startup so the
// .ini is always complete by the time we read.
//
// Merge change: upstream says `config(DeusEx)`, which is the main ini only
// while the launcher is named DeusEx.exe. Renamed to Deus Ex Community
// Update.exe, its main ini is Deus Ex Community Update.ini, so the menu
// read and wrote a separate DeusEx.ini the launcher never sees.
//
// No defaultproperties — defaults are owned entirely by the launcher
// constructor (CGamepad::CGamepad in launcher/src/Gamepad.cpp). Mirroring
// them on the script side would be a divergence trap.
//=============================================================================
class ControllerSettings extends Object
    config
    abstract;

var config int    StickDeadzoneLeft, StickDeadzoneRight;
var config string StickCurveLeft, StickCurveRight;
var config float  StickCurvePowerLeft, StickCurvePowerRight;
var config float  StickCurveExpoLeft,  StickCurveExpoRight;
var config float  StickCurveSigmoidSteepnessLeft, StickCurveSigmoidSteepnessRight;
var config float  StickCurveSigmoidMidpointLeft,  StickCurveSigmoidMidpointRight;
var config float  StickCurveSigmoidStrengthLeft,  StickCurveSigmoidStrengthRight;
var config float  StickScaleRight;
var config bool   InvertLookY;
// Controller merge: gyro aiming while L2 is held, in axis units per rad/s
// (CGamepad::m_fGyroAim); 0 is off. MenuChoice_GyroAim writes its levels.
var config float  GyroAim;
