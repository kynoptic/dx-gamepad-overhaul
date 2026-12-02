//=============================================================================
// RolePickerWindow — tap, hold and strip for the pad's quick buttons.
//
// Controller merge: a full-size child of ControllerRootWindow. In play,
// ControllerConsole hands it the press of each button below and holds the
// binding back; the release decides. A hold past HoldSeconds on a list of
// two or more opens a strip of it above the belt, starting on the current
// choice: the stick on the other side of the pad steps along it
// (UsesLeftStick), letting go applies the
// highlighted entry, and Circle closes it without a change.
//
//   Button          Tap                               Strip, and letting go
//   D-pad (1-4)     cycle the role (NextInRole), draw  the role's group:
//                   the slot, or twice quickly holster draw it
//   R3 (ThrowSlot)  use the one-shot (QuickThrow)      one-shots: R3 uses it
//   Triangle        heal (QuickHealTap)                consumables: a tap uses
//                                                      it
//   Square (Ammo)   reload                             the held gun's ammo:
//                                                      load it
//   L3 (GearSlot)   switch L3's toggle (ToggleGear)    augmentations you can
//                                                      switch, charged gear:
//                                                      make it L3's toggle
//   Create          last persona screen                persona screens: open
//   Touchpad        quick save; held, quick load       none
//   Square, on a    interact; held, carry the body     none
//   body or weapon  or swap the weapon
//   (InteractSlot)
//
// The slot numbers past the belt's 0-9 name each list; HUDObjectBelt owns
// the ones it builds, ScreenSlot and SaveSlot are this class's.
// DrawWindow only reads.
//=============================================================================
class RolePickerWindow extends HUDBaseWindow;

const HoldSeconds      = 0.3;
const DoubleTapSeconds = 0.25;
const Cell             = 52.0;  // one icon's square in the strip
const TextCell         = 100.0; // one persona screen's cell
const IconSize         = 44.0;
const Pad              = 4.0;   // strip border inside its backdrop
const BeltHeight       = 69.0;  // HUDObjectBelt's height, the strip sits above it
const NameHeight       = 14.0;
const MaxEntries       = 12;

var transient int   heldKey;     // the held button's key code, 0 when none
var transient int   heldSlot;
var transient float pressTime;
var transient bool  bOpen;
var transient int   highlight;   // index into the entries
var transient bool  bStickArmed; // the stick came back near the centre since the last step
var transient int   lastTapKey;
var transient float lastTapTime;

// The strip's entries: an inventory item or augmentation (entryActor), or
// a persona screen (entryClass, entryLabel).
var transient Actor   entryActor[12];
var transient class<PersonaScreenBaseWindow> entryClass[12];
var transient string  entryLabel[12];
var transient int     numEntries;

static function int ScreenSlot()
{
    return 13;
}

static function int SaveSlot()
{
    return 15;
}

// Square on a target with a hold (HUDObjectBelt.IsInteractHold): a tap
// interacts, a hold carries the body or swaps the weapon.
static function int InteractSlot()
{
    return 16;
}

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

// A press of one of the buttons above: wait for its release or the hold.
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
// opening, or a wheel.
function Cancel()
{
    heldKey = 0;
    bOpen = False;
}

// Level.TimeSeconds runs at the game's speed, so holds are measured in
// real time.
function bool HeldLong(DeusExPlayer p)
{
    return (p.Level.TimeSeconds - pressTime) >= HoldSeconds * FMax(p.Level.TimeDilation, 0.01);
}

// The held button was let go: applies the strip's pick when it's open,
// else does the tap, or the touchpad's long hold.
function Release(DeusExPlayer p)
{
    local HUDObjectBelt belt;
    local int key, slot;
    local bool bWasOpen, bLong;

    key = heldKey;
    slot = heldSlot;
    bWasOpen = bOpen;
    bLong = HeldLong(p);
    Cancel();

    belt = GetBelt();
    if ((belt == None) || p.RestrictInput())
        return;

    if (bWasOpen)
    {
        if ((highlight >= 0) && (highlight < numEntries))
            ApplyPick(p, belt, slot, highlight);
        return;
    }

    if (slot == SaveSlot())
    {
        if (bLong)
            p.QuickLoad();
        else
            p.QuickSave();
    }
    else if (slot == InteractSlot())
    {
        if (bLong)
            belt.InteractHold(p);
        else
            p.InteractOrReload();
    }
    else if (slot == ScreenSlot())
        p.TogglePlayerMenuWindow();
    else if (slot == belt.GearSlot())
        belt.ToggleGear(p);
    else if (slot == belt.AmmoSlot())
        p.ReloadWeapon();
    else if (slot == belt.ThrowSlot())
    {
        if (!belt.QuickThrow(p))
            p.ClientMessage("Nothing to throw");
    }
    else if (slot == belt.ConsumeSlot())
        p.QuickHealTap();
    else
        TapBeltSlot(p, belt, key, slot);
}

// A D-pad tap: a second tap of the same direction within DoubleTapSeconds
// holsters; else, when the item in hand or being drawn is in the role's
// group, the role's next tap weapon (HUDObjectBelt.NextInRole); else the
// slot, as the binding would.
function TapBeltSlot(DeusExPlayer p, HUDObjectBelt belt, int key, int slot)
{
    local Inventory item;
    local float now;

    if (p.CarriedDecoration != None)
        return;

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

// Letting go on the strip's entry i.
function ApplyPick(DeusExPlayer p, HUDObjectBelt belt, int slot, int i)
{
    local Inventory item;

    if (slot == ScreenSlot())
    {
        if (entryClass[i] != None)
            p.InvokeUIScreen(entryClass[i]);
        return;
    }
    if (slot == belt.GearSlot())
    {
        belt.pickedGear = entryActor[i];    // L3 switches it from now on
        return;
    }

    item = Inventory(entryActor[i]);
    if ((item == None) || (item.Owner != p))
        return;
    if (slot == belt.AmmoSlot())
        belt.LoadAmmoItem(p, item);
    else if (slot == belt.ThrowSlot())
        belt.lastGrenade = item;            // R3 uses it from now on
    else if (slot == belt.ConsumeSlot())
        belt.pickedConsumable = item;       // a Triangle tap uses it from now on
    else if ((p.CarriedDecoration == None) && (item != p.inHandPending))
        DrawItem(p, belt, item);
}

function DrawItem(DeusExPlayer p, HUDObjectBelt belt, Inventory item)
{
    p.PutInHand(item);
    // the slot's own draw loads tranquilizer darts into the crossbow
    if (item.IsA('WeaponMiniCrossbow'))
        p.LoadTranqForRole(belt);
}

// Fills the entries for slot's list.
function BuildEntries(DeusExPlayer p, HUDObjectBelt belt, int slot)
{
    local Augmentation aug;
    local int i, idx;

    numEntries = 0;
    for (i = 0; i < MaxEntries; i++)
    {
        entryActor[i] = None;
        entryClass[i] = None;
        entryLabel[i] = "";
    }

    if (slot == ScreenSlot())
    {
        AddScreen(Class'DeusEx.PersonaScreenInventory',     "Inventory");
        AddScreen(Class'DeusEx.PersonaScreenHealth',        "Health");
        AddScreen(Class'DeusEx.PersonaScreenAugmentations', "Augmentations");
        AddScreen(Class'DeusEx.PersonaScreenSkills',        "Skills");
        AddScreen(Class'DeusEx.PersonaScreenGoals',         "Goals");
        AddScreen(Class'DeusEx.PersonaScreenConversations', "Conversations");
        AddScreen(Class'DeusEx.PersonaScreenImages',        "Images");
        AddScreen(Class'DeusEx.PersonaScreenLogs',          "Logs");
        return;
    }
    if ((slot == SaveSlot()) || (slot == InteractSlot()))
        return;

    // L3: the augmentations you can switch in hotkey order, as the
    // augmentation wheel lists them, then charged gear
    if ((slot == belt.GearSlot()) && (p.AugmentationSystem != None))
        for (idx = 3; idx <= 12; idx++)
            for (aug = p.AugmentationSystem.FirstAug; aug != None; aug = aug.next)
                if ((aug.HotKeyNum == idx) && belt.IsSwitchableAug(aug) && (numEntries < MaxEntries))
                {
                    entryActor[numEntries] = aug;
                    numEntries++;
                }

    belt.BuildRoleList(p, slot);
    for (i = 0; (i < belt.numRoleItems) && (numEntries < MaxEntries); i++)
    {
        entryActor[numEntries] = belt.roleItems[i];
        numEntries++;
    }
}

function AddScreen(class<PersonaScreenBaseWindow> screen, string label)
{
    if (numEntries >= MaxEntries)
        return;
    entryClass[numEntries] = screen;
    entryLabel[numEntries] = label;
    numEntries++;
}

// The entry the strip starts on: the current choice for slot.
function int StartEntry(DeusExPlayer p, HUDObjectBelt belt, int slot)
{
    local Actor chosen;
    local DeusExWeapon w;
    local int i;

    if (slot == ScreenSlot())
    {
        for (i = 0; i < numEntries; i++)
            if (entryClass[i] == p.LastPersonaScreen)
                return i;
        return 0;
    }
    if (slot == belt.GearSlot())
        chosen = belt.GearChoice(p);
    else if (slot == belt.AmmoSlot())
    {
        w = DeusExWeapon(p.inHand);
        if ((w != None) && (w.AmmoName != None))
            chosen = p.FindInventoryType(w.AmmoName);
    }
    else if (slot == belt.ThrowSlot())
        chosen = belt.QuickGrenade(p);
    else if (slot == belt.ConsumeSlot())
        chosen = p.QuickHealItem();
    else
        chosen = p.inHandPending;

    for (i = 0; i < numEntries; i++)
        if (entryActor[i] == chosen)
            return i;
    // a D-pad role starts on its slot's weapon
    if ((slot >= 0) && (slot <= 9))
    {
        chosen = belt.GetObjectFromBelt(slot);
        for (i = 0; i < numEntries; i++)
            if (entryActor[i] == chosen)
                return i;
    }
    return 0;
}

// Opens the strip once the press has been held long enough, on a list of
// two or more. A screen, a wheel or a restricted state ends the press.
event Tick(float deltaSeconds)
{
    local ControllerRootWindow root;
    local DeusExPlayer p;
    local HUDObjectBelt belt;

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
    if (bOpen || !HeldLong(p))
        return;

    BuildEntries(p, belt, heldSlot);
    if (numEntries < 2)
        return;
    highlight = StartEntry(p, belt, heldSlot);
    bStickArmed = True;
    bOpen = True;
}

// The stick the strip steps with: the one on the other side of the pad
// from the held button, since that thumb is on the button. R3, Triangle
// and Square, on the right, use the left stick; the D-pad, L3 and Create,
// on the left, use the right stick (ControllerConsole routes the axes).
function bool UsesLeftStick()
{
    local HUDObjectBelt belt;

    belt = GetBelt();
    if (belt == None)
        return False;
    return (heldSlot == belt.ThrowSlot()) || (heldSlot == belt.ConsumeSlot()) ||
           (heldSlot == belt.AmmoSlot());
}

// The strip's stick X while it's open (UsesLeftStick picks which): one
// step per push past half the stick's full deflection, re-armed under a
// quarter. The left stick's full deflection is 1000; the right stick's is
// StickScaleRight x 1000 after the launcher's curve.
function Stick(float x, optional bool bLeft)
{
    local float full;

    if (!bOpen)
        return;
    full = Class'ControllerSettings'.Default.StickScaleRight;
    if (full <= 0.0)
        full = 1.0;
    full = FClamp(full, 0.1, 1.0) * 1000.0;
    if (bLeft)
        full = 1000.0;

    if (Abs(x) < full * 0.25)
    {
        bStickArmed = True;
        return;
    }
    if (!bStickArmed || (Abs(x) < full * 0.5))
        return;
    bStickArmed = False;
    if (x > 0)
        highlight = Min(highlight + 1, numEntries - 1);
    else
        highlight = Max(highlight - 1, 0);
    if (GetPlayer() != None)
        class'PadHaptics'.static.Feel(GetPlayer(), "ui_tick", 1.0);
}

// The entry's icon and its art size, or None for a persona screen.
function Texture EntryIcon(int i, out float srcW, out float srcH)
{
    local Inventory inv;
    local Augmentation aug;

    aug = Augmentation(entryActor[i]);
    if ((aug != None) && (aug.icon != None))
    {
        srcW = aug.IconWidth;
        srcH = aug.IconHeight;
        if ((srcW > 0) && (srcH > 0))
            return aug.icon;
        return None;
    }
    inv = Inventory(entryActor[i]);
    if (inv == None)
        return None;
    if ((inv.largeIcon != None) && (inv.largeIconWidth > 0) && (inv.largeIconHeight > 0))
    {
        srcW = inv.largeIconWidth;
        srcH = inv.largeIconHeight;
        return inv.largeIcon;
    }
    if (inv.Icon != None)
    {
        srcW = 40;  // stock item Icon art inside its padded texture
        srcH = 35;
        return inv.Icon;
    }
    return None;
}

// The entry's name, with the rounds left for an ammo type.
function string EntryName(int i)
{
    if (entryLabel[i] != "")
        return entryLabel[i];
    if (Augmentation(entryActor[i]) != None)
        return Augmentation(entryActor[i]).AugmentationName;
    if (Ammo(entryActor[i]) != None)
        return Ammo(entryActor[i]).ItemName $ " (" $ Ammo(entryActor[i]).AmmoAmount $ ")";
    if (Inventory(entryActor[i]) != None)
        return Inventory(entryActor[i]).ItemName;
    return "";
}

event DrawWindow(GC gc)
{
    local Texture tex;
    local float x0, y0, w, h, cw, cx, srcW, srcH, scale, dw, dh;
    local int i;
    local Color c;

    Super.DrawWindow(gc);

    if (!bOpen || (numEntries < 2))
        return;

    cw = Cell;
    if (entryClass[0] != None)
        cw = TextCell;
    w = numEntries * cw + Pad * 2;
    h = Cell + Pad * 2;
    x0 = width - w - Pad;
    y0 = height - BeltHeight - h - Pad;

    // backdrop in the HUD theme
    gc.SetStyle(backgroundDrawStyle);
    gc.SetTileColor(colBackground);
    gc.DrawPattern(x0, y0, w, h, 0, 0, Texture'Solid');

    for (i = 0; i < numEntries; i++)
    {
        cx = x0 + Pad + i * cw;
        tex = EntryIcon(i, srcW, srcH);
        if (tex != None)
        {
            scale = IconSize / FMax(srcW, srcH);
            dw = srcW * scale;
            dh = srcH * scale;
            gc.SetStyle(DSTY_Masked);
            gc.SetTileColor(MakeColor(255, 255, 255, 255));
            gc.DrawStretchedTexture(cx + (cw - dw) * 0.5, y0 + Pad + (Cell - dh) * 0.5,
                                    dw, dh, 0, 0, srcW, srcH, tex);
        }
        else if (entryLabel[i] != "")
        {
            c = colText;
            c.A = 255;
            gc.SetFont(Font'DeusExUI.FontMenuSmall');
            gc.SetStyle(DSTY_Normal);
            gc.SetTextColor(c);
            gc.SetAlignments(HALIGN_Center, VALIGN_Center);
            gc.DrawText(cx, y0 + Pad, cw, Cell, entryLabel[i]);
        }

        if (i == highlight)
        {
            c = colBorder;
            c.A = 255;
            gc.SetStyle(DSTY_Normal);
            gc.SetTileColor(c);
            gc.DrawBox(cx, y0 + Pad, cw, Cell, 0, 0, 2, Texture'Solid');
        }
    }

    // the highlighted entry's name above the strip
    if ((highlight >= 0) && (highlight < numEntries) && (entryClass[highlight] == None))
    {
        c = colText;
        c.A = 255;
        gc.SetFont(Font'DeusExUI.FontMenuSmall');
        gc.SetStyle(DSTY_Normal);
        gc.SetTextColor(c);
        gc.SetAlignments(HALIGN_Right, VALIGN_Top);
        gc.DrawText(x0 - 200, y0 - NameHeight - 2, w + 200, NameHeight, EntryName(highlight));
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
