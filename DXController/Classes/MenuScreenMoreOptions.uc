//=============================================================================
// MenuScreenMoreOptions -- the Settings -> Controller -> More Options page.
//
// Controller merge: trigger effects, gyro aiming and auto ammo pickup.
// Opened from the Controller page's bottom bar, beside Button Prompts,
// because that page's backgrounds top out at 12 rows. Navigated by
// OptionsNavController like the other options screens.
//
// Reuses the Autosave page's generated 3-row background
// (MenuAutoSaveBackground_1..2), as MenuScreenButtonPrompts does, so
// ClientWidth/Height/helpPosY here MUST match MenuScreenAutoSave.
//
// VirtualKeyPressed maps LB/RB to the focused row's previous/next value
// (OptionsNavController routes only D-pad + A).
//=============================================================================
class MenuScreenMoreOptions extends MenuUIScreenWindow;

event bool VirtualKeyPressed(EInputKey key, bool bRepeat)
{
    local MenuUIChoiceEnum row;

    row = MenuUIChoiceEnum(currentChoice);
    if (row != None)
    {
        if (key == IK_Joy5)     // LB = previous value
        {
            row.CyclePreviousValue();
            return True;
        }
        if (key == IK_Joy6)     // RB = next value
        {
            row.CycleNextValue();
            return True;
        }
    }

    return Super.VirtualKeyPressed(key, bRepeat);
}

defaultproperties
{
    Title="More Options"
    ClientWidth=400
    ClientHeight=200
    helpPosY=160
    actionButtons(0)=(Align=HALIGN_Right,Action=AB_OK)
    choices(0)=Class'DXController.MenuChoice_TriggerFeel'
    choices(1)=Class'DXController.MenuChoice_GyroAim'
    choices(2)=Class'DXController.MenuChoice_AutoAmmo'
    clientTextures(0)=Texture'DXController.MenuAutoSaveBackground_1'
    clientTextures(1)=Texture'DXController.MenuAutoSaveBackground_2'
    textureRows=1
    textureCols=2
}
