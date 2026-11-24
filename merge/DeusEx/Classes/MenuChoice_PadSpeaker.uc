//=============================================================================
// MenuChoice_PadSpeaker - Controller merge: whether the sounds of the item in
// the player's hand play on the DualSense's own speaker when it has one
// (PadSound). Off keeps every sound on the TV.
//=============================================================================

class MenuChoice_PadSpeaker extends MenuChoice_OnOff;

function LoadSetting()
{
	if (class'PadSound'.default.bPadSpeakerOff)
		SetValue(0);
	else
		SetValue(1);
}

function SaveSetting()
{
	class'PadSound'.default.bPadSpeakerOff = (GetValue() == 0);
	class'PadSound'.static.StaticSaveConfig();
}

function ResetToDefault()
{
	SetValue(defaultValue);
}

defaultproperties
{
     defaultValue=1
     defaultInfoWidth=83
     HelpText="Plays the sounds of the item in your hand, such as reloads and the lockpick, on the controller's speaker when a DualSense is connected by cable. Off plays them on your speakers."
     actionText="|&Controller Speaker"
}
