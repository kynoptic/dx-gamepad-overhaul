//=============================================================================
// MenuChoice_KnownCodes - Controller merge: whether a keypad enters a code,
// and a computer or ATM login fills in an account, that the player's notes
// already hold ([DeusEx.HUDObjectBelt] bKnownCodes, read by DeusExPlayer.KnowsCode).
//=============================================================================

class MenuChoice_KnownCodes extends MenuChoice_OnOff;

function LoadSetting()
{
	if (class'HUDObjectBelt'.default.bKnownCodes)
		SetValue(1);
	else
		SetValue(0);
}

function SaveSetting()
{
	class'HUDObjectBelt'.default.bKnownCodes = (GetValue() == 1);
	class'HUDObjectBelt'.static.StaticSaveConfig();
}

function ResetToDefault()
{
	SetValue(defaultValue);
}

defaultproperties
{
     defaultInfoWidth=88
     HelpText="A keypad enters its code by itself, and a computer or ATM login fills itself in, when the code or login is in your notes. Off leaves you to type them."
     actionText="|&Known Codes"
}
