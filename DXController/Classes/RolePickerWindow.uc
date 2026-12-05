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
//   R3 (ThrowSlot)  as a D-pad tap, for the one-shots  one-shots: draw it
//                   (QuickGrenade); firing throws it
//   Triangle        heal (QuickHealTap)                consumables: a tap uses
//                                                      it
//   Square (Ammo)   reload                             the held gun's ammo:
//                                                      load it
//   L3 (GearSlot)   switch L3's toggle (ToggleGear)    augmentations you can
//                                                      switch, charged gear:
//                                                      make it L3's toggle
//   Touchpad        quick save; held, quick load       none
//   Square, on a    interact; held, carry the body     none
//   body or weapon  or swap the weapon
//   (InteractSlot)
//
// The slot numbers past the belt's 0-9 name each list; HUDObjectBelt owns
// the ones it builds, SaveSlot and InteractSlot are this class's.
// DrawWindow only reads.
//=============================================================================
class RolePickerWindow extends HUDBaseWindow;

const HoldSeconds      = 0.3;
const DoubleTapSeconds = 0.25;
// The strip is drawn as a second HUD belt: HUDObjectBelt's frame and
// HUDObjectSlot's cells, at their sizes.
const BeltHeight       = 69.0;  // HUDObjectBelt's height, the strip sits above it
const SlotX            = 10.0;  // the first cell's place in the belt frame
const SlotY            = 6.0;
const SlotW            = 51.0;  // one HUDObjectSlot
const SlotH            = 54.0;
const IconX            = 1.0;   // the icon's place in a cell
const IconY            = 3.0;
const IconW            = 42.0;
const IconH            = 37.0;
const FrameExtra       = 37.0;  // the frame's width past its cells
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

// The strip's entries: inventory items and augmentations.
var transient Actor   entryActor[12];
var transient int     numEntries;

// HUDObjectSlot's selection border, copied on the first draw.
var transient Texture highlightBorders[9];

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
    else if (slot == belt.GearSlot())
        belt.ToggleGear(p);
    else if (slot == belt.AmmoSlot())
        p.ReloadWeapon();
    else if (slot == belt.ConsumeSlot())
        p.QuickHealTap();
    else
        TapBeltSlot(p, belt, key, slot);
}

// A D-pad or R3 tap: a second tap of the same button within
// DoubleTapSeconds holsters; else, when the item in hand or being drawn is
// in the role's group, the role's next tap weapon
// (HUDObjectBelt.NextInRole); else the slot, as the binding would, or for
// R3 the one-shot it holds (QuickGrenade). R3 only draws: firing throws.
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
    if ((item == None) && (slot == belt.ThrowSlot()))
    {
        item = belt.QuickGrenade(p);
        if (item == None)
            p.ClientMessage("Nothing to throw");
        if ((item == None) || (item == p.inHandPending))
            return;
    }
    if (item != None)
        DrawItem(p, belt, item);
    else
        p.ActivateBelt(slot);
}

// Letting go on the strip's entry i.
function ApplyPick(DeusExPlayer p, HUDObjectBelt belt, int slot, int i)
{
    local Inventory item;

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
    else if (slot == belt.ConsumeSlot())
        belt.pickedConsumable = item;       // a Triangle tap uses it from now on
    else
    {
        if (slot == belt.ThrowSlot())
            belt.lastGrenade = item;        // R3 draws it from now on
        if ((p.CarriedDecoration == None) && (item != p.inHandPending))
            DrawItem(p, belt, item);
    }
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
        entryActor[i] = None;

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

// The entry the strip starts on: the current choice for slot.
function int StartEntry(DeusExPlayer p, HUDObjectBelt belt, int slot)
{
    local Actor chosen;
    local DeusExWeapon w;
    local int i;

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
// and Square, on the right, use the left stick; the D-pad and L3, on the
// left, use the right stick (ControllerConsole routes the axes).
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

// The entry's icon and its art size, or None.
// The entry's icon and the part of its texture to draw: an item's belt
// icon cropped as HUDObjectSlot draws it, an augmentation's icon
// stretched over the cell as the pad row's L3 cell does.
function Texture EntryIcon(int i, out float srcW, out float srcH)
{
    local Inventory inv;
    local Augmentation aug;

    aug = Augmentation(entryActor[i]);
    if (aug != None)
    {
        srcW = aug.IconWidth;
        srcH = aug.IconHeight;
        if ((aug.icon != None) && (srcW > 0) && (srcH > 0))
            return aug.icon;
        return None;
    }
    inv = Inventory(entryActor[i]);
    if ((inv == None) || (inv.Icon == None))
        return None;
    srcW = IconW;
    srcH = IconH;
    return inv.Icon;
}

// The entry's name, with the rounds left for an ammo type.
function string EntryName(int i)
{
    if (Augmentation(entryActor[i]) != None)
        return Augmentation(entryActor[i]).AugmentationName;
    if (Ammo(entryActor[i]) != None)
        return Ammo(entryActor[i]).ItemName $ " (" $ Ammo(entryActor[i]).AmmoAmount $ ")";
    if (Inventory(entryActor[i]) != None)
        return Inventory(entryActor[i]).ItemName;
    return "";
}

// The label under the icon: the belt's BeltDescription, or an
// augmentation's F-key.
function string EntryLabel(int i)
{
    local Augmentation aug;

    aug = Augmentation(entryActor[i]);
    if (aug != None)
    {
        if (aug.HotKeyNum > 0)
            return "F" $ aug.HotKeyNum;
        return "";
    }
    if (Inventory(entryActor[i]) != None)
        return Inventory(entryActor[i]).BeltDescription;
    return "";
}

// The text over the icon's foot, as HUDObjectSlot.UpdateItemText words it:
// a gun's loaded ammo, a grenade's count, a pickup's copies; an ammo
// type's rounds.
function string EntryCount(int i)
{
    local DeusExWeapon w;
    local DeusExPickup pickup;
    local string text;

    w = DeusExWeapon(entryActor[i]);
    if (w != None)
    {
        if ((w.AmmoName != class'AmmoNone') && !w.bHandToHand && (w.ReloadCount != 0) && (w.AmmoType != None))
            text = w.AmmoType.beltDescription;
        if ((w.IsA('WeaponNanoVirusGrenade') || w.IsA('WeaponGasGrenade') ||
             w.IsA('WeaponEMPGrenade') || w.IsA('WeaponLAM')) &&
            (w.AmmoType != None) && (w.AmmoType.AmmoAmount > 1))
            text = class'HUDObjectSlot'.default.CountLabel @ w.AmmoType.AmmoAmount;
        return text;
    }
    if (Ammo(entryActor[i]) != None)
        return string(Ammo(entryActor[i]).AmmoAmount);
    pickup = DeusExPickup(entryActor[i]);
    if ((pickup != None) && !pickup.IsA('NanoKeyRing') && (pickup.NumCopies > 1))
        return pickup.CountLabel @ pickup.NumCopies;
    return "";
}

// HUDObjectBelt's frame around inner pixels of cells: its background end
// caps, then its three border pieces, the middle one repeated past 512.
function DrawFrame(GC gc, float x0, float y0, float inner)
{
    local float total, x;

    gc.SetStyle(backgroundDrawStyle);
    gc.SetTileColor(colBackground);
    gc.DrawTexture(x0 + 2, y0 + SlotY, 9, SlotH, 0, 0, Texture'DeusExUI.UserInterface.HUDObjectBeltBackground_Left');
    gc.DrawTexture(x0 + SlotX + inner, y0 + SlotY, 8, SlotH, 0, 0, Texture'DeusExUI.UserInterface.HUDObjectBeltBackground_Right');

    if (!bDrawBorder)
        return;
    gc.SetStyle(borderDrawStyle);
    gc.SetTileColor(colBorder);
    total = inner + 8;
    gc.DrawTexture(x0, y0, FMin(total, 256), BeltHeight, 0, 0, Texture'DeusExUI.UserInterface.HUDObjectBeltBorder_1');
    for (x = 256; x < total; x += 256)
        gc.DrawTexture(x0 + x, y0, FMin(total - x, 256), BeltHeight, 0, 0, Texture'DeusExUI.UserInterface.HUDObjectBeltBorder_2');
    gc.DrawTexture(x0 + total, y0, 29, BeltHeight, 0, 0, Texture'DeusExUI.UserInterface.HUDObjectBeltBorder_3');
}

// One entry as a HUDObjectSlot: the cell background, the belt's darker
// fill under the item in hand, the icon, its label and count, and the
// slot's selection border on the highlighted entry.
function DrawEntry(GC gc, int i, float cx, float cy)
{
    local Texture tex;
    local float srcW, srcH;
    local Color c;
    local string text;
    local int j;
    local DeusExPlayer p;

    gc.SetStyle(backgroundDrawStyle);
    gc.SetTileColor(colBackground);
    gc.DrawTexture(cx, cy, SlotW, SlotH, 0, 0, Texture'DeusExUI.UserInterface.HUDObjectBeltBackground_Cell');

    p = GetPlayer();
    if ((p != None) && (entryActor[i] != None) && (entryActor[i] == p.inHand))
    {
        c.R = colBackground.R / 2;
        c.G = colBackground.G / 2;
        c.B = colBackground.B / 2;
        gc.SetStyle(DSTY_Translucent);
        gc.SetTileColor(c);
        gc.DrawPattern(cx + IconX, cy + IconY, IconW, IconH, 0, 0, Texture'Solid');
    }

    // an augmentation's icon is translucent, as the HUD's active
    // augmentations draw it (HUDActiveItemBase): its dark backdrop adds
    // nothing; an item's icon is masked, as the belt draws it
    tex = EntryIcon(i, srcW, srcH);
    if (tex != None)
    {
        if (Augmentation(entryActor[i]) != None)
            gc.SetStyle(DSTY_Translucent);
        else
            gc.SetStyle(DSTY_Masked);
        gc.SetTileColorRGB(255, 255, 255);
        gc.DrawStretchedTexture(cx + IconX, cy + IconY, IconW, IconH, 0, 0, srcW, srcH, tex);
    }

    gc.SetFont(Font'DeusExUI.FontTiny');
    gc.SetAlignments(HALIGN_Center, VALIGN_Center);
    gc.EnableWordWrap(false);
    gc.SetTextColor(colText);
    gc.DrawText(cx + 1, cy + 42, 42, 7, EntryLabel(i));
    text = EntryCount(i);
    if (text != "")
        gc.DrawText(cx + IconX, cy + IconY + IconH - 8, IconW, 8, text);

    if (i == highlight)
    {
        if (highlightBorders[0] == None)
            for (j = 0; j < 9; j++)
                highlightBorders[j] = class'HUDObjectSlot'.default.texBorders[j];
        gc.SetStyle(DSTY_Masked);
        gc.SetTileColor(class'HUDObjectSlot'.default.colSelectionBorder);
        gc.DrawBorders(cx + IconX - 1, cy + IconY - 1,
                       class'HUDObjectSlot'.default.borderWidth, class'HUDObjectSlot'.default.borderHeight,
                       0, 0, 0, 0, highlightBorders);
    }
}

event DrawWindow(GC gc)
{
    local float x0, y0, inner;
    local int i;
    local Color c;

    Super.DrawWindow(gc);

    if (!bOpen || (numEntries < 2))
        return;

    // a second belt, right-aligned on top of HUDObjectBelt's
    inner = numEntries * SlotW;
    x0 = width - inner - FrameExtra;
    y0 = height - BeltHeight * 2;
    DrawFrame(gc, x0, y0, inner);

    for (i = 0; i < numEntries; i++)
        DrawEntry(gc, i, x0 + SlotX + i * SlotW, y0 + SlotY);

    // the highlighted entry's name above the strip
    if ((highlight >= 0) && (highlight < numEntries))
    {
        c = colText;
        c.A = 255;
        gc.SetFont(Font'DeusExUI.FontMenuSmall');
        gc.SetStyle(DSTY_Normal);
        gc.SetTextColor(c);
        gc.SetAlignments(HALIGN_Right, VALIGN_Top);
        gc.DrawText(x0 - 200, y0 - NameHeight + 2, inner + SlotX + 8 + 200, NameHeight, EntryName(highlight));
    }
}
