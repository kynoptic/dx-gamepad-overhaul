//=============================================================================
// MenuChoice_GlyphTint -- On/Off toggle for ControllerGlyphs.bTintPlayStationGlyphs.
//
// Writes the class default and persists via StaticSaveConfig; the hint
// drawers read it on every draw, so the change applies immediately. Uses
// the default enum render path.
//=============================================================================
class MenuChoice_GlyphTint extends MenuUIChoiceEnum;

const OFF = 0;
const ON  = 1;

function LoadSetting()
{
    if (Class'ControllerGlyphs'.Default.bTintPlayStationGlyphs)
        SetValue(ON);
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
        newIdx = ON;

    Class'ControllerGlyphs'.Default.bTintPlayStationGlyphs = (newIdx == ON);
    Class'ControllerGlyphs'.static.StaticSaveConfig();

    SetValue(newIdx);
}

function CycleNextValue()
{
    if (Class'ControllerGlyphs'.Default.bTintPlayStationGlyphs)
        ApplyAndSave(OFF);
    else
        ApplyAndSave(ON);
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
    actionText="Tint PlayStation buttons"
    helpText="Draws the white PlayStation buttons in the colour of the text beside them. Xbox buttons keep their own colours."
}
