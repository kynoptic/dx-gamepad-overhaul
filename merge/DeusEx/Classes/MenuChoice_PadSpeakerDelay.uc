//=============================================================================
// MenuChoice_PadSpeakerDelay - Controller merge: how long the DualSense's own
// speaker holds each sound back (PadSound), 0 to 500 ms in 10 ms steps, so its
// sounds land with the TV's. Moving the slider plays a soft, low knock (the
// combat knife hitting something soft: a sharp start, 0.19 s, near 310 Hz) on the
// TV and on the controller at once: when the delay is right, they sound as one.
//=============================================================================

class MenuChoice_PadSpeakerDelay extends MenuUIChoiceSlider;

var float savedDelay;
var localized String msgMs;

function SetEnumerators()
{
	local int i;

	for (i = 0; i < numTicks; i++)
		SetEnumeration(i, string(i * 10) $ msgMs);
}

event bool ScalePositionChanged(Window scale, int newTickPosition, float newValue, bool bFinal)
{
	// Several of these arrive while the window is built, before LoadSetting().
	if (bInitializing)
		return False;
	class'PadSound'.default.PadSpeakerDelay = newValue;
	class'PadSound'.static.Calibrate(player, Sound'DeusExSounds.Weapons.CombatKnifeHitSoft');
	return False;
}

function LoadSetting()
{
	savedDelay = class'PadSound'.default.PadSpeakerDelay;
	SetValue(savedDelay);
}

function SaveSetting()
{
	class'PadSound'.default.PadSpeakerDelay = GetValue();
	class'PadSound'.static.StaticSaveConfig();
}

function CancelSetting()
{
	class'PadSound'.default.PadSpeakerDelay = savedDelay;
}

function ResetToDefault()
{
	SetValue(defaultValue);
	class'PadSound'.default.PadSpeakerDelay = defaultValue;
}

defaultproperties
{
     msgMs=" ms"
     numTicks=51
     endValue=500.000000
     defaultValue=60.000000
     HelpText="Holds the controller speaker's sounds and the footstep haptics back so they land with the TV's sound. Each move plays a knock on both: set it where they sound as one."
     actionText="Controller Speaker |&Delay"
}
