//=============================================================================
// KeypadNavController — gamepad nav for HUDKeypadWindow's 4x3 numeric keypad.
//
// btnKeys[0..11] is row-major:
//   0  1  2     ("1" "2" "3")
//   3  4  5     ("4" "5" "6")
//   6  7  8     ("7" "8" "9")
//   9 10 11     ("*" "0" "#")
//
// D-pad wraps on both axes. A presses the focused key (vanilla
// PressButton path: tone, append digit, validate on full length).
// Controller merge: Triangle (Y, 203) is Bypass: close the window and
// hack the keypad with a multitool (DeusExPlayer.KeypadBypass), when the
// keypad can still be hacked and a multitool is carried. The hint shows
// how many multitools it takes and how many are carried.
//
// B closes the window via root.PopWindow() — HUDKeypadWindow doesn't
// handle Escape, so the root's Escape-synthesis path is a dead end;
// AllowsMenuToggle=false sends B to HandleActivate instead.
//
// Verification (2026-06-02 focus-indicator migration): HUDKeypadButton
// has no engine-focus or selection stock cue — its DrawWindow does not
// consult IsFocusWindow. The MenuFocusOverlay frame is therefore the
// only indicator, which is correct per the policy. This controller
// stays out of HasStockFocusCue.
//=============================================================================
class KeypadNavController extends MenuNavController;

const COLS = 3;
const ROWS = 4;

function InitFocus()
{
    local HUDKeypadWindow s;

    s = HUDKeypadWindow(screen);
    if (s == None)
        return;
    focusIndex = 0;
    focused = s.btnKeys[0];
}

function bool HandleDPad(int dx, int dy)
{
    local HUDKeypadWindow s;
    local int col, row;

    s = HUDKeypadWindow(screen);
    if (s == None)
        return true;

    col = focusIndex % COLS;
    row = focusIndex / COLS;

    if (dx != 0)
        col = (col + dx + COLS) % COLS;
    if (dy != 0)
        row = (row + dy + ROWS) % ROWS;

    focusIndex = row * COLS + col;
    focused = s.btnKeys[focusIndex];

    class'DXControllerDebug'.static.NavLog(
        "DXC-NAV FOCUS keypad=" $ string(focusIndex));
    return true;
}

function bool HandleActivate(byte button)
{
    local HUDKeypadWindow s;
    local Window root;
    local DeusExPlayer hacker;
    local Keypad pad;

    // B (201): close the window.
    if (button == 201)
    {
        s = HUDKeypadWindow(screen);
        if (s != None)
        {
            root = s.GetRootWindow();
            if (root != None)
                DeusExRootWindow(root).PopWindow();
        }
        return true;
    }

    // Y (203): Bypass with a multitool (controller merge)
    if (button == 203)
    {
        s = HUDKeypadWindow(screen);
        if (s != None && CanBypass(s))
        {
            // PopWindow destroys the keypad window, so read what the
            // bypass needs from it first.
            hacker = s.player;
            pad = s.keypadOwner;
            root = s.GetRootWindow();
            if (root != None)
                DeusExRootWindow(root).PopWindow();
            hacker.KeypadBypass(pad);
        }
        return true;
    }

    // A (200): press focused key. Other buttons consumed.
    if (button != 200)
        return true;

    if (focused != None && ButtonWindow(focused) != None && focused.bIsSensitive)
        ButtonWindow(focused).PressButton();
    return true;
}

// The keypad can still be hacked and a multitool is carried
function bool CanBypass(HUDKeypadWindow s)
{
    return (s.player != None && s.keypadOwner != None && s.keypadOwner.bHackable
            && s.keypadOwner.hackStrength > 0.0
            && s.player.FindInventoryType(class'Multitool') != None);
}

function bool AllowsMenuToggle()
{
    return false;
}

function BuildHints()
{
    local HUDKeypadWindow s;
    local Inventory tool;

    AddHint("a", "Press");
    s = HUDKeypadWindow(screen);
    if (s != None && CanBypass(s))
    {
        tool = s.player.FindInventoryType(class'Multitool');
        AddHint("y", "Bypass: needs "
            $ s.player.ToolCount(s.player.ToolsNeeded(s.keypadOwner.hackStrength, class'SkillTech'), "multitools")
            $ ", you have " $ string(DeusExPickup(tool).NumCopies));
    }
    AddHint("b", "Cancel");
}

defaultproperties
{
    bAllowRepeat=False
}
