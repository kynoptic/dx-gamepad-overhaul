//=============================================================================
// MenuChoice_GyroAim -- gyro aiming while L2 is held: Off, Low, Medium or
// High. Writes ControllerSettings.GyroAim, the launcher's axis units per
// rad/s of the pad's rotation, and reloads the pad (GamepadReload) so the
// launcher starts or stops reading the gyro.
//=============================================================================
class MenuChoice_GyroAim extends MenuUIChoiceEnum;

const NUM_VALUES = 4;

// The scale each value sets; value 0 is Off.
function float ScaleOf(int idx)
{
    switch (idx)
    {
        case 1: return 300.0;
        case 2: return 600.0;
        case 3: return 1000.0;
    }
    return 0.0;
}

function LoadSetting()
{
    local float s;

    s = Class'ControllerSettings'.Default.GyroAim;
    if (s <= 0.0)
        SetValue(0);
    else if (s < 450.0)
        SetValue(1);
    else if (s < 800.0)
        SetValue(2);
    else
        SetValue(3);
}

// Live-apply: nothing to batch save.
function SaveSetting()
{
}

function ApplyAndReload(int newIdx)
{
    newIdx = Clamp(newIdx, 0, NUM_VALUES - 1);
    Class'ControllerSettings'.Default.GyroAim = ScaleOf(newIdx);
    Class'ControllerSettings'.static.StaticSaveConfig();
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
    enumText(1)="Low"
    enumText(2)="Medium"
    enumText(3)="High"
    actionText="Gyro aiming"
    helpText="While you hold L2, tilting a pad with a gyro, such as a DualSense, turns your aim. The level sets how far a tilt turns it."
}
