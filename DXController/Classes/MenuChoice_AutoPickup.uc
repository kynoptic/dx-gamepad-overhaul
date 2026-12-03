//=============================================================================
// MenuChoice_AutoPickup -- Off/On for HUDObjectBelt.bAutoPickup: ammo,
// credits, nanokeys and top-ups of carried stacks you walk over are picked
// up without interacting (HUDObjectBelt.AutoPickup). Off by default, since
// it changes play. The belt reads the setting each tick, so it applies at
// once.
//=============================================================================
class MenuChoice_AutoPickup extends MenuUIChoiceEnum;

function LoadSetting()
{
    if (Class'DeusEx.HUDObjectBelt'.Default.bAutoPickup)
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
    Class'DeusEx.HUDObjectBelt'.Default.bAutoPickup = (newIdx != 0);
    Class'DeusEx.HUDObjectBelt'.static.StaticSaveConfig();
    SetValue(newIdx);
}

function CycleNextValue()
{
    if (Class'DeusEx.HUDObjectBelt'.Default.bAutoPickup)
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
    actionText="Auto pickup"
    helpText="Picks up ammo, credits, nanokeys and more of the medkits, cells, tools and food you carry as you walk over them."
}
