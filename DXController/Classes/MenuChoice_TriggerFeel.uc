//=============================================================================
// MenuChoice_TriggerFeel -- the DualSense trigger effects: Off, or on at a
// strength. Writes the launcher's Haptics.TriggerEffects and
// TriggerStrength and reloads the pad (GamepadReload, which rereads the
// haptics section), so the next trigger effect follows.
//=============================================================================
class MenuChoice_TriggerFeel extends MenuUIChoiceEnum;

const NUM_VALUES = 5;

// The strength each value sets; value 0 is Off.
function float StrengthOf(int idx)
{
    switch (idx)
    {
        case 1: return 0.25;
        case 2: return 0.5;
        case 3: return 0.75;
    }
    return 1.0;
}

function LoadSetting()
{
    local float s;

    if (!Class'Haptics'.Default.TriggerEffects)
    {
        SetValue(0);
        return;
    }
    s = Class'Haptics'.Default.TriggerStrength;
    if (s < 0.375)
        SetValue(1);
    else if (s < 0.625)
        SetValue(2);
    else if (s < 0.875)
        SetValue(3);
    else
        SetValue(4);
}

// Live-apply: nothing to batch save.
function SaveSetting()
{
}

function ApplyAndReload(int newIdx)
{
    newIdx = Clamp(newIdx, 0, NUM_VALUES - 1);
    Class'Haptics'.Default.TriggerEffects = (newIdx != 0);
    if (newIdx != 0)
        Class'Haptics'.Default.TriggerStrength = StrengthOf(newIdx);
    Class'Haptics'.static.StaticSaveConfig();
    if (player != None)
        player.ConsoleCommand("GamepadReload");
    SetValue(newIdx);
}

function CycleNextValue()
{
    ApplyAndReload((GetValue() + 1) % NUM_VALUES);
    PlaySound(Sound'Menu_Press', 0.25);
}

function CyclePreviousValue()
{
    ApplyAndReload((GetValue() + NUM_VALUES - 1) % NUM_VALUES);
    PlaySound(Sound'Menu_Press', 0.25);
}

defaultproperties
{
    enumText(0)="Off"
    enumText(1)="25%"
    enumText(2)="50%"
    enumText(3)="75%"
    enumText(4)="100%"
    actionText="Trigger effects"
    helpText="How hard a DualSense's triggers resist and kick for the weapon in hand. Off leaves the triggers free."
}
