//=============================================================================
// MenuChoice_HUDPrompts -- Auto/Off toggle for ControllerGlyphs.bHUDPrompts.
//
// Writes the class default and persists via StaticSaveConfig. DeusEx's
// PadPrompts reads it by name within a second, so the HUD and training
// text follow without a restart. Uses the default enum render path.
//=============================================================================
class MenuChoice_HUDPrompts extends MenuUIChoiceEnum;

const OFF  = 0;
const AUTO = 1;

function LoadSetting()
{
    if (Class'ControllerGlyphs'.Default.bHUDPrompts)
        SetValue(AUTO);
    else
        SetValue(OFF);
}

// Live-apply: nothing to batch save.
function SaveSetting()
{
}

function ApplyAndSave(int newIdx)
{
    if (newIdx != OFF)
        newIdx = AUTO;

    Class'ControllerGlyphs'.Default.bHUDPrompts = (newIdx == AUTO);
    Class'ControllerGlyphs'.static.StaticSaveConfig();

    SetValue(newIdx);
}

function CycleNextValue()
{
    if (Class'ControllerGlyphs'.Default.bHUDPrompts)
        ApplyAndSave(OFF);
    else
        ApplyAndSave(AUTO);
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
    enumText(1)="Auto"
    actionText="HUD prompts"
    helpText="Auto shows D-pad buttons on the belt, hides augmentation F-keys and names pad buttons in training messages while a pad is connected."
}
