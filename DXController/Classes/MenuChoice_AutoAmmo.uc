//=============================================================================
// MenuChoice_AutoAmmo -- Off/On for HUDObjectBelt.bAutoAmmoPickup: ammo
// you walk over is picked up without interacting. Off by default, since
// it changes play. The belt reads the setting each tick, so it applies at
// once.
//=============================================================================
class MenuChoice_AutoAmmo extends MenuUIChoiceEnum;

function LoadSetting()
{
    if (Class'DeusEx.HUDObjectBelt'.Default.bAutoAmmoPickup)
        SetValue(1);
    else
        SetValue(0);
}

// Live-apply: nothing to batch save.
function SaveSetting()
{
}

function ApplyAndSave(int newIdx)
{
    Class'DeusEx.HUDObjectBelt'.Default.bAutoAmmoPickup = (newIdx != 0);
    Class'DeusEx.HUDObjectBelt'.static.StaticSaveConfig();
    SetValue(newIdx);
}

function CycleNextValue()
{
    if (Class'DeusEx.HUDObjectBelt'.Default.bAutoAmmoPickup)
        ApplyAndSave(0);
    else
        ApplyAndSave(1);
    PlaySound(Sound'Menu_Press', 0.25);
}

// Two-state toggle: previous == next.
function CyclePreviousValue()
{
    CycleNextValue();
}

defaultproperties
{
    enumText(0)="Off"
    enumText(1)="On"
    actionText="Auto ammo pickup"
    helpText="Picks up ammo you walk over without interacting with it."
}
