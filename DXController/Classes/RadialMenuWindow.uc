//=============================================================================
// RadialMenuWindow — gamepad weapon / aug wheel.
//
// Rendered as a sibling of `hud` in the root-window tree. Does NOT push
// onto the window stack (a pushed UI window would cause Extension.InputExt
// to synthesise a release on the held trigger button, immediately closing
// the wheel — see CLAUDE.md "Input flow" section).
//
// State machine:
//   - bOpen = false : window invisible, ticks idle.
//   - Open(WM_Weapon)   : show the weapon wheel.
//   - Open(WM_Aug)      : show the aug wheel.
//   - UpdateStick(x, y) : called every right-stick axis event while open.
//   - Close(bApply)     : dispatch selection at button-release time, hide
//                         immediately. bOpen becomes false right away.
//=============================================================================
class RadialMenuWindow extends HUDBaseWindow;

// Wheel mode values; matches the spec's EWheelMode.
const WM_None      = 0;
const WM_Weapon    = 1;
const WM_Aug       = 2;
const WM_BeltAssign = 3;
// Controller merge: the curated tools and consumables page, reached by
// tapping L1 while the weapon wheel is open
const WM_Tools     = 4;

// Controller merge: a Triangle press opens the weapon wheel at once; a
// release sooner than this (in the game's speed before the wheel slowed
// it) with nothing highlighted is a tap, which draws the previous weapon
// instead. R2 past this pressure
// confirms a latched wheel; it mirrors DeusExPlayer.GamepadTriggerThreshold,
// which UnrealScript can't read from another class.
const TriangleHoldSeconds     = 0.3;
const ConfirmTriggerThreshold = 0.3;

const StickDeadzone     = 10.0;     // near-zero: the launcher's gamepad backend already applies the user's stick deadzone. Keeping a large gate here locked out low-sensitivity players whose full deflection never crossed it.
const DegreesPerRadian  = 57.2957795;
const ViewLockGrace     = 0.3;     // seconds after close where RS still swallowed
const FocusGrace        = 0.4;      // seconds after stick recentres where Close still dispatches last-focused slot

const WheelRadius      = 130.0;   // pixels from screen-centre to each icon's centre
const IconSize         = 48.0;    // base icon edge length, pixels
const NumberRadius     = 90.0;    // distance from centre to each slot-number label
const PlateDiameter    = 360.0;   // backplate draw size, pixels (encloses the icon ring)
const PlateTexSize     = 1024.0;  // WheelPlate source texture edge length
const WedgeTexSize     = 1024.0;  // Wedge0..9 source texture edge length (matches the plate)

// Per-slot highlight wedge textures, indexed by slot 0..9. Populated
// from defaultproperties (the `wedgeTex(i)=Texture'...'` literal makes
// the texture name resolvable in the pass-2 DXController compile and
// avoids a 10-way switch at draw time).
var Texture wedgeTex[10];

var bool  bOpen;
var bool  bSticky;
var Inventory sourceItem;
var Window    stickySourceScreen;  // the persona screen the wheel was opened from
var int   mode;            // WM_None | WM_Weapon | WM_Aug | WM_BeltAssign
var float stickX, stickY;  // latest right-stick sample, -1000..1000
var int   highlightedSlot; // 0..9 or -1 if in deadzone / wheel closed
var Augmentation augSlots[10];  // null where slot is empty
var Color colAugActive;
var Color colAugInactive;
// 0..1 brightness scale for the slice glow. DSTY_Translucent ignores
// the colour's alpha, so we dim by scaling colBorder's R/G/B instead.
var float HighlightIntensity;

// Level.TimeSeconds value until which RS axis events should still be
// swallowed after the wheel has closed. Prevents the camera from jerking
// when the user releases LB/RB before re-centring the right stick.
var float viewLockUntil;

// Sticky version of highlightedSlot used by Close's grace fallback.
// Updated in UpdateStick whenever the stick is on a real segment;
// retains its value when the stick re-enters the deadzone so the
// most recently focused slot can still be dispatched if the button
// is released within FocusGrace.
var int   lastFocusedSlot;
// Level.TimeSeconds at which highlightedSlot most recently transitioned
// from a real slot back to -1 (deadzone). 0 means the grace clock has
// never started this open-cycle.
var float lastFocusTime;

// Diagnostic: set by Open, cleared by the next DrawWindow, so the root
// child order is logged once at paint time as well as at Open.
var bool  bLogOrderOnDraw;

// Controller merge: the weapon, tools and augmentation wheels slow game time while
// open; the level's speed before opening, restored on every close
var bool  bSlowed;
var float savedDilation;

// Controller merge: the weapon wheel latches open on a Triangle press and
// stays open while it is held: the right stick points, and the highlight
// stays on the last entry pointed at. Releasing the hold, Cross or R2
// confirms; Circle cancels (ControllerConsole). A confirm with nothing
// highlighted closes without a change. bLatched marks that mode.
// bRTWaitRelease keeps R2 from confirming, or firing after a confirm,
// until it has been released once.
var bool  bLatched;
var bool  bRTWaitRelease;
var bool  bTriangleDown;
var float triangleDownTime;

// Controller merge: an ammo type picked with Square on the weapon page,
// loaded when the wheel closes on that gun
var DeusExWeapon chosenAmmoWeapon;
var int   chosenAmmoIndex;

function Open(int newMode, optional Inventory item, optional bool bStickyMode, optional Window sourceScreen)
{
    if (bOpen)
        return;
    bOpen = true;
    bLatched = false;
    mode = newMode;
    stickX = 0.0;
    stickY = 0.0;
    highlightedSlot = -1;
    lastFocusedSlot = -1;
    lastFocusTime = 0.0;
    bSticky = bStickyMode;
    sourceItem = item;
    stickySourceScreen = sourceScreen;

    // Draw above any pushed UI. The wheel is a persistent InitWindow-time
    // child of the root, so a later-pushed persona screen — e.g. the
    // inventory screen behind a belt-assign wheel — renders on top of it
    // unless we raise. Without this the backplate is occluded and
    // the wheel ghosts through the screen's translucent background. Same
    // pattern as OnScreenKeyboardWindow.Open and the focus/hint overlays.
    Raise();
    LogRootOrder("open");
    bLogOrderOnDraw = true;

    if (mode == WM_Aug)
        PopulateAugSlots();
    if (mode == WM_Tools)
        BuildTools();
    if (mode == WM_Weapon || mode == WM_Tools || mode == WM_Aug)
        SlowTime();
    chosenAmmoWeapon = None;
    class'DXControllerDebug'.static.NavLog("DXC-WHEEL OPEN mode=" $ string(newMode));
}

// ----------------------------------------------------------------------
// Controller merge: curated wheels
// ----------------------------------------------------------------------

// Triangle pressed in play: open the weapon wheel at once and start timing
// the press, so its release can tell a tap from a hold.
function BeginTriangleHold()
{
    if (bOpen || player == None)
        return;
    bTriangleDown = true;
    triangleDownTime = player.Level.TimeSeconds;
    OpenLatched();
}

// Triangle released. A release with an entry highlighted equips it; one
// with nothing highlighted closes without a change. Returns True when the
// release was a tap (sooner than TriangleHoldSeconds, nothing highlighted),
// so the console draws the previous weapon. A wheel Circle already closed
// returns False.
function bool EndTriangleHold()
{
    local float held;

    if (!bTriangleDown)
        return false;
    bTriangleDown = false;
    if (!bOpen || !bLatched || player == None)
        return false;
    if (highlightedSlot >= 0)
    {
        Close(true);
        return false;
    }
    // Level.TimeSeconds runs slowed while the wheel is open; measure the
    // press at the speed the game ran before it opened
    held = player.Level.TimeSeconds - triangleDownTime;
    if (bSlowed && player.Level.TimeDilation > 0.0)
        held *= savedDilation / player.Level.TimeDilation;
    Close(false);
    return held < TriangleHoldSeconds;
}

function CancelTriangleHold()
{
    bTriangleDown = false;
}

// Opens the weapon wheel latched. A trigger already held for firing stops
// firing and has to be released before it can confirm.
function OpenLatched()
{
    if (player == None)
        return;
    bRTWaitRelease = player.bGamepadRightTriggerHeld;
    if (bRTWaitRelease)
        player.OnGamepadRightTrigger(0.0);
    // Controller merge: with the curated belt every weapon is on the D-pad
    // and R3 (RolePickerWindow), so the wheel opens on items only; the
    // stock wheel (bStockWheel) keeps its weapon page
    if (ItemsOnly())
        Open(WM_Tools);
    else
        Open(WM_Weapon);
    bLatched = true;
}

// R2 axis while the wheel is latched or just confirmed. Returns True when
// the trigger is consumed: past the threshold it confirms once, and it
// stays consumed until released, so the confirm never fires the weapon.
function bool HandleConfirmTrigger(float value)
{
    if (bOpen && bLatched)
    {
        if (value < ConfirmTriggerThreshold)
            bRTWaitRelease = false;
        else if (!bRTWaitRelease)
        {
            bRTWaitRelease = true;
            Close(true);
        }
        return true;
    }
    if (bRTWaitRelease)
    {
        if (value < ConfirmTriggerThreshold)
            bRTWaitRelease = false;
        return true;
    }
    return false;
}

// Slows the level to HUDObjectBelt's WheelTimeScale (0.25 when unset).
// Single-player only; never stacks.
function SlowTime()
{
    local float scale;

    if (bSlowed || player == None || player.Level.NetMode != NM_Standalone)
        return;
    scale = class'HUDObjectBelt'.default.WheelTimeScale;
    if (scale <= 0.0)
        scale = 0.25;
    if (scale >= 1.0)
        return;
    savedDilation = player.Level.TimeDilation;
    player.Level.TimeDilation = savedDilation * scale;
    bSlowed = true;
}

function RestoreTime()
{
    if (!bSlowed)
        return;
    bSlowed = false;
    if (player != None)
        player.Level.TimeDilation = savedDilation;
}

function HUDObjectBelt GetBelt()
{
    local DeusExRootWindow root;

    root = DeusExRootWindow(GetRootWindow());
    if (root == None || root.hud == None)
        return None;
    return root.hud.belt;
}

function BuildTools()
{
    local HUDObjectBelt belt;

    belt = GetBelt();
    if (belt != None && player != None)
        belt.BuildToolList(player);
}

// The item under the highlight on the weapon or tools page, or None.
// Slot 0 of the weapon page is the nanokey ring's and never counts.
function Inventory HighlightedItem()
{
    local HUDObjectBelt belt;

    if (highlightedSlot < 0)
        return None;
    belt = GetBelt();
    if (belt == None)
        return None;
    if (mode == WM_Weapon && highlightedSlot > 0)
        return belt.objects[highlightedSlot].GetItem();
    if (mode == WM_Tools)
        return belt.toolItems[highlightedSlot];
    return None;
}

// L1 tapped while the weapon wheel is open: swap between the weapon and
// tools pages. The highlight resets so a stale slot isn't dispatched.
// The R1 wheel holds items only: the belt is curated, so the D-pad and R3
// reach every weapon.
function bool ItemsOnly()
{
    local HUDObjectBelt belt;

    belt = GetBelt();
    return (belt != None) && belt.IsCurated();
}

function FlipPage()
{
    if (!bOpen || bSticky || ItemsOnly())
        return;
    if (mode == WM_Weapon)
    {
        mode = WM_Tools;
        BuildTools();
    }
    else if (mode == WM_Tools)
        mode = WM_Weapon;
    else
        return;
    chosenAmmoWeapon = None;
    highlightedSlot = -1;
    lastFocusedSlot = -1;
    lastFocusTime = 0.0;
    class'DXControllerDebug'.static.NavLog("DXC-WHEEL FLIP mode=" $ string(mode));
}

// Controller merge: items the tools page uses without putting them in
// hand, by the inventory screen's rule for Use: stackable activatable
// pickups (cells, food, drink, flares) and charged gear (armour, camo,
// goggles, hazmat suit, rebreather). Binoculars and multitools go in hand.
function bool UsesInPlace(Inventory inv)
{
    local DeusExPickup pk;

    pk = DeusExPickup(inv);
    return ((pk != None && pk.bActivatable && pk.bCanHaveMultipleCopies)
            || ChargedPickup(inv) != None);
}

// Square or the D-pad on the weapon page: step the highlighted gun to its
// next ammo type with rounds (bBack: the previous one), any type including
// explosives, since this is a manual choice. Applied when the wheel closes
// on that gun.
function CycleHighlightedAmmo(optional bool bBack)
{
    local HUDObjectBelt belt;
    local DeusExWeapon w;
    local int cur, i, n, k, count;

    if (mode != WM_Weapon || highlightedSlot <= 0)
        return;
    belt = GetBelt();
    if (belt != None)
        w = DeusExWeapon(belt.objects[highlightedSlot].GetItem());
    if (w == None)
        return;

    cur = -1;
    if (w == chosenAmmoWeapon)
        cur = chosenAmmoIndex;
    else
        for (i = 0; i < ArrayCount(w.AmmoNames); i++)
            if (w.AmmoNames[i] != None && w.AmmoNames[i] == w.AmmoName)
                cur = i;
    if (cur < 0)
        return;

    count = ArrayCount(w.AmmoNames);
    for (n = 1; n < count; n++)
    {
        if (bBack)
            k = (cur - n + count) % count;
        else
            k = (cur + n) % count;
        if (w.AmmoNames[k] != None && w.AmmoAvailable(k) > 0)
        {
            chosenAmmoWeapon = w;
            chosenAmmoIndex = k;
            PlaySound(Sound'Menu_Press', 0.25);
            return;
        }
    }
}

// Right-stick click while the wheel is open: pin or unpin the
// highlighted item's type.
function TogglePinHighlighted()
{
    local Inventory inv;
    local bool bNow;

    inv = HighlightedItem();
    if (inv == None)
        return;
    bNow = class'HUDObjectBelt'.static.TogglePin(inv);
    class'DXControllerDebug'.static.NavLog("DXC-WHEEL PIN item=" $ string(inv.Class)
        $ " pinned=" $ string(bNow));
}

// Diagnostic (bNavDebugLog): dump the root's direct children top-down.
// The wheel must be the first entry to paint above a pushed persona
// screen. `*` marks this window.
function LogRootOrder(string when)
{
    local Window w, root;
    local string line;
    local int n;

    root = GetParent();
    if (root == None)
        return;
    w = root.GetTopChild();
    while (w != None && n < 16)
    {
        if (line != "")
            line = line $ " > ";
        line = line $ string(w.Class);
        if (w == Self)
            line = line $ "*";
        if (!w.IsVisible())
            line = line $ "(hidden)";
        w = w.GetLowerSibling();
        n++;
    }
    class'DXControllerDebug'.static.NavLog("DXC-WHEEL ZORDER " $ when $ " top>bottom: " $ line);
}

function PopulateAugSlots()
{
    local Augmentation aug;
    local int i, idx;

    // Clear the cache.
    for (i = 0; i < 10; i++)
        augSlots[i] = None;
    i = 0;

    if (player == None || player.AugmentationSystem == None)
        return;

    // Controller merge: installed augs that can be toggled, packed from
    // slot 0 in hotkey order (F3 first), so the wheel holds only what
    // can be picked. Each slot is labelled with its aug's F-key.
    // HotKeyNum 3..12 is the activatable range.
    for (idx = 3; idx <= 12; idx++)
    {
        aug = player.AugmentationSystem.FirstAug;
        while (aug != None)
        {
            if (aug.bHasIt && !aug.bAlwaysActive && aug.HotKeyNum == idx && i < 10)
            {
                augSlots[i] = aug;
                i++;
            }
            aug = aug.next;
        }
    }
}

function Close(bool bApply)
{
    local DeusExRootWindow root;
    local HUDObjectBelt belt;
    local Inventory inv;
    local Augmentation aug;
    local PersonaScreenInventory invScreen;
    local string actionLog;

    if (!bOpen)
        return;

    // Controller merge: back to normal speed before anything else, so the
    // view-lock grace below is measured in normal time
    RestoreTime();

    actionLog = "cancel";

    // If a non-HUD window is on top at close time, the close was triggered
    // by Extension.InputExt's synthesised release (UI took focus mid-hold).
    // Demote to cancel so we don't accidentally equip/toggle.
    if (bApply)
    {
        root = DeusExRootWindow(GetRootWindow());
        if (root != None && root.GetTopWindow() != None)
        {
            if (bSticky && root.GetTopWindow() == stickySourceScreen)
            {
                // Source screen is the top window — expected for sticky mode. Don't demote.
            }
            else
            {
                bApply = false;
                actionLog = "cancel-ui";
            }
        }
    }

    // Controller merge: a latched wheel confirms the last slot pointed at,
    // however long ago the stick returned to centre
    if (bLatched && bApply && highlightedSlot < 0 && lastFocusedSlot >= 0)
        highlightedSlot = lastFocusedSlot;

    // Grace fallback: if the stick is in the deadzone at close time but
    // a slot was recently focused, dispatch that slot. Covers the
    // recentre-then-release muscle pattern.
    if (!bSticky && bApply && highlightedSlot < 0 && lastFocusedSlot >= 0 && player != None
        && (player.Level.TimeSeconds - lastFocusTime) < FocusGrace)
    {
        highlightedSlot = lastFocusedSlot;
    }

    if (bApply && highlightedSlot >= 0)
    {
        if (mode == WM_Weapon)
        {
            root = DeusExRootWindow(GetRootWindow());
            if (root != None && root.hud != None && root.hud.belt != None && player != None)
            {
                belt = root.hud.belt;
                // Controller merge: slot 0 of the weapon page is Holster; an
                // empty slot changes nothing, so a stray flick early in the
                // game doesn't put the gun away
                inv = belt.objects[highlightedSlot].GetItem();
                if (highlightedSlot == 0)
                {
                    player.PutInHand(None);
                    actionLog = "holster";
                }
                else if (inv != None)
                {
                    player.ActivateBelt(highlightedSlot);
                    actionLog = "equip";
                    if (inv == chosenAmmoWeapon
                        && chosenAmmoWeapon.AmmoNames[chosenAmmoIndex] != chosenAmmoWeapon.AmmoName)
                    {
                        if (player.inHand == chosenAmmoWeapon && !player.bInHandTransition)
                            chosenAmmoWeapon.LoadAmmo(chosenAmmoIndex);
                        else
                            belt.QueueAmmoLoad(player, chosenAmmoWeapon, chosenAmmoIndex);
                        actionLog = "equip+ammo:" $ string(chosenAmmoIndex);
                    }
                }
                else
                    actionLog = "empty-slot";
            }
        }
        else if (mode == WM_Tools)
        {
            inv = HighlightedItem();
            if (inv != None && player != None)
            {
                // A medkit heals at once: one kit on the worst body part
                if (inv.IsA('MedKit'))
                {
                    if (player.QuickHeal())
                        actionLog = "quick-heal";
                    else
                        player.ClientMessage("Quick heal: no damage to treat");
                }
                else if (UsesInPlace(inv))
                {
                    // Used where it is, as the inventory screen's Use does,
                    // so the weapon in hand stays
                    if (player.inHandPending == inv)
                        player.SetInHandPending(None);
                    inv.Activate();
                    actionLog = "use-in-place";
                }
                else
                {
                    player.PutInHand(inv);
                    actionLog = "use-tool";
                }
            }
        }
        else if (mode == WM_Aug)
        {
            aug = augSlots[highlightedSlot];
            // Controller merge: switched through the belt, which remembers
            // it for an L1 tap (ControllerConsole.L1Tapped)
            if (aug != None && GetBelt() != None)
            {
                actionLog = "toggle";
                GetBelt().ToggleAug(aug);
            }
            else if (aug != None)
            {
                if (aug.IsActive())
                {
                    aug.Deactivate();
                    actionLog = "deactivate";
                }
                else
                {
                    aug.Activate();
                    actionLog = "activate";
                }
            }
        }
        else if (mode == WM_BeltAssign)
        {
            if (player != None && sourceItem != None)
            {
                // Assign through the inventory screen's belt helper, which
                // updates BOTH the real HUD belt (root.hud.belt — what the
                // wheel and the gameplay item bar read) and the screen's
                // local objBelt display copy, atomically. This is the same
                // path the drag-and-drop handler uses
                // (PersonaScreenInventory drop -> invBelt.AddObject).
                //
                // Do NOT call PersonaScreenInventory.CleanBelt() here: it
                // runs invBelt.hudBelt.ClearBelt() (emptying the real HUD
                // belt) but only repopulates the local objBelt copy, so the
                // gameplay belt and the weapon wheel are left permanently
                // empty while the inventory screen's own bar still looks
                // correct (it rebuilds from item flags on open). CleanBelt
                // is only "safe" in stock because its sole SP caller,
                // RefreshWindow, is dead under NM_Standalone.
                invScreen = PersonaScreenInventory(stickySourceScreen);
                if (invScreen != None && invScreen.invBelt != None)
                    invScreen.invBelt.AddObject(sourceItem, highlightedSlot);
                else
                    player.AddObjectToBelt(sourceItem, highlightedSlot, true);
                actionLog = "assign:" $ string(highlightedSlot);
            }
        }
    }

    class'DXControllerDebug'.static.NavLog("DXC-WHEEL CLOSE slot=" $ string(highlightedSlot)
        $ " action=" $ actionLog);

    bOpen = false;
    bLatched = false;
    highlightedSlot = -1;
    if (player != None)
        viewLockUntil = player.Level.TimeSeconds + ViewLockGrace;
}

// True while RS events should still bypass the camera-look binding —
// either the wheel is open, or we're inside the post-close grace window.
function bool IsViewLocked()
{
    if (bOpen)
        return true;
    if (player != None && player.Level.TimeSeconds < viewLockUntil)
        return true;
    return false;
}

// Returns angle in degrees clockwise from "up", 0..360.
// Shim sends raw axis: y > 0 = stick up (physical), y < 0 = stick down.
// (User.ini's `JoyY ... INVERT=-1` flips this only for the camera-look
// binding path; the raw axis we receive here is uninverted.)
function float ComputeAngleDegrees(float x, float y)
{
    local float angle;
    if (Abs(y) < 0.001)
    {
        if (x >= 0) return 90.0;
        return 270.0;
    }
    // Shim sends raw axis: y > 0 = stick up (physical), y < 0 = stick down.
    // (User.ini's `JoyY ... INVERT=-1` flips this only for the camera-look
    // binding path; the raw axis we receive here is uninverted.)
    angle = Atan(x / y) * DegreesPerRadian;
    if (y < 0)
        angle += 180.0;         // stick pushed down
    else if (angle < 0)
        angle += 360.0;         // stick in upper-left quadrant
    return angle;
}

function UpdateStick(float x, float y)
{
    local float mag, angle;
    local int   slot, oldSlot;

    stickX = x;
    stickY = y;

    if (!bOpen)
        return;

    oldSlot = highlightedSlot;

    mag = Sqrt(x*x + y*y);
    if (mag < StickDeadzone)
    {
        // Controller merge: a latched wheel keeps the last slot pointed at
        if (!bLatched)
            highlightedSlot = -1;
    }
    else
    {
        angle = ComputeAngleDegrees(x, y);

        // Each segment is 36°; slot 0 is centred on 0°, so segment N
        // spans (N*36 - 18) .. (N*36 + 18). Add 18 before dividing to
        // collapse this to a plain integer divide.
        slot = int((angle + 18.0) / 36.0) % 10;
        highlightedSlot = slot;
    }

    if (highlightedSlot >= 0)
    {
        lastFocusedSlot = highlightedSlot;
    }

    // Controller merge: a detent as the highlight moves to a new slot
    if (highlightedSlot >= 0 && highlightedSlot != oldSlot && player != None)
        class'PadHaptics'.static.Feel(player, "ui_tick", 1.0);
    else if (oldSlot >= 0 && player != None)
    {
        // Transition from a real slot into the deadzone — start the
        // grace clock so Close can resurrect lastFocusedSlot if the
        // button is released soon after.
        lastFocusTime = player.Level.TimeSeconds;
    }

    if (highlightedSlot != oldSlot)
        class'DXControllerDebug'.static.NavLog("DXC-WHEEL HL slot=" $ string(highlightedSlot));
}

// Called by ControllerRootWindow.DescendantAdded when a screen gets
// pushed onto the stack. Cancels the wheel so the synthesised release
// (Extension.InputExt fires IST_Release for held keys when UI takes
// focus) doesn't commit an accidental equip/toggle. Replaces the
// per-tick RefreshHUDDisplay polling, which never fired in
// single-player (RefreshDisplay short-circuits on NM_Standalone).
function OnTopWindowPushed(Window pushed)
{
    if (!bOpen)
        return;

    // Sticky-mode source screens (Inventory's belt-assign wheel) are
    // expected — the source is exactly the window we want on top.
    if (bSticky && pushed == stickySourceScreen)
        return;

    class'DXControllerDebug'.static.NavLog(
        "DXC-WHEEL CANCEL reason=ui-takeover");
    Close(false);
}

// Called by ControllerRootWindow.PreTravelNotify when a ClientTravel
// has been scheduled. PreTravel fires synchronously inside the
// ClientTravel call — a full tick before DeusEx's Browse destroys and
// hard-deletes the player's Augmentation actors (PruneTravelActors →
// CleanupDestroyed) and LoadMap paints this window tree one last time
// for the loading screen. Nothing nulls window-held refs to deleted
// actors, so a wheel still open at that paint would dereference freed
// memory (GPF'd live: aug wheel held open through a map exit —
// aug.IsActive() / aug.AugmentationName on freed augSlots entries).
// Close without applying and drop every cached actor ref.
function OnPreTravel()
{
    local int i;

    Close(false);
    for (i = 0; i < 10; i++)
        augSlots[i] = None;
    sourceItem = None;
    stickySourceScreen = None;
}

event DrawWindow(GC gc)
{
    local int i;
    local float cx, cy;
    local Color tintWhite, tintAug;
    local DeusExRootWindow root;
    local HUDObjectBelt belt;
    local Inventory inv;
    local Augmentation aug;

    Super.DrawWindow(gc);

    if (!bOpen)
        return;

    root = DeusExRootWindow(GetRootWindow());
    if (root == None)
        return;

    if (bLogOrderOnDraw)
    {
        bLogOrderOnDraw = false;
        LogRootOrder("first-draw");
    }

    cx = width  * 0.5;
    cy = height * 0.5;

    DrawBackplate(gc, cx, cy);

    tintWhite = ColorAlpha(255, 255, 255, 255);

    // Highlight the selected slice (drawn AFTER the plate, BEFORE the
    // icons + numbers, so icons sit on top of the glow). Skipped in the
    // deadzone (highlightedSlot == -1).
    if (highlightedSlot >= 0)
        DrawHighlightSlice(gc, cx, cy, highlightedSlot);

    if (mode == WM_Weapon || mode == WM_BeltAssign)
    {
        if (root.hud == None || root.hud.belt == None)
            return;
        belt = root.hud.belt;
        for (i = 0; i < 10; i++)
        {
            inv = belt.objects[i].GetItem();
            if (mode == WM_Weapon && i == 0)
            {
                DrawHolsterSlot(gc, cx, cy);
                continue;
            }
            DrawSlot(gc, i, cx, cy, inv);
            DrawSlotNumber(gc, cx, cy, i, string(i));
            if (mode == WM_Weapon && i > 0 && class'HUDObjectBelt'.static.IsPinned(inv))
                DrawPinMark(gc, i, cx, cy);
            if (mode == WM_Weapon)
                DrawAmmoLabel(gc, i, cx, cy, DeusExWeapon(inv));
        }
    }
    else if (mode == WM_Tools)
    {
        if (root.hud == None || root.hud.belt == None)
            return;
        belt = root.hud.belt;
        for (i = 0; i < 10; i++)
        {
            inv = belt.toolItems[i];
            DrawSlot(gc, i, cx, cy, inv);
            if (class'HUDObjectBelt'.static.IsPinned(inv))
                DrawPinMark(gc, i, cx, cy);
        }
    }
    else if (mode == WM_Aug)
    {
        for (i = 0; i < 10; i++)
        {
            aug = augSlots[i];
            if (aug != None && aug.IsActive())
                tintAug = colAugActive;
            else
                tintAug = colAugInactive;
            DrawAugSlot(gc, i, cx, cy, aug, tintAug);
            if (aug != None)
                DrawSlotNumber(gc, cx, cy, i, "F" $ string(aug.HotKeyNum));
        }
    }

    DrawCentreReadout(gc, cx, cy, tintWhite);
}

// Belt-style backplate behind the wheel. The WheelPlate texture bakes
// ten framed wedge cells (belt luminances: fill 50, frame 75) plus the
// centre readout plate; everywhere else is keyed (palette index 0,
// black — a translucent draw adds the key colour, so it must be black).
// Drawn with the inherited backgroundDrawStyle, tinted with the HUD
// theme's background colour — additive translucent by default, masked
// opaque when the player turns HUD translucency off.
//
// Sticky mode opens over a persona screen, whose bright background an
// additive plate cannot cover — the screen reads as if it were drawn on
// top of the wheel. Darken the plate's own footprint first with WheelVeil
// (DSTY_Modulated, x0.25 inside the cells, identity elsewhere). Skipped
// in gameplay, where the additive plate over the dark scene is the
// intended look, and when the plate is masked (it covers outright).
function DrawBackplate(GC gc, float cx, float cy)
{
    if (bSticky && backgroundDrawStyle == DSTY_Translucent)
    {
        gc.SetStyle(DSTY_Modulated);
        gc.DrawStretchedTexture(cx - PlateDiameter * 0.5, cy - PlateDiameter * 0.5,
                                PlateDiameter, PlateDiameter,
                                0, 0, PlateTexSize, PlateTexSize,
                                Texture'DXController.WheelVeil');
    }

    gc.SetStyle(backgroundDrawStyle);
    gc.SetTileColor(colBackground);
    gc.DrawStretchedTexture(cx - PlateDiameter * 0.5, cy - PlateDiameter * 0.5,
                            PlateDiameter, PlateDiameter,
                            0, 0, PlateTexSize, PlateTexSize,
                            Texture'DXController.WheelPlate');
}

function DrawSlot(GC gc, int slotIdx, float cx, float cy, Inventory inv)
{
    local float angleDeg, angleRad;
    local float sx, sy;
    local Texture tex;
    local float srcW, srcH;

    angleDeg = slotIdx * 36.0;
    angleRad = angleDeg / DegreesPerRadian;
    sx = cx + WheelRadius * Sin(angleRad);
    sy = cy - WheelRadius * Cos(angleRad);

    if (inv != None)
    {
        // Prefer the large icon — the wheel slot is ~48 px, so the
        // large art downscales crisply rather than upscaling soft.
        // Mirror the stock persona inventory screen's choice.
        if (inv.largeIcon != None && inv.largeIconWidth > 0 && inv.largeIconHeight > 0)
        {
            tex  = inv.largeIcon;
            srcW = inv.largeIconWidth;
            srcH = inv.largeIconHeight;
        }
        else if (inv.Icon != None)
        {
            tex  = inv.Icon;
            // Stock weapon `Icon` art is 40x35 inside a padded texture.
            srcW = 40;
            srcH = 35;
        }

        if (tex != None)
            DrawIconCentered(gc, sx, sy, tex, srcW, srcH,
                             ColorAlpha(255, 255, 255, 255));
        else
            DrawEmptyMark(gc, sx, sy);
    }
    else
    {
        DrawEmptyMark(gc, sx, sy);
    }
}

function DrawAugSlot(GC gc, int slotIdx, float cx, float cy,
                     Augmentation aug, Color tintAug)
{
    local float angleDeg, angleRad;
    local float sx, sy;
    local Texture tex;
    local float srcW, srcH;

    angleDeg = slotIdx * 36.0;
    angleRad = angleDeg / DegreesPerRadian;
    sx = cx + WheelRadius * Sin(angleRad);
    sy = cy - WheelRadius * Cos(angleRad);

    if (aug != None)
    {
        // Prefer the large icon (52x52) — same choice as the persona
        // aug screen. Fall back to smallIcon (32x32) if large is unset.
        if (aug.Icon != None)
        {
            tex  = aug.Icon;
            srcW = 52;
            srcH = 52;
        }
        else if (aug.smallIcon != None)
        {
            tex  = aug.smallIcon;
            srcW = 32;
            srcH = 32;
        }

        if (tex != None)
            DrawIconCentered(gc, sx, sy, tex, srcW, srcH, tintAug);
    }
    else
    {
        DrawEmptyMark(gc, sx, sy);
    }
}

// Draws the additive theme-tinted glow over the selected slice. Drawn
// onto the same disc rect as the plate, so the wedge art (greyscale on
// black, slice-shaped) aligns with the plate's cells/gaps by construction
// (both are generated from the same geometry by gen-wheel.py).
// Black texels in the wedge add zero under DSTY_Translucent — only the
// slice itself glows. tileColor scales the brightness; default
// colBorder (HUD theme accent).
function DrawHighlightSlice(GC gc, float cx, float cy, int slotIdx)
{
    local Texture tex;
    local Color tinted;

    if (slotIdx < 0 || slotIdx > 9)
        return;
    tex = wedgeTex[slotIdx];
    if (tex == None)
        return;

    tinted = class'DXCUITheme'.static.ScaleColor(colBorder,
                                                 HighlightIntensity);

    gc.SetStyle(DSTY_Translucent);
    gc.SetTileColor(tinted);
    gc.DrawStretchedTexture(cx - PlateDiameter * 0.5, cy - PlateDiameter * 0.5,
                            PlateDiameter, PlateDiameter,
                            0, 0, WedgeTexSize, WedgeTexSize,
                            tex);
}

// Draws an icon texture centred at (sx, sy), scaled to fit inside an
// IconSize box while preserving the source aspect ratio. Uses
// DrawStretchedTexture (which takes a source rect and scales);
// DrawTexture would 1:1-blit the art into the top-left of the box.
// srcW/srcH are the art dimensions (NOT the texture's padded USize/VSize).
function DrawIconCentered(GC gc, float sx, float sy, Texture tex,
                          float srcW, float srcH, Color tileColor)
{
    local float scale, drawW, drawH;

    if (tex == None || srcW <= 0.0 || srcH <= 0.0)
        return;

    scale = IconSize / FMax(srcW, srcH);
    drawW = srcW * scale;
    drawH = srcH * scale;

    gc.SetStyle(DSTY_Masked);
    gc.SetTileColor(tileColor);
    gc.DrawStretchedTexture(sx - drawW * 0.5, sy - drawH * 0.5,
                            drawW, drawH,
                            0, 0, srcW, srcH,
                            tex);
}

// Draws the small reference digit for a slot. Uniform dim cool-grey on
// every slot — the highlighted slot does NOT brighten its number;
// selection emphasis lives entirely in the slice glow (DrawHighlightSlice).
// The colour is built with explicit A=255 and drawn via SetTextColor
// (not SetTextColorRGB) — SetTextColorRGB leaves Color.A == 0 and the
// text would draw fully transparent under DSTY_Masked. See CLAUDE.md
// "GC.SetTextColorRGB / SetTileColorRGB leave Color.A == 0".
function DrawSlotNumber(GC gc, float cx, float cy, int slotIdx, string label)
{
    local float angleDeg, angleRad;
    local float sx, sy;
    local Color dim;
    local float boxW, boxH;

    angleDeg = slotIdx * 36.0;
    angleRad = angleDeg / DegreesPerRadian;
    sx = cx + NumberRadius * Sin(angleRad);
    sy = cy - NumberRadius * Cos(angleRad);

    dim = ColorAlpha(140, 150, 165, 255);
    boxW = 24;
    boxH = 14;

    gc.SetStyle(DSTY_Masked);
    gc.SetTextColor(dim);
    gc.SetFont(Font'DeusExUI.FontMenuSmall');
    gc.SetAlignments(HALIGN_Center, VALIGN_Center);
    gc.DrawText(sx - boxW * 0.5, sy - boxH * 0.5, boxW, boxH, label);
}

// Controller merge: a pushpin at the icon's upper-right corner, tinted
// the HUD theme's accent colour, marks a pinned item. PinIcon is a 16x16
// masked texture: white glyph (takes the tint), black outline.
function DrawPinMark(GC gc, int slotIdx, float cx, float cy)
{
    local float angleRad, sx, sy;

    angleRad = (slotIdx * 36.0) / DegreesPerRadian;
    sx = cx + WheelRadius * Sin(angleRad);
    sy = cy - WheelRadius * Cos(angleRad);

    gc.SetStyle(DSTY_Masked);
    gc.SetTileColor(ColorAlpha(colBorder.R, colBorder.G, colBorder.B, 255));
    gc.DrawStretchedTexture(sx + IconSize * 0.5 - 12, sy - IconSize * 0.5 - 4, 16, 16,
                            0, 0, 16, 16, Texture'DXController.PinIcon');
}

// Controller merge: the weapon page's slot 0, which puts the weapon in
// hand away. The nanokey ring stays in belt slot 0 for the 0 key.
function DrawHolsterSlot(GC gc, float cx, float cy)
{
    gc.SetStyle(DSTY_Masked);
    gc.SetTextColor(ColorAlpha(200, 210, 220, 255));
    gc.SetFont(Font'DeusExUI.FontMenuSmall');
    gc.SetAlignments(HALIGN_Center, VALIGN_Center);
    gc.DrawText(cx - 40, cy - WheelRadius - 7, 80, 14, "HOLSTER");
}

// Controller merge: the loaded ammo type and its count under a gun's
// icon, such as "SABOT 12". Weapons that don't reload show nothing.
function DrawAmmoLabel(GC gc, int slotIdx, float cx, float cy, DeusExWeapon w)
{
    local float angleRad, sx, sy;

    local string label;

    if (w == None || w.ReloadCount == 0 || w.AmmoType == None)
        return;
    angleRad = (slotIdx * 36.0) / DegreesPerRadian;
    sx = cx + WheelRadius * Sin(angleRad);
    sy = cy - WheelRadius * Cos(angleRad);

    // An ammo choice made on the wheel shows in the theme accent until it closes
    if (w == chosenAmmoWeapon && w.AmmoNames[chosenAmmoIndex] != w.AmmoName)
    {
        label = w.AmmoNames[chosenAmmoIndex].default.beltDescription $ " "
              $ string(w.AmmoAvailable(chosenAmmoIndex));
        gc.SetTextColor(ColorAlpha(colBorder.R, colBorder.G, colBorder.B, 255));
    }
    else
    {
        label = w.AmmoType.beltDescription $ " " $ string(w.AmmoType.AmmoAmount);
        gc.SetTextColor(ColorAlpha(200, 210, 220, 255));
    }
    gc.SetStyle(DSTY_Masked);
    gc.SetFont(Font'DeusExUI.FontMenuSmall');
    gc.SetAlignments(HALIGN_Center, VALIGN_Top);
    gc.DrawText(sx - 40, sy + IconSize * 0.5 + 1, 80, 12, label);
}

// Empty-slot marker: a thin dim outline box with a "+" inside, drawn at
// the slot's icon position. The "+" is two thin filled rectangles —
// GC has no DrawLine primitive, and a thin DrawPattern rect is the
// idiom for an axis-aligned line. All geometric, no texture, so it
// stays visually consistent with the DrawBox outline.
function DrawEmptyMark(GC gc, float sx, float sy)
{
    local Color dim;
    local float boxSize, bx, by;
    local float armLen, armThick;

    dim     = ColorAlpha(74, 81, 96, 255);
    boxSize = IconSize;
    bx      = sx - boxSize * 0.5;
    by      = sy - boxSize * 0.5;

    gc.SetStyle(DSTY_Masked);
    gc.SetTileColor(dim);
    gc.DrawBox(bx, by, boxSize, boxSize, 0, 0, 1, Texture'Solid');

    armLen   = 14.0;
    armThick = 2.0;
    gc.DrawPattern(sx - armLen * 0.5, sy - armThick * 0.5,
                   armLen, armThick, 0, 0, Texture'Solid');
    gc.DrawPattern(sx - armThick * 0.5, sy - armLen * 0.5,
                   armThick, armLen, 0, 0, Texture'Solid');
}

function DrawCentreReadout(GC gc, float cx, float cy, Color tintText)
{
    local DeusExRootWindow root;
    local HUDObjectBelt belt;
    local Inventory inv;
    local DeusExWeapon dxWeapon;
    local Augmentation aug;
    local string nameLine, statusLine;
    local float panelW, panelH, panelX, panelY;

    if (highlightedSlot < 0)
        return;  // deadzone — nothing to show

    nameLine = "";
    statusLine = "";

    if (mode == WM_Weapon)
    {
        root = DeusExRootWindow(GetRootWindow());
        if (root == None || root.hud == None || root.hud.belt == None)
            return;
        belt = root.hud.belt;
        inv = belt.objects[highlightedSlot].GetItem();
        if (highlightedSlot == 0)
        {
            nameLine   = "Holster";
            statusLine = "";
        }
        else if (inv == None)
        {
            nameLine   = "(empty)";
            statusLine = "";
        }
        else
        {
            nameLine = inv.ItemName;
            dxWeapon = DeusExWeapon(inv);
            if (dxWeapon != None && dxWeapon.AmmoType != None)
                statusLine = string(dxWeapon.AmmoType.AmmoAmount)
                           $ " / " $ string(dxWeapon.AmmoType.MaxAmmo);
            else
                statusLine = "";
        }
    }
    else if (mode == WM_Tools)
    {
        inv = HighlightedItem();
        if (inv == None)
        {
            nameLine   = "(empty)";
            statusLine = "";
        }
        else
        {
            nameLine = inv.ItemName;
            if (DeusExPickup(inv) != None && DeusExPickup(inv).NumCopies > 1)
                statusLine = "x" $ string(DeusExPickup(inv).NumCopies);
            if (inv.IsA('MedKit'))
                statusLine = "Quick heal  " $ statusLine;
            else if (UsesInPlace(inv))
                statusLine = "Use  " $ statusLine;
        }
    }
    else if (mode == WM_Aug)
    {
        aug = augSlots[highlightedSlot];
        if (aug == None)
        {
            nameLine   = "(unassigned)";
            statusLine = "";
        }
        else
        {
            nameLine = aug.AugmentationName;
            if (aug.IsActive())
                statusLine = string(Int(aug.EnergyRate)) $ "/min  ACTIVE";
            else
                statusLine = string(Int(aug.EnergyRate)) $ "/min  OFF";
        }
    }
    else if (mode == WM_BeltAssign)
    {
        if (sourceItem != None)
        {
            nameLine = sourceItem.ItemName $ " -> slot " $ string(highlightedSlot);
            root = DeusExRootWindow(GetRootWindow());
            if (root != None && root.hud != None && root.hud.belt != None)
            {
                inv = root.hud.belt.objects[highlightedSlot].GetItem();
                if (inv == None)
                    statusLine = "(empty)";
                else
                    statusLine = "currently: " $ inv.ItemName;
            }
            else
            {
                statusLine = "";
            }
        }
    }

    // Controller merge: name pinned items in the status line
    if ((mode == WM_Weapon || mode == WM_Tools)
        && class'HUDObjectBelt'.static.IsPinned(HighlightedItem()))
    {
        if (statusLine == "")
            statusLine = "PINNED";
        else
            statusLine = statusLine $ "  PINNED";
    }

    // The readout text sits on the small readout plate baked into the
    // backplate texture. panelW/panelH/panelX/panelY are kept purely as
    // the text layout rect; long belt-assign lines may extend past the
    // plate edges (known cosmetic, acceptable on the open-centre design).
    panelW = 180;
    panelH = 40;
    panelX = cx - panelW * 0.5;
    panelY = cy - panelH * 0.5;

    gc.SetStyle(DSTY_Masked);
    gc.SetTextColor(tintText);
    gc.SetFont(Font'DeusExUI.FontMenuSmall');
    gc.SetAlignments(HALIGN_Center, VALIGN_Top);
    gc.DrawText(panelX, panelY + 4, panelW, 16, nameLine);
    gc.DrawText(panelX, panelY + 20, panelW, 16, statusLine);
}

function Color ColorAlpha(int r, int g, int b, int a)
{
    local Color c;
    c.R = r;
    c.G = g;
    c.B = b;
    c.A = a;
    return c;
}

defaultproperties
{
    bOpen=False
    mode=0
    highlightedSlot=-1
    colAugActive=(R=255,G=255,B=0,A=255)
    colAugInactive=(R=100,G=100,B=100,A=255)
    HighlightIntensity=0.5
    wedgeTex(0)=Texture'DXController.Wedge0'
    wedgeTex(1)=Texture'DXController.Wedge1'
    wedgeTex(2)=Texture'DXController.Wedge2'
    wedgeTex(3)=Texture'DXController.Wedge3'
    wedgeTex(4)=Texture'DXController.Wedge4'
    wedgeTex(5)=Texture'DXController.Wedge5'
    wedgeTex(6)=Texture'DXController.Wedge6'
    wedgeTex(7)=Texture'DXController.Wedge7'
    wedgeTex(8)=Texture'DXController.Wedge8'
    wedgeTex(9)=Texture'DXController.Wedge9'
}
