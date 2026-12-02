//=============================================================================
// ControllerConsole — engine Console subclass.
//
// Stateless event forwarder. Intercepts the gamepad events that the
// binding system can't deliver cleanly (axis-to-button for the triggers,
// press+release pair for L-stick click) and forwards them to the pawn.
// Everything else falls through to Super.
//
// Engine-routed via [Engine.Engine] Console=DXController.ControllerConsole
// in DeusEx.ini.
//
// Controller merge: rebased from Console onto Revision Framework's
// RFConsole. The launcher forces this class name as the console, so
// inheriting keeps RFConsole's behavior; KeyEvent and PostRender, the
// two functions both classes override, already call Super.
//=============================================================================
class ControllerConsole extends RFConsole;

// Controller merge: whether the last press of Triangle (Joy4) or R1 (Joy6)
// was swapped for the other button (SwapPlayButton), so its release matches.
var transient bool bTriangleSwapped;
var transient bool bR1Swapped;

// Controller merge: the last D-pad direction pressed in play and when, for
// the double-tap that holsters (DPadPress).
var transient byte lastDPadKey;
var transient float lastDPadTime;
const DPadDoubleTapSeconds = 0.25;

// True if Key is one of the gamepad slots fed by the launcher's gamepad backend:
// buttons IK_Joy1..16 (0xC8-0xD7), D-pad (0xF0-0xF3), and the stick /
// trigger axes JoyX/Y/Z/R (0xE0-0xE3) + JoyU/V (0xE8-0xE9). KeyEvent is
// the first script entry point for ALL input — mouse (IK_MouseX/Y,
// IK_LeftMouse) and keyboard events arrive here too — so the
// NoticeGamepadActivity hook must whitelist gamepad slots before
// flipping the cursor mode. Mirrors the byte-range gate in
// ControllerRootWindow.VirtualKeyPressed.
function bool IsGamepadKey(EInputKey Key)
{
    local int k;
    k = Key;                                  // EInputKey->int widening assignment
    if (k >= 0xC8 && k <= 0xD7) return true;  // IK_Joy1..IK_Joy16
    if (k >= 0xF0 && k <= 0xF3) return true;  // D-pad slots
    if (k >= 0xE0 && k <= 0xE3) return true;  // JoyX/Y/Z/R (sticks + triggers)
    if (k == 0xE8 || k == 0xE9) return true;  // JoyU/JoyV (right stick)
    return false;
}

//=============================================================================
// PostRender — draw the console in a larger font so it stays readable.
//
// The launcher's GUI scaling fix (launcher/src/GUIScalingFix.cpp) scales the
// window-system tree by rewriting XRootWindow.hMultiplier/vMultiplier, so the
// HUD, menus and conversations all grow with the chosen scale. The console is
// a separate path: the engine draws Console.PostRender straight onto the raw
// UCanvas, never through XRootWindow, so it stayed at native pixel size and
// rendered microscopic at high resolution.
//
// Stock Console.DrawSingleView (the "press T" typing line) and
// DrawConsoleView (the scrollback output) both draw with C.MedFont — a small
// fixed-pixel bitmap font. Canvas.DrawText is `final native` with no scale
// parameter, so font selection is the only lever (verified in Canvas.uc).
// Rather than reimplement those large stock draw functions, repoint C.MedFont
// to C.LargeFont (the engine's Height=32 TrueType font) for the duration of
// the stock render and restore it after — every console draw that reads
// MedFont (typing line, output lines, short messages) picks up the larger
// font, while big-message draws (DrawLevelAction uses BigFont/LargeFont) are
// untouched. Guard on LargeFont so a missing font falls back to stock.
//=============================================================================
event PostRender(Canvas C)
{
    local Font savedMed;

    if (C != None && C.LargeFont != None)
    {
        savedMed = C.MedFont;
        C.MedFont = C.LargeFont;
        Super.PostRender(C);
        C.MedFont = savedMed;
    }
    else
    {
        Super.PostRender(C);
    }
}

// Controller merge: R1 and Triangle trade their actions in play and on the
// weapon wheel. R1 opens the weapon wheel on a press and closes it on the
// release, and a tap swaps to the previous weapon; Triangle leans while held and pins the
// highlighted entry on the wheel, and L1 flips the wheel between weapons and
// tools. Screens keep the stock buttons (keypad
// Bypass and the inventory's move mode on Triangle, the next tab on R1), so a
// press is swapped only while no UI screen owns the foreground; the pause
// menu's quick-save is the Menuing state's and never comes here. A release
// or repeat follows its press, so a screen opening or closing mid-press
// can't leave a lean or a wheel hold stuck.
function EInputKey SwapPlayButton(EInputKey Key, EInputAction Action, DeusExPlayer p)
{
    local ControllerRootWindow root;
    local bool bSwap;

    if (Action == IST_Press)
    {
        root = ControllerRootWindow(p.rootWindow);
        bSwap = (root != None) && !root.IsAnyUIForeground();
        if (Key == IK_Joy4)
            bTriangleSwapped = bSwap;
        else
            bR1Swapped = bSwap;
    }
    else if (Key == IK_Joy4)
        bSwap = bTriangleSwapped;
    else
        bSwap = bR1Swapped;

    if (!bSwap)
        return Key;
    if (Key == IK_Joy4)
        return IK_Joy6;
    return IK_Joy4;
}

// Controller merge: the HUD belt in single-player, or None. The belt runs
// the Square hold, the grenade throw and the pad row from its Tick, which
// only runs in single-player.
function HUDObjectBelt GetBelt(DeusExPlayer p)
{
    local DeusExRootWindow root;

    if (p.Level.NetMode != NM_Standalone)
        return None;
    root = DeusExRootWindow(p.rootWindow);
    if ((root == None) || (root.hud == None))
        return None;
    return root.hud.belt;
}

// Controller merge: keeps PadPrompts.bPadInUse, which the HUD belt reads
// to show only the D-pad's slots (HUDObjectBelt.UpdatePadRow). A pad
// button or a stick pushed past a quarter of its travel sets it; a key,
// a mouse button or mouse movement clears it.
function NoteInputDevice(EInputKey Key, EInputAction Action, float Delta)
{
    if (Action == IST_Press)
        class'PadPrompts'.default.bPadInUse = IsGamepadKey(Key);
    else if (Action == IST_Axis)
    {
        if (Key == IK_MouseX || Key == IK_MouseY)
        {
            if (Abs(Delta) > 0.5)
                class'PadPrompts'.default.bPadInUse = false;
        }
        else if (Key == IK_JoyX || Key == IK_JoyY || Key == IK_JoyU || Key == IK_JoyV)
        {
            if (Abs(Delta) > 250.0)
                class'PadPrompts'.default.bPadInUse = true;
        }
    }
}

// Controller merge: a D-pad press in play with no wheel open.
//  - A second press of the same direction within DPadDoubleTapSeconds
//    holsters whatever is in hand.
//  - On a role slot ("ActivateBelt <slot>", slots 1-4), when the item in
//    hand or being drawn (inHandPending) is one of the role's weapons,
//    draws the role's next one (HUDObjectBelt.NextInRole).
//  - Otherwise the binding draws the slot as before.
// The role's label shows either way when it has more than one weapon.
// Returns true when the press was used here, so the binding doesn't run.
// Only the D-pad does this: the number keys keep the stock behaviour, and
// the weapon wheel's confirm calls ActivateBelt on the gun in hand to
// change its ammo type.
function bool DPadPress(EInputKey Key, DeusExPlayer p, ControllerRootWindow root)
{
    local HUDObjectBelt belt;
    local Inventory item;
    local float now;
    local int slot;

    if (p.RestrictInput() || (p.CarriedDecoration != None))
        return false;

    now = p.Level.TimeSeconds;
    // Level.TimeSeconds restarts at each map load, so an earlier time
    // never counts as the first tap
    if ((Key == lastDPadKey) && (now >= lastDPadTime)
        && ((now - lastDPadTime) < DPadDoubleTapSeconds * FMax(p.Level.TimeDilation, 0.01)))
    {
        lastDPadKey = 0;
        p.PutInHand(None);
        if (root.roleLabel != None)
            root.roleLabel.ShowLabel(p, "");
        return true;
    }
    lastDPadKey = Key;
    lastDPadTime = now;

    belt = GetBelt(p);
    slot = BeltSlotFor(Key, p);
    if ((belt == None) || (slot < 0))
        return false;

    item = belt.NextInRole(p, slot, p.inHandPending);
    if (item == None)
    {
        ShowRoleLabel(p, root, belt, slot, belt.GetObjectFromBelt(slot));
        return false;
    }

    p.PutInHand(item);
    // the slot's own draw loads tranquilizer darts into the crossbow
    if (item.IsA('WeaponMiniCrossbow'))
        p.LoadTranqForRole(belt);
    ShowRoleLabel(p, root, belt, slot, item);
    return true;
}

// The belt slot a D-pad direction is bound to ("ActivateBelt <slot>"), or
// -1 when it's bound to something else.
function int BeltSlotFor(EInputKey Key, DeusExPlayer p)
{
    local string keyName, binding;

    if (Key == IK_UnknownF0)      keyName = "JoyPovUp";
    else if (Key == IK_UnknownF1) keyName = "JoyPovDown";
    else if (Key == IK_UnknownF2) keyName = "JoyPovLeft";
    else                          keyName = "JoyPovRight";

    binding = p.ConsoleCommand("KEYBINDING " $ keyName);
    if (!(Left(binding, 13) ~= "ActivateBelt "))
        return -1;
    return Int(Mid(binding, 13));
}

// Shows "Melee: Sword (2 of 3)" above the belt for the weapon a role slot
// draws, while HUD prompts are on, when the role has more than one weapon.
function ShowRoleLabel(DeusExPlayer p, ControllerRootWindow root, HUDObjectBelt belt,
                       int slot, Inventory item)
{
    local int place, count;

    if ((item == None) || (root.roleLabel == None))
        return;
    class'PadPrompts'.static.Refresh(p);
    if (!class'PadPrompts'.static.Active(root))
        return;
    place = belt.RolePlace(p, slot, item, count);
    if ((count < 2) || (place < 1))
        return;
    root.roleLabel.ShowLabel(p, belt.RoleLabel(slot) $ ": " $ item.ItemName
                             $ " (" $ place $ " of " $ count $ ")");
}

event bool KeyEvent(EInputKey Key, EInputAction Action, FLOAT Delta)
{
    local DeusExPlayer p;
    local ControllerRootWindow root;

    if (Viewport != None)
        p = DeusExPlayer(Viewport.Actor);
    if (p == None)
        return Super.KeyEvent(Key, Action, Delta);

    if (Key == IK_Joy4 || Key == IK_Joy6)
        Key = SwapPlayButton(Key, Action, p);

    // Notify root window so it can flip from CM_Mouse → CM_Gamepad —
    // but ONLY for genuine gamepad events. KeyEvent also carries mouse
    // and keyboard input; treating mouse-movement axes (IK_MouseX/Y) as
    // gamepad activity makes the title-screen main menu flicker between
    // cursor modes (one mouse motion fires both MouseMoved → CM_Mouse
    // and IK_MouseX/Y axes → here → CM_Gamepad). See IsGamepadKey.
    if (p.rootWindow != None && IsGamepadKey(Key))
    {
        if (ControllerRootWindow(p.rootWindow) != None)
            ControllerRootWindow(p.rootWindow).NoticeGamepadActivity();
    }
    NoteInputDevice(Key, Action, Delta);

    if (Action == IST_Axis)
    {
        // Log L-stick / R-stick events when the radial is open/sticky or a
        // nav controller is active. Filter |Delta|>100 to skip centring
        // noise; only the four player sticks (X/Y/U/V) are interesting.
        // Useful to confirm the Menuing-state forwarder (state block at
        // end of file) is reaching here and the gates below see the
        // expected wheel/nav state.
        if (Abs(Delta) > 100.0
            && (Key == IK_JoyX || Key == IK_JoyY || Key == IK_JoyU || Key == IK_JoyV))
        {
            root = ControllerRootWindow(p.rootWindow);
            if (root != None && root.radial != None
                && (root.radial.bOpen || root.radial.bSticky || root.activeNav != None))
            {
                class'DXControllerDebug'.static.DebugLog(
                    "DXC-AXIS Key=" $ string(Key) $ " Delta=" $ string(int(Delta))
                    $ " bOpen=" $ string(root.radial.bOpen)
                    $ " bSticky=" $ string(root.radial.bSticky)
                    $ " nav=" $ string(root.activeNav != None));
            }
        }

        // Triggers fire the weapon / use tools (RT) and toggle
        // scope-laser (LT). Suppress both while a UI screen owns the
        // foreground — terminals, conversations, keypads and datacubes
        // are pushed bNoPause, so the console never enters state
        // Menuing and this class-scoped handler still runs (the persona
        // menu, which IS in Menuing, already drops triggers via the
        // state override). Force-release (pass 0.0) rather than skip
        // the call, so a trigger physically held when the UI opened
        // doesn't stay latched as bFire / scope state.
        if (Key == IK_JoyZ)
        {
            root = ControllerRootWindow(p.rootWindow);
            // A UI nav controller may claim the trigger (Security-screen
            // camera zoom). It must only claim while its screen owns the
            // foreground — claiming during gameplay would silently drop the
            // trigger. If it consumes, skip the force-zero and suppress
            // binding dispatch.
            if (root != None && root.activeNav != None
                && root.activeNav.HandleTrigger(0, Delta))
                return true;
            if (root != None && root.IsAnyUIForeground())
                p.OnGamepadLeftTrigger(0.0);
            else
                p.OnGamepadLeftTrigger(Delta);
            return false;
        }
        if (Key == IK_JoyR)
        {
            root = ControllerRootWindow(p.rootWindow);
            // Same nav-controller intercept as IK_JoyZ above.
            if (root != None && root.activeNav != None
                && root.activeNav.HandleTrigger(1, Delta))
                return true;
            // Controller merge: R2 confirms a latched weapon wheel, and
            // stays swallowed until released so the confirm never fires
            if (root != None && root.radial != None && root.radial.HandleConfirmTrigger(Delta))
                return true;
            if (root != None && root.IsAnyUIForeground())
                p.OnGamepadRightTrigger(0.0);
            else
                p.OnGamepadRightTrigger(Delta);
            return false;
        }
        if (Key == IK_JoyX || Key == IK_JoyY)
        {
            root = ControllerRootWindow(p.rootWindow);
            // Sticky wheel (belt-assign from a persona screen): L-stick
            // navigates slots. The non-sticky weapon/aug wheels (held
            // with LB/RB during gameplay) deliberately leave L-stick on
            // player movement; their navigation is R-stick (next block).
            // Gate on bSticky to distinguish. Using bOpen (rather than
            // IsViewLocked()) also keeps the post-close grace window —
            // R-stick-only — from holding L-stick away from movement.
            if (root != None && root.radial != None && root.radial.bOpen && root.radial.bSticky)
            {
                if (Key == IK_JoyX)
                    root.radial.UpdateStick(Delta, root.radial.stickY);
                else
                    root.radial.UpdateStick(root.radial.stickX, Delta);
                return true;  // consumed — suppress binding-system movement
            }
        }

        if (Key == IK_JoyX)
        {
            p.OnGamepadLeftStick(Delta, p.GamepadStickY);
            return false;
        }
        if (Key == IK_JoyY)
        {
            p.OnGamepadLeftStick(p.GamepadStickX, Delta);
            return false;
        }
        if (Key == IK_JoyU || Key == IK_JoyV)
        {
            // Invariant: when InvertLookY is set, the launcher emits IK_JoyV
            // already negated ("inverted stick" is the on-the-wire meaning of
            // JoyV). This block is the single place that restores raw values
            // for script/UI consumers (radial.UpdateStick, activeNav.
            // HandleScroll below). Any future JoyV consumer must live inside
            // this block, or negate locally with clear intent (as
            // ComputerScreenSecurityNav.OnTick does for its look view).
            // When neither consumer takes the event, control falls through to
            // Super.KeyEvent (~line 329) unconsumed; the binding system reads
            // the native event's own delta for aLookUp, not this local
            // variable, so negating Delta here cannot leak into gameplay look
            // (see ~/git/deusex-native-re/docs/input-chain.md).
            if (Key == IK_JoyV && Class'ControllerSettings'.Default.InvertLookY)
                Delta = -Delta;

            root = ControllerRootWindow(p.rootWindow);
            if (root != None && root.radial != None && root.radial.IsViewLocked())
            {
                // UpdateStick short-circuits when !bOpen, so calling it during
                // the post-close grace window is a no-op past the field write.
                if (Key == IK_JoyU)
                    root.radial.UpdateStick(Delta, root.radial.stickY);
                else
                    root.radial.UpdateStick(root.radial.stickX, Delta);
                return true;  // consumed — suppress binding-system camera-pan
            }

            // No wheel open. If a menu screen owns the focus and its
            // nav controller accepts R-stick scroll, forward and consume.
            if (root != None && root.activeNav != None && Key == IK_JoyV)
            {
                if (root.activeNav.HandleScroll(Delta))
                    return true;  // consumed — suppress binding-system camera-pan
            }
            // Same for R-stick X (Security-screen camera yaw).
            if (root != None && root.activeNav != None && Key == IK_JoyU)
            {
                if (root.activeNav.HandleScrollX(Delta))
                    return true;  // consumed — suppress binding-system camera-pan
            }
        }
    }
    else if (Key == IK_Joy1 || Key == IK_Joy2 || Key == IK_Joy3 || Key == IK_Joy4
             || Key == IK_Joy9 || Key == IK_Joy10)
    {
        // Controller merge: face buttons and stick clicks in play. These
        // replace the launcher's Joy1-4/9/10 bindings, which it rewrites
        // into User.ini on every start.
        //   Cross     jump (the launcher binding), or confirm a latched wheel
        //   Circle    crouch while held, or cancel a wheel
        //   Square    interact with what you look at; with nothing to
        //             interact with, a tap reloads and a hold steps the
        //             held gun's ammo (HUDObjectBelt.BeginAmmoHold); in
        //             the weapon wheel, step the highlighted gun's ammo
        //   Triangle  press: open the weapon wheel; release equips the
        //             highlighted entry, and a tap with nothing highlighted
        //             draws the previous weapon
        //   L3        flashlight (Light augmentation)
        //   R3        throw a grenade and go back to the weapon in hand
        //             (HUDObjectBelt.QuickThrow); in the wheel, pin or unpin
        // In play and on the wheel, Joy4 is the physical R1 and Joy6 the
        // physical Triangle (SwapPlayButton); "Triangle" below means Joy4.
        // While a screen owns the foreground (keypad, terminal,
        // conversation) every one of them falls through to the screen. A
        // Circle release always ends the crouch, so a screen opening
        // mid-press can't leave it stuck.
        root = ControllerRootWindow(p.rootWindow);
        if (Key == IK_Joy2 && Action == IST_Release)
            p.OnGamepadCrouchRelease();
        // A Square release always ends the hold; it reloads only in play
        if (Key == IK_Joy3 && Action == IST_Release && GetBelt(p) != None)
            GetBelt(p).EndAmmoHold(p, (root != None) && !root.IsAnyUIForeground());
        if (root == None || root.radial == None || root.IsAnyUIForeground())
        {
            if (root != None && root.radial != None && Key == IK_Joy4)
                root.radial.CancelTriangleHold();
            return Super.KeyEvent(Key, Action, Delta);
        }

        // Triangle release: equips the wheel's highlighted entry, or closes
        // the wheel without a change; a tap with nothing highlighted swaps
        // weapons (RadialMenuWindow.EndTriangleHold)
        if (Key == IK_Joy4 && Action == IST_Release)
        {
            if (root.radial.EndTriangleHold())
                p.SwitchToPreviousWeapon();
            return true;
        }

        // Weapon or tools wheel latched open
        if (root.radial.bOpen && root.radial.bLatched)
        {
            if (Action == IST_Press)
            {
                if (Key == IK_Joy1)
                    root.radial.Close(true);
                else if (Key == IK_Joy2 || Key == IK_Joy4)
                    root.radial.Close(false);
                else if (Key == IK_Joy3 && root.radial.mode == root.radial.WM_Weapon)
                    root.radial.CycleHighlightedAmmo();
                else if (Key == IK_Joy10)
                    root.radial.TogglePinHighlighted();
            }
            return true;
        }

        // Augmentation wheel held on L1: Circle cancels; the other buttons
        // keep their in-play actions
        if (root.radial.bOpen && root.radial.mode == root.radial.WM_Aug
            && Key == IK_Joy2 && Action == IST_Press)
        {
            root.radial.Close(false);
            return true;
        }

        if (Key == IK_Joy1)
            return Super.KeyEvent(Key, Action, Delta);
        if (Action == IST_Press)
        {
            if (Key == IK_Joy2)
                p.OnGamepadCrouchPress();
            else if (Key == IK_Joy3)
            {
                if (p.HasInteractTarget() || (GetBelt(p) == None))
                    p.InteractOrReload();
                else
                    GetBelt(p).BeginAmmoHold(p);
            }
            else if (Key == IK_Joy10)
            {
                if ((GetBelt(p) != None) && !GetBelt(p).QuickThrow(p))
                    p.ClientMessage("No grenades to throw");
            }
            else if (Key == IK_Joy4)
            {
                if (!p.RestrictInput() && !root.radial.bOpen)
                    root.radial.BeginTriangleHold();
            }
            else if (Key == IK_Joy9)
                p.ToggleFlashlight();
        }
        return true;
    }
    else if (Key == IK_Joy5)
    {
        // Controller merge: L1 holds the augmentation wheel, and
        // bGamepadLBHeld
        // tracks the hold.
        root = ControllerRootWindow(p.rootWindow);
        // With the R1 wheel latched open, L1 flips between the weapons and
        // tools pages instead.
        if (root != None && root.radial != None && root.radial.bOpen && root.radial.bLatched
            && !root.IsAnyUIForeground())
        {
            if (Action == IST_Press)
                root.radial.FlipPage();
            return true;
        }
        if (Action == IST_Press)
        {
            if (!p.bGamepadLBHeld && !p.RestrictInput() && root != None && root.radial != None
                && !root.radial.bOpen && !root.IsAnyUIForeground())
            {
                p.OnGamepadWeaponWheel(true);
                root.radial.CancelTriangleHold();
                root.radial.Open(root.radial.WM_Aug);
                return true;
            }
            // A UI screen owns the foreground: L1 belongs to its nav
            // controller (terminal pane cycling). Fall through so it
            // reaches VirtualKeyPressed, as Cross does.
            if (root != None && root.IsAnyUIForeground())
                return Super.KeyEvent(Key, Action, Delta);
            return true;
        }
        if (Action == IST_Release)
        {
            if (p.bGamepadLBHeld)
            {
                p.OnGamepadWeaponWheel(false);
                if (root != None && root.radial != None && root.radial.bOpen
                    && root.radial.mode == root.radial.WM_Aug)
                    root.radial.Close(true);
                return true;
            }
            if (root != None && root.IsAnyUIForeground())
                return Super.KeyEvent(Key, Action, Delta);
            return true;
        }
    }
    else if (Key == IK_Joy6)
    {
        // Controller merge: Joy6 is a quick heal on a tap and lean while held
        // (DeusExPlayer.OnGamepadAugWheel and PlayerInput), and pins or unpins the
        // highlighted entry in the latched weapon wheel, whose page flip is L1. In play it arrives from
        // the physical Triangle (SwapPlayButton); on a screen it is R1.
        root = ControllerRootWindow(p.rootWindow);
        if (Action == IST_Press)
        {
            if (root != None && root.radial != None && root.radial.bOpen && root.radial.bLatched)
            {
                root.radial.TogglePinHighlighted();   // L1 flips the page
                return true;
            }
            if (!p.bGamepadRBHeld && !p.RestrictInput() && root != None && !root.IsAnyUIForeground())
            {
                p.OnGamepadAugWheel(true);
                return true;
            }
            if (root != None && root.IsAnyUIForeground())
                return Super.KeyEvent(Key, Action, Delta);
            return true;
        }
        if (Action == IST_Release)
        {
            if (p.bGamepadRBHeld)
            {
                p.OnGamepadAugWheel(false);
                return true;
            }
            if (root != None && root.IsAnyUIForeground())
                return Super.KeyEvent(Key, Action, Delta);
            return true;
        }
    }
    else if (Key == IK_Joy16)
    {
        // Controller merge: the touchpad press quick-saves in play. A screen
        // in front (menus, inventory, keypad) gets it as before, and an open
        // wheel swallows it.
        root = ControllerRootWindow(p.rootWindow);
        if (root == None || root.IsAnyUIForeground())
            return Super.KeyEvent(Key, Action, Delta);
        if (Action == IST_Press && !p.RestrictInput() && (root.radial == None || !root.radial.bOpen))
            p.QuickSave();
        return true;
    }
    else if (Key == IK_UnknownF0 || Key == IK_UnknownF1 || Key == IK_UnknownF2 || Key == IK_UnknownF3)
    {
        // Controller merge: the D-pad (up, down, left, right; Console's
        // stale EInputKey names them IK_UnknownF0-F3, see
        // ControllerRootWindow). While the R1 wheel is latched open it steps
        // the highlighted gun's ammo, right and down forward, up and left
        // back, and never reaches its belt-slot bindings. On the tools page
        // it does nothing.
        root = ControllerRootWindow(p.rootWindow);
        if (root != None && root.radial != None && root.radial.bOpen && root.radial.bLatched
            && !root.IsAnyUIForeground())
        {
            if (Action == IST_Press && root.radial.mode == root.radial.WM_Weapon)
                root.radial.CycleHighlightedAmmo(Key == IK_UnknownF0 || Key == IK_UnknownF2);
            return true;
        }
        // In play: a double-tap holsters, and pressing a role slot again
        // cycles through the role
        if (Action == IST_Press && root != None && !root.IsAnyUIForeground()
            && (root.radial == None || !root.radial.bOpen) && DPadPress(Key, p, root))
            return true;
    }

    return Super.KeyEvent(Key, Action, Delta);
}

//=============================================================================
// state Menuing — selective axis pass-through.
//
// UI-paused state. Entered by PlayerPawn.ShowMenu() from
// DeusExRootWindow.UIPauseGame(), which fires from every PushWindow that
// doesn't pass bNoPause=True (persona screens, conversations launched via
// PushWindow, datacubes, computer terminals).
//
// Stock Console.state Menuing.KeyEvent (Engine/Classes/Console.uc:731)
// short-circuits on Action != IST_Press, dropping every axis event. Per
// UE1 state-scoped dispatch (CLAUDE.md "State-scoped dispatch"), the
// parent's state-scoped function shadows the child's class-scoped
// override, so the IST_Axis branch of ControllerConsole.KeyEvent — the
// sticky-wheel UpdateStick path and the nav-controller HandleScroll
// path — never runs while a Menuing-state menu owns the foreground.
//
// Forward stick axes (X/Y/U/V) to the class-scoped (global) handler so
// those consumers receive their events. Triggers (IK_JoyZ/IK_JoyR) are
// deliberately not forwarded: OnGamepadRightTrigger raises bFire and
// OnGamepadLeftTrigger drives scope (hold) / laser (toggle), and Fire()'s RestrictInput()
// guard does not catch the menu-open case (it only fires for
// Interpolating/Dying/Paralyzed). Non-axis events stay on stock Menuing
// semantics: Super.KeyEvent resolves to Console.state Menuing.KeyEvent,
// preserving MainMenu.MenuProcessInput dispatch and the Scrollback
// reset.
//
// This is the same idiom as stock state Typing.KeyEvent at
// Engine/Classes/Console.uc:635, which calls global.KeyEvent so the
// subclass's KeyEvent sees typing-state events.
//=============================================================================
state Menuing
{
    function bool KeyEvent(EInputKey Key, EInputAction Action, FLOAT Delta)
    {
        if (Action == IST_Axis
            && (Key == IK_JoyX || Key == IK_JoyY
             || Key == IK_JoyU || Key == IK_JoyV))
            return global.KeyEvent(Key, Action, Delta);
        return Super.KeyEvent(Key, Action, Delta);
    }
}
