//=============================================================================
// MenuChoice_PadSpeakerVolume - Controller merge: the level of the sounds on
// the DualSense's own speaker (PadSound), on the same OFF..MAX scale as the
// game's other volumes. Moving the slider plays the menu's test sound on the
// controller at the new level.
//=============================================================================

class MenuChoice_PadSpeakerVolume extends MenuChoice_Volume;

var float savedVolume;

event InitWindow()
{
	Super.InitWindow();
	btnSlider.winSlider.SetScaleSounds(None, None, None);
}

event bool ScalePositionChanged(Window scale, int newTickPosition, float newValue, bool bFinal)
{
	// Several of these arrive while the window is built, before LoadSetting().
	if (bInitializing)
		return False;
	class'PadSound'.default.PadSpeakerVolume = newValue;
	class'PadSound'.static.Play(player, sound'Menu_SoundTest');
	return False;
}

function LoadSetting()
{
	savedVolume = class'PadSound'.default.PadSpeakerVolume;
	SetValue(savedVolume);
}

function SaveSetting()
{
	class'PadSound'.default.PadSpeakerVolume = GetValue();
	class'PadSound'.static.StaticSaveConfig();
}

function CancelSetting()
{
	class'PadSound'.default.PadSpeakerVolume = savedVolume;
}

function ResetToDefault()
{
	SetValue(defaultValue);
	class'PadSound'.default.PadSpeakerVolume = defaultValue;
}

defaultproperties
{
     defaultValue=127.500000
     HelpText="Adjusts the volume of the sounds the controller's speaker plays."
     actionText="Controller Speaker |&Volume"
}
