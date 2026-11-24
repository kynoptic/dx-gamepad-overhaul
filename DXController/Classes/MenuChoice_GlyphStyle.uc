//=============================================================================
// MenuChoice_GlyphStyle -- Auto/PlayStation/Xbox for ControllerGlyphs.GlyphStyle.
//
// Writes Class'ControllerGlyphs'.Default.GlyphStyle and persists via
// StaticSaveConfig. ControllerButtonHint reads the default on every draw,
// and DeusEx's PadPrompts re-reads it within a second, so the change
// applies immediately. Uses the default enum render path.
//=============================================================================
class MenuChoice_GlyphStyle extends MenuUIChoiceEnum;

const AUTO        = 0;
const PLAYSTATION = 1;
const XBOX        = 2;

function LoadSetting()
{
    local string style;

    style = Class'ControllerGlyphs'.Default.GlyphStyle;
    if (style ~= "PlayStation")
        SetValue(PLAYSTATION);
    else if (style ~= "Xbox")
        SetValue(XBOX);
    else
        SetValue(AUTO);
}

// Live-apply: nothing to batch save.
function SaveSetting()
{
}

function ApplyAndSave(int newIdx)
{
    switch (newIdx)
    {
        case PLAYSTATION: Class'ControllerGlyphs'.Default.GlyphStyle = "PlayStation"; break;
        case XBOX:        Class'ControllerGlyphs'.Default.GlyphStyle = "Xbox";        break;
        default:          Class'ControllerGlyphs'.Default.GlyphStyle = "Auto"; newIdx = AUTO; break;
    }
    Class'ControllerGlyphs'.static.StaticSaveConfig();

    SetValue(newIdx);
}

function CycleNextValue()
{
    ApplyAndSave((currentValue + 1) % 3);
    PlaySound(Sound'Menu_Press', 0.25);
}

function CyclePreviousValue()
{
    ApplyAndSave((currentValue + 2) % 3);
    PlaySound(Sound'Menu_Press', 0.25);
}

defaultproperties
{
    enumText(0)="Auto"
    enumText(1)="PlayStation"
    enumText(2)="Xbox"
    actionText="Button prompts"
    helpText="Auto uses PlayStation buttons for a PlayStation pad and Xbox buttons for any other pad."
}
