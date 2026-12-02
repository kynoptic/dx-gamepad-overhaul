//=============================================================================
// RoleLabelWindow — the D-pad's role label.
//
// Controller merge: a full-size child of ControllerRootWindow, like
// AutoSaveToastWindow. ControllerConsole.ShowRoleLabel sets the text when a
// D-pad press draws a role weapon ("Melee: Sword (2 of 3)"); this draws it
// centred near the bottom of the screen, above the belt's height, for
// ShowSeconds. DrawWindow only reads.
//=============================================================================
class RoleLabelWindow extends HUDBaseWindow;

const ShowSeconds = 1.5;
const TEXT_H      = 16.0;   // line height (FontMenuSmall)
const TEXT_W      = 400.0;  // text box width, centred
const BOTTOM      = 96.0;   // from the bottom edge: the belt's 69 plus a gap

var transient string labelText;
var transient float  labelEnd;     // Level.TimeSeconds the label goes away

// Shows text for ShowSeconds; "" takes the label away.
function ShowLabel(PlayerPawn p, string text)
{
    labelText = text;
    labelEnd = p.Level.TimeSeconds + ShowSeconds * FMax(p.Level.TimeDilation, 0.01);
}

event DrawWindow(GC gc)
{
    local DeusExRootWindow root;
    local Color c;
    local float tx, ty, now;

    Super.DrawWindow(gc);

    if (labelText == "")
        return;
    root = DeusExRootWindow(GetRootWindow());
    if ((root == None) || (root.parentPawn == None))
        return;
    // Level.TimeSeconds restarts at each map load, so a clock far behind
    // the end time also ends the label
    now = root.parentPawn.Level.TimeSeconds;
    if ((now >= labelEnd) || (labelEnd - now > ShowSeconds * 10.0))
        return;

    gc.SetFont(Font'DeusExUI.FontMenuSmall');
    gc.SetStyle(DSTY_Normal);
    gc.SetAlignments(HALIGN_Center, VALIGN_Top);
    tx = (width - TEXT_W) / 2;
    ty = height - BOTTOM;

    // a dark copy one pixel down and right keeps it readable on bright scenes
    gc.SetTextColor(MakeColor(0, 0, 0, 255));
    gc.DrawText(tx + 1, ty + 1, TEXT_W, TEXT_H, labelText);
    gc.SetTextColor(MakeColor(230, 230, 230, 255));
    gc.DrawText(tx, ty, TEXT_W, TEXT_H, labelText);
}

function Color MakeColor(int r, int g, int b, int a)
{
    local Color c;
    c.R = r;
    c.G = g;
    c.B = b;
    c.A = a;
    return c;
}
