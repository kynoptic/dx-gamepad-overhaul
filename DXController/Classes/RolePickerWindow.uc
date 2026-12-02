//=============================================================================
// RolePickerWindow — the D-pad's tap, double-tap and hold-to-pick.
//
// Controller merge: a full-size child of ControllerRootWindow. In play,
// ControllerConsole hands it every D-pad press bound to a belt slot
// ("ActivateBelt <slot>") and holds the binding back; the release decides:
//   - Tap (let go before HoldSeconds): a second tap of the same direction
//     within DoubleTapSeconds holsters; else, when the item in hand or
//     being drawn is one of the role's weapons, the role's next one
//     (HUDObjectBelt.NextInRole); else the slot, as the binding would.
//   - Hold past HoldSeconds, on a role with two or more weapons: a strip of
//     the role's weapons opens above the belt, on the one chosen now. The
//     right stick steps along it, letting go of the D-pad draws the
//     highlighted weapon, and Circle closes it without a change.
// R3 comes here too, as the one-shots' role (HUDObjectBelt.ThrowSlot): a
// tap throws (HUDObjectBelt.QuickThrow), and the hold's strip picks which
// one-shot R3 uses, without using it. So does Triangle, as the
// consumables' role (HUDObjectBelt.ConsumeSlot): a tap heals with the
// smallest heal that has no ill effect (DeusExPlayer.QuickHealTap), and
// the hold's strip uses the highlighted consumable at once.
// DrawWindow only reads.
//=============================================================================
class RolePickerWindow extends HUDBaseWindow;

const HoldSeconds      = 0.3;
const DoubleTapSeconds = 0.25;
const Cell             = 52.0;  // one weapon's square in the strip
const IconSize         = 44.0;
const Pad              = 4.0;   // strip border inside its backdrop
const BeltHeight       = 69.0;  // HUDObjectBelt's height, the strip sits above it
const NameHeight       = 14.0;

var transient int   heldKey;     // the held direction's key code, 0 when none
var transient int   heldSlot;
var transient float pressTime;
var transient bool  bOpen;
var transient int   highlight;   // index into HUDObjectBelt.roleItems
var transient bool  bStickArmed; // the stick came back near the centre since the last step
var transient int   lastTapKey;
var transient float lastTapTime;

event InitWindow()
{
    Super.InitWindow();
    bTickEnabled = True;
}

function HUDObjectBelt GetBelt()
{
    local DeusExRootWindow root;

    root = DeusExRootWindow(GetRootWindow());
    if ((root == None) || (root.hud == None))
        return None;
    return root.hud.belt;
}

function DeusExPlayer GetPlayer()
{
    local DeusExRootWindow root;

    root = DeusExRootWindow(GetRootWindow());
    if (root == None)
        return None;
    return DeusExPlayer(root.parentPawn);
}

// A D-pad press bound to belt slot: wait for its release or the hold.
function Press(int key, int slot, DeusExPlayer p)
{
    heldKey = key;
    heldSlot = slot;
    pressTime = p.Level.TimeSeconds;
    bOpen = False;
}

function bool IsHeld(int key)
{
    return (heldKey != 0) && (heldKey == key);
}

// Ends the press without doing anything: Circle on the strip, a screen
// opening, or the weapon wheel.
function Cancel()
{
    heldKey = 0;
    bOpen = False;
}

// The held direction was let go: draws the strip's pick when it's open,
// else does the tap.
function Release(DeusExPlayer p)
{
    local HUDObjectBelt belt;
    local Inventory item;
    local int key, slot;
    local float now;
    local bool bWasOpen;

    key = heldKey;
    slot = heldSlot;
    bWasOpen = bOpen;
    Cancel();

    belt = GetBelt();
    if ((belt == None) || p.RestrictInput() || (p.CarriedDecoration != None))
        return;

    if (bWasOpen)
    {
        if ((highlight >= 0) && (highlight < belt.numRoleItems))
            item = belt.roleItems[highlight];
        if ((item == None) || (item.Owner != p))
            return;
        if (slot == belt.ThrowSlot())
            belt.lastGrenade = item;    // R3 throws it from now on
        else if (slot == belt.ConsumeSlot())
            p.UseConsumable(item);
        else if (item != p.inHandPending)
            DrawItem(p, belt, item);
        return;
    }

    if (slot == belt.ThrowSlot())
    {
        if (!belt.QuickThrow(p))
            p.ClientMessage("Nothing to throw");
        return;
    }
    if (slot == belt.ConsumeSlot())
    {
        p.QuickHealTap();
        return;
    }

    // Level.TimeSeconds restarts at each map load, so an earlier time
    // never counts as the first tap
    now = p.Level.TimeSeconds;
    if ((key == lastTapKey) && (now >= lastTapTime)
        && ((now - lastTapTime) < DoubleTapSeconds * FMax(p.Level.TimeDilation, 0.01)))
    {
        lastTapKey = 0;
        p.PutInHand(None);
        return;
    }
    lastTapKey = key;
    lastTapTime = now;

    item = belt.NextInRole(p, slot, p.inHandPending);
    if (item != None)
        DrawItem(p, belt, item);
    else
        p.ActivateBelt(slot);
}

function DrawItem(DeusExPlayer p, HUDObjectBelt belt, Inventory item)
{
    p.PutInHand(item);
    // the slot's own draw loads tranquilizer darts into the crossbow
    if (item.IsA('WeaponMiniCrossbow'))
        p.LoadTranqForRole(belt);
}

// Opens the strip once the press has been held long enough, on a role with
// two or more weapons. A screen, the weapon wheel or a restricted state
// ends the press.
event Tick(float deltaSeconds)
{
    local ControllerRootWindow root;
    local DeusExPlayer p;
    local HUDObjectBelt belt;
    local Inventory chosen;
    local int i;

    if (heldKey == 0)
        return;
    root = ControllerRootWindow(GetRootWindow());
    p = GetPlayer();
    belt = GetBelt();
    if ((root == None) || (p == None) || (belt == None) || root.IsAnyUIForeground()
        || p.RestrictInput() || ((root.radial != None) && root.radial.bOpen))
    {
        Cancel();
        return;
    }
    if (bOpen || ((p.Level.TimeSeconds - pressTime) < HoldSeconds * FMax(p.Level.TimeDilation, 0.01)))
        return;

    belt.BuildRoleList(p, heldSlot);
    if (belt.numRoleItems < 2)
        return;

    // start on the weapon chosen now, else the slot's; R3's strip starts on
    // the throwable it throws
    if (heldSlot == belt.ThrowSlot())
        chosen = belt.QuickGrenade(p);
    else if (heldSlot == belt.ConsumeSlot())
        chosen = p.QuickHealItem();
    else
        chosen = p.inHandPending;
    highlight = -1;
    for (i = 0; i < belt.numRoleItems; i++)
        if (belt.roleItems[i] == chosen)
            highlight = i;
    if ((highlight < 0) && (heldSlot >= 0) && (heldSlot <= 9))
    {
        chosen = belt.GetObjectFromBelt(heldSlot);
        for (i = 0; i < belt.numRoleItems; i++)
            if (belt.roleItems[i] == chosen)
                highlight = i;
    }
    if (highlight < 0)
        highlight = 0;
    bStickArmed = True;
    bOpen = True;
}

// Right-stick X while the strip is open: one step per push past half the
// stick's full deflection, re-armed under a quarter. Full deflection is
// StickScaleRight x 1000 after the launcher's curve.
function Stick(float x)
{
    local HUDObjectBelt belt;
    local float full;

    belt = GetBelt();
    if (!bOpen || (belt == None))
        return;
    full = Class'ControllerSettings'.Default.StickScaleRight;
    if (full <= 0.0)
        full = 1.0;
    full = FClamp(full, 0.1, 1.0) * 1000.0;

    if (Abs(x) < full * 0.25)
    {
        bStickArmed = True;
        return;
    }
    if (!bStickArmed || (Abs(x) < full * 0.5))
        return;
    bStickArmed = False;
    if (x > 0)
        highlight = Min(highlight + 1, belt.numRoleItems - 1);
    else
        highlight = Max(highlight - 1, 0);
    if (GetPlayer() != None)
        class'PadHaptics'.static.Feel(GetPlayer(), "ui_tick", 1.0);
}

event DrawWindow(GC gc)
{
    local HUDObjectBelt belt;
    local Inventory inv;
    local Texture tex;
    local float x0, y0, w, h, cx, srcW, srcH, scale, dw, dh;
    local int i, n;
    local Color c;

    Super.DrawWindow(gc);

    if (!bOpen)
        return;
    belt = GetBelt();
    if (belt == None)
        return;
    n = belt.numRoleItems;
    if (n < 2)
        return;

    w = n * Cell + Pad * 2;
    h = Cell + Pad * 2;
    x0 = width - w - Pad;
    y0 = height - BeltHeight - h - Pad;

    // backdrop in the HUD theme
    gc.SetStyle(backgroundDrawStyle);
    gc.SetTileColor(colBackground);
    gc.DrawPattern(x0, y0, w, h, 0, 0, Texture'Solid');

    for (i = 0; i < n; i++)
    {
        inv = belt.roleItems[i];
        cx = x0 + Pad + i * Cell;
        if (inv == None)
            continue;

        tex = None;
        if ((inv.largeIcon != None) && (inv.largeIconWidth > 0) && (inv.largeIconHeight > 0))
        {
            tex = inv.largeIcon;
            srcW = inv.largeIconWidth;
            srcH = inv.largeIconHeight;
        }
        else if (inv.Icon != None)
        {
            tex = inv.Icon;
            srcW = 40;  // stock weapon Icon art inside its padded texture
            srcH = 35;
        }
        if (tex != None)
        {
            scale = IconSize / FMax(srcW, srcH);
            dw = srcW * scale;
            dh = srcH * scale;
            gc.SetStyle(DSTY_Masked);
            gc.SetTileColor(MakeColor(255, 255, 255, 255));
            gc.DrawStretchedTexture(cx + (Cell - dw) * 0.5, y0 + Pad + (Cell - dh) * 0.5,
                                    dw, dh, 0, 0, srcW, srcH, tex);
        }

        if (i == highlight)
        {
            c = colBorder;
            c.A = 255;
            gc.SetStyle(DSTY_Normal);
            gc.SetTileColor(c);
            gc.DrawBox(cx, y0 + Pad, Cell, Cell, 0, 0, 2, Texture'Solid');
        }
    }

    // the highlighted weapon's name above the strip
    if ((highlight >= 0) && (highlight < n) && (belt.roleItems[highlight] != None))
    {
        c = colText;
        c.A = 255;
        gc.SetFont(Font'DeusExUI.FontMenuSmall');
        gc.SetStyle(DSTY_Normal);
        gc.SetTextColor(c);
        gc.SetAlignments(HALIGN_Right, VALIGN_Top);
        gc.DrawText(x0 - 200, y0 - NameHeight - 2, w + 200, NameHeight,
                    belt.roleItems[highlight].ItemName);
    }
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
