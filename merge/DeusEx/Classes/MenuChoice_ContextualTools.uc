//=============================================================================
// MenuChoice_ContextualTools - Controller merge: whether the interact button
// uses the right key, lockpick or multitool on a locked door or container,
// a pickable lock or a hackable device ([DeusEx.HUDObjectBelt]
// bContextualTools, read by DeusExPlayer.TryContextualFrob and the
// interact prompt).
//=============================================================================

class MenuChoice_ContextualTools extends MenuChoice_OnOff;

function LoadSetting()
{
	if (class'HUDObjectBelt'.default.bContextualTools)
		SetValue(1);
	else
		SetValue(0);
}

function SaveSetting()
{
	class'HUDObjectBelt'.default.bContextualTools = (GetValue() == 1);
	class'HUDObjectBelt'.static.StaticSaveConfig();
}

function ResetToDefault()
{
	SetValue(defaultValue);
}

defaultproperties
{
     defaultValue=1
     defaultInfoWidth=88
     HelpText="Interacting with a locked door opens it with your key, or draws a lockpick or multitool and uses it on a second press. Off leaves locks and devices as the original game has them."
     actionText="|&Contextual Tools"
}
