//=============================================================================
// MenuScreenButtonPrompts -- the Settings -> Controller -> Button Prompts page.
//
// Three rows bound to ControllerGlyphs' config: glyph style, PlayStation
// tint and HUD prompts. Opened from the Controller page's bottom bar,
// because the Settings menu's ten button slots are all taken. Navigated
// by OptionsNavController like the other options screens.
//
// Reuses the Autosave page's generated 3-row background
// (MenuAutoSaveBackground_1..2), so ClientWidth/Height/helpPosY here MUST
// match MenuScreenAutoSave and its page spec in DXController's
// assets/gen-menu-bg.py.
//
// VirtualKeyPressed maps LB/RB to the focused row's previous/next value
// (OptionsNavController routes only D-pad + A).
//=============================================================================
class MenuScreenButtonPrompts extends MenuUIScreenWindow;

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
    Title="Button Prompts"
    ClientWidth=400
    ClientHeight=200
    helpPosY=160
    actionButtons(0)=(Align=HALIGN_Right,Action=AB_OK)
    choices(0)=Class'DXController.MenuChoice_GlyphStyle'
    choices(1)=Class'DXController.MenuChoice_GlyphTint'
    choices(2)=Class'DXController.MenuChoice_HUDPrompts'
    clientTextures(0)=Texture'DXController.MenuAutoSaveBackground_1'
    clientTextures(1)=Texture'DXController.MenuAutoSaveBackground_2'
    textureRows=1
    textureCols=2
}
