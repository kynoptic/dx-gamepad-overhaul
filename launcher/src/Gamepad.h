#pragma once

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "AxisMapParse.h"
#include "Haptics.h"
#include "HapticsAudio.h"
#include "PadActivity.h"
#include "StickResponse.h"

class UEngine;
class UViewport;
struct SDL_Gamepad;

class CGamepad
{
public:
    using EStickCurveType = StickResponse::ECurveType;
    using SStickCurve     = StickResponse::SCurve;

    enum class EStick { Left, Right };

    using EAxisSource = AxisMapParse::ESource;

    CGamepad();
    CGamepad(const CGamepad&) = delete;
    CGamepad& operator=(const CGamepad&) = delete;
    ~CGamepad();

    // Splits the SDL startup out of Init() so it can run before the pre-game
    // launcher/FixApp dialogs -- CDialogPadNav polls SDL gamepads directly
    // during those dialogs, ahead of any Init() call. Called from the top of
    // CLauncher's constructor. Probes for the delay-loaded SDL3.dll, calls
    // SDL_Init(SDL_INIT_GAMEPAD), and loads an optional gamecontrollerdb.txt
    // sitting next to the exe. Leaves gamepad events disabled (Init() turns
    // them on) so nothing accumulates in SDL's event queue during the dialog
    // phase. On failure, logs once via GLog->Logf and returns false, leaving
    // m_bInitialized false; every other CGamepad entry point (Init()
    // included) no-ops in that case. IsSdlAvailable() mirrors the same flag
    // for callers, such as CDialogPadNav, with no CGamepad instance to ask.
    bool InitSdl();
    static bool IsSdlAvailable() { return s_bSdlAvailable; }

    // Called from CLauncher's constructor after pEngine->Init() and the
    // viewport lookup, once the pre-game dialogs are done. Requires InitSdl()
    // to have already succeeded (no-ops otherwise). Enables gamepad events,
    // reads [DXController.GamepadButtonMap] (layered over the compiled-in
    // default button map -- see LoadButtonMap()) and
    // [DXController.GamepadAxisMap] (see LoadAxisMap()), and opens every pad
    // already connected. Stores pViewport for later EInputKey name resolution
    // (Reload() re-resolves against whatever viewport it is next given).
    bool Init(UViewport* pViewport);

    // Called once per engine tick (gated to FPS limit by the caller). Drains
    // SDL's event queue (hotplug and active-pad switching), snapshots the
    // active controller, diffs against previous state, emits IST_Press/
    // IST_Release/IST_Axis events. Must NOT be called every MainLoop
    // iteration -- the engine accumulates IST_Axis between ticks, so multiple
    // emits per tick scale the resulting turn/look amount by the poll count
    // and produce visible jerk. No-op if pViewport is null. Synthesizes
    // releases for any held buttons and IST_Axis(0.0) for any held analog
    // channels when bHasFocus is false, when the active controller
    // disconnects, and when the active pad changes, so the engine never sees
    // stuck inputs.
    void Poll(UEngine* pEngine, UViewport* pViewport, bool bHasFocus);

    // True if controller input crossed activity thresholds within the last
    // grace window AND no qualifying mouse activity has since occurred.
    bool IsPadActive() const;

    // True if qualifying physical mouse activity (raw-input deltas crossing
    // the accumulator threshold) occurred within the last grace window.
    // Positive evidence of the user's hand on the mouse — used to gate the
    // WM_MOUSEMOVE -> MousePosition feed so synthetic cursor moves (which
    // arrive without raw deltas) can never reach the game's window system.
    bool IsMouseActive() const;

    // Called by MainLoop from its WM_INPUT branch with the raw hardware
    // mouse deltas. Raw input is the physical-motion ground truth: synthetic
    // cursor moves (WinDrv's capture-release position restore on menu open,
    // ClipCursor clamps, our own fullscreen SetCursorPos sync) generate
    // WM_MOUSEMOVE but never WM_INPUT, so they must not flip the
    // active-source signal back to mouse. Deltas are accumulated over a
    // short window (raw packets are far finer-grained than coalesced
    // WM_MOUSEMOVE); once the accumulated Manhattan distance exceeds the
    // configured pixel threshold, the signal flips to mouse.
    void NotifyMouseActivity(int iDeltaX, int iDeltaY);

    // Re-reads the [DXController.ControllerSettings] section, then
    // [DXController.GamepadButtonMap] (see LoadButtonMap()) and
    // [DXController.GamepadAxisMap] (see LoadAxisMap()), into the
    // in-memory state, and re-applies the demand-driven sensor enables. Safe
    // to call between Poll() invocations; the next Poll uses the new
    // settings/map. Held-stick cached values are deliberately preserved so
    // live tuning doesn't produce a spurious release/zero frame -- but
    // everything the *button* and *axis* maps hold is released/flushed first:
    // per-source edge tracking can't survive a map change that moves a held
    // source to a different EInputKey slot without emitting a release/zero for
    // the old slot first. pEngine/pViewport are the same as Poll()'s; either
    // may be null (e.g. called before the engine/viewport exist), in which
    // case the release step is skipped and only the in-memory settings/map
    // are refreshed.
    void Reload(UEngine* pEngine, UViewport* pViewport);

    // Samples the current stick curve at iCount evenly spaced points across
    // the full normalized input range [0, 1] and writes a CSV of normalized
    // [0, 1] output magnitudes to Ar (single Logf call). iCount is clamped to
    // [2, 256]. Includes the deadzone flat region as leading zeros and the
    // right stick's output scale so the preview reflects the player
    // experience.
    void SampleCurve(EStick eStick, int iCount, FOutputDevice& Ar) const;

    // Writes "L=%.4f R=%.4f" to Ar: the most recent raw (pre-deadzone,
    // pre-curve) stick magnitudes, normalized to [0, 1]. Zero when no
    // controller is connected or the window has lost focus.
    void GetRawStickMags(FOutputDevice& Ar) const;

    // Returns a short token naming the active pad's controller family,
    // derived from SDL_GetGamepadType() (spec §3): Xbox360, XboxOne, PS3,
    // PS4, PS5, SwitchPro, JoyconLeft, JoyconRight, JoyconPair, GameCube,
    // Standard, or Unknown. "None" when uninitialized or no pad is active.
    const wchar_t* GetInfo() const;

    // Startup-header diagnostic (spec sec3.4): active-pad name and joystick
    // GUID, alongside GetInfo()'s family token. pszOutName/pszOutGuid are
    // always NUL-terminated; both are written as "None"/"none" when SDL is
    // unavailable or no pad is active. Sizes: SDL device names run well
    // under 64 wchars in practice, and an SDL_GUID's hex string is exactly
    // 32 chars + NUL.
    void GetActivePadNameAndGuid(wchar_t* const pszOutName, const size_t iNameCap,
                                  wchar_t* const pszOutGuid, const size_t iGuidCap) const;

    //Haptics. The three exec handlers take the rest of the console command.
    //GamepadFeel <recipe> [strength 0..2] [pan -1..1] starts a named recipe
    //on HD output, or on the rumble mixer without it. GamepadTrigger
    //<L|R|both> <effect> sets a DualSense
    //adaptive trigger effect (see Haptics::ParseTrigger). GamepadHaptics
    //<verb> is the service command (HapticsCommand lists the verbs);
    //"caps" is how UScript learns this launcher has haptics at all.
    void HapticsFeel(const wchar_t* pszArgs, FOutputDevice& Ar);
    void HapticsTrigger(const wchar_t* pszArgs, FOutputDevice& Ar);
    //GamepadTriggerKick <L|R|both> <kick> plays a short stepped vibration on
    //a trigger after a shot (see Haptics::ParseKick), then restores that
    //trigger's resting effect.
    void HapticsKick(const wchar_t* pszArgs, FOutputDevice& Ar);
    void HapticsCommand(const wchar_t* pszArgs, FOutputDevice& Ar);
    //GamepadSound <play <sound> [volume 0..2] [pitch] [delay ms] | loop <slot> <sound>
    //[volume] [delay ms] | stop <slot>> plays a game sound (Package.Group.Name, from
    //System\PadSounds) on the pad's speaker. play and loop reply "pad" when
    //the pad will play it; any other reply means UScript plays it as usual.
    void HapticsSound(const wchar_t* pszArgs, FOutputDevice& Ar);

private:
    //One opened SDL gamepad. iId is the SDL_JoystickID (SDL's instance id,
    //never 0 for a real device, so 0 doubles as "no active pad"). The
    //bLoggedMissing* flags keep the "you mapped gyro (or a joyaxis index this
    //pad doesn't have) but this pad has none" diagnostics to one line per pad
    //instead of one per reload -- or, for the joyaxis one, per tick.
    struct SOpenPad
    {
        std::uint32_t iId;
        SDL_Gamepad*  pPad;
        bool          bLoggedMissingGyro;
        bool          bLoggedMissingAccel;
        bool          bLoggedMissingJoyAxis;
        std::wstring  sDesc; //"'Name' (guid ..., id N)", captured at open time --
                             //after SDL_EVENT_GAMEPAD_REMOVED the id no longer
                             //resolves to a name, so disconnect logs need this.
    };

    //One resolved [DXController.GamepadAxisMap] line. fDeadzone is in the
    //source's natural units and applies before fScale; fPrev caches the last
    //emitted value in -1000..1000 axis units, giving every entry its own
    //zero-edge state.
    struct SAxisEntry
    {
        EAxisSource eSource;
        int         iJoyAxis;   //joyaxis.N index; ignored by the other sources
        EInputKey   eKey;
        float       fScale;
        float       fDeadzone;
        float       fPrev;
    };

    bool m_bInitialized;

    //Mirrors m_bInitialized for IsSdlAvailable(): there is only ever one
    //CGamepad instance (CLauncher's m_Gamepad), but CDialogPadNav has no
    //reference to it, only to the class.
    static bool s_bSdlAvailable;

    //Stored by Init() (and refreshed by Reload() when given a non-null one)
    //so LoadButtonMap() can resolve EInputKey names via
    //pViewport->Input->FindKeyName() without needing the viewport threaded
    //through every call.
    UViewport* m_pViewport;

    //Resolved [DXController.GamepadButtonMap] destinations, indexed by
    //SDL_GamepadButton value (also the snapshot-mask bit index -- see Poll()).
    //IK_None = unmapped. Built by LoadButtonMap() from the compiled-in
    //defaults layered under any ini override; sized to SDL_GAMEPAD_BUTTON_COUNT
    //there. Empty until the first successful LoadButtonMap() call.
    std::vector<EInputKey> m_ResolvedButtonKeys;

    //Resolved [DXController.GamepadAxisMap] entries, in file order. Empty by
    //default -- this section has no compiled-in entries and is not backfilled.
    //The m_bWant* flags summarize which source kinds the map uses: they drive
    //the demand-driven sensor enable (ApplyPadSensors) and let Poll skip
    //reading a source nothing is bound to.
    std::vector<SAxisEntry> m_AxisMap;
    bool m_bWantGyro;
    bool m_bWantAccel;
    bool m_bWantTouchpad;

    //Settings (loaded by LoadSettings(); refreshed by Reload())
    int m_iLeftStickDeadzone;       //Sint16 magnitude, 0..32767
    int m_iRightStickDeadzone;      //Sint16 magnitude, 0..32767
    int m_iTriggerThreshold;        //0..255; scaled to SDL's 0..32767 trigger range at use
    int m_iMouseActivityPx;         //pixels
    int m_iPadActiveGraceMs;        //milliseconds
    SStickCurve m_LeftStickCurve;   //response curve applied to post-deadzone left-stick magnitude
    SStickCurve m_RightStickCurve;  //response curve applied to post-deadzone right-stick magnitude
    float m_fRightStickScale;       //post-curve output scale for the right stick, 0.10..1.00; 1.0 = full axis range
    UBOOL m_bInvertLookY;           //negates the emitted IK_JoyV so gameplay look inverts; UBOOL for GConfig->GetBool
    float m_fGyroAim;               //gyro aiming while L2 is held: axis units per rad/s added to the right stick; 0 = off

    //Runtime state
    std::vector<SOpenPad> m_OpenPads;
    std::uint32_t m_iActivePadId;   //0 when no pad is active
    std::uint32_t m_iPrevButtons;   //bit i = kButtonMap[i] held as of the last poll

    //Previous-frame post-deadzone stick/trigger values, in Unreal's joystick axis
    //convention (-1000..1000 for sticks, 0..1000 for triggers). Used by the
    //non-zero -> zero edge emit in EmitStickAxes/EmitTriggerAxis and by
    //FlushHeldAxes.
    float m_fPrevLeftStickX;
    float m_fPrevLeftStickY;
    float m_fPrevRightStickX;
    float m_fPrevRightStickY;
    float m_fPrevLeftTrigger;
    float m_fPrevRightTrigger;
    float m_fLeftStickRawMag;   //Most recent raw (pre-deadzone, pre-curve) left-stick magnitude, normalized to [0, 1]. Read by GetRawStickMags().
    float m_fRightStickRawMag;  //Same for right stick.
    PadActivity::SState m_Activity;

    //---- Haptics ----------------------------------------------------------
    struct SNamedRecipe
    {
        std::wstring     sText;
        Haptics::SRecipe Recipe;
    };

    UBOOL m_bHapticsEnabled  = 1;    //[DXController.Haptics] Enabled
    float m_fRumbleStrength  = 1.0f; //RumbleStrength, 0..2
    UBOOL m_bTriggerEffects  = 1;    //TriggerEffects
    float m_fTriggerStrength = 1.0f; //TriggerStrength, 0..1
    UBOOL m_bHDHaptics       = 1;    //HDHaptics: play recipes as waveforms when the pad has its audio device
    float m_fHDStrength      = 1.0f; //HDStrength, 0..2
    UBOOL m_bHDRecipes       = 1;    //HDRecipes: the HD versions of the recipes on HD output, else the rumble ones
    UBOOL m_bHDSamples       = 0;    //HDSamples: recorded waves from System\HapticSamples where a recipe has one; off by default, since a shared install has no waves to play
    UBOOL m_bPadSpeaker      = 1;    //PadSpeaker: held-item sounds on the pad's speaker when its audio device is open
    float m_fPadSpeakerVolume = 1.0f; //PadSpeakerVolume, 0..2

    std::map<std::wstring, SNamedRecipe> m_Recipes; //built-ins, then [DXController.HapticRecipes] overrides
    std::map<std::wstring, SNamedRecipe> m_HDRecipes; //HD built-ins, then [DXController.HDRecipes] overrides
    Haptics::CSampleBank m_Samples;                   //System\HapticSamples, by recipe name
    std::map<std::wstring, size_t> m_SampleLast;      //the take each name played last
    //System\PadSounds, by sound name, read on first use; null marks a name with no usable file.
    std::map<std::wstring, std::shared_ptr<const Haptics::SSample>> m_PadSounds;
    std::shared_ptr<const Haptics::SSample> PadSound(const std::wstring& sName);
    std::set<std::wstring> m_LoggedPadSounds; //sounds (and refusals) already logged once
    std::uint32_t m_uSampleSeed = 0x2545F491u;
    std::set<std::wstring> m_LoggedUnknownRecipes;
    Haptics::CMixer m_Mixer;
    //HD output. While it runs, recipes play there and the rumble mixer gets
    //nothing: a waveform and rumble on the same actuators mute each other.
    Haptics::CAudioOut m_HD;
    Haptics::CAudioOut::EState m_eHDLast = Haptics::CAudioOut::EState::Closed;
    std::uint64_t m_iHDRetryMs = 0;
    std::wstring  m_sHDLastError;

    //The effect UScript last asked for on each trigger, as text, so a
    //strength change or a reload can re-derive the block.
    std::wstring      m_sTriggerRight = L"off";
    std::wstring      m_sTriggerLeft  = L"off";
    Haptics::STrigger m_TriggerRight  = Haptics::TriggerOff();
    Haptics::STrigger m_TriggerLeft   = Haptics::TriggerOff();
    bool m_bTriggerRightDirty = false; //wanted effect not yet on the pad
    bool m_bTriggerLeftDirty  = false;
    bool m_bTriggersLive      = false; //the pad holds effects this launcher sent
    bool m_bHapticsSilenced   = true;  //outputs are zeroed (no focus, disabled, or not started)
    bool m_bLoggedRumbleFail  = false;
    bool m_bLoggedTriggerFail = false;
    bool m_bLoggedScriptHello = false;
    bool m_bRumbleNudge       = false;
    int  m_iLastRumbleLow     = 0;     //last strengths sent, 0..255; -1 forces a resend
    int  m_iLastRumbleHigh    = 0;
    std::uint64_t m_iLastRumbleSendMs = 0;

    struct SActiveKick
    {
        Haptics::SKick Kick;
        double dStartMs   = 0.0;
        int    iLastLevel = -1; //strength last sent, so a step goes out once
        bool   bActive    = false;
    };
    SActiveKick m_KickRight;
    SActiveKick m_KickLeft;

    void LoadHaptics();
    void LoadHapticSamples();
    void TickKick(SDL_Gamepad* pPad, SActiveKick& Kick, bool bRight, double dNowMs);
    void RebuildTriggers();
    void HapticsTick(SDL_Gamepad* pPad, bool bHasFocus);
    void HDTick(SDL_Gamepad* pPad);
    void HapticsSilence(SDL_Gamepad* pPad);
    int  TriggerThresholdFor(bool bRight) const;

    //Helpers

    //Reads every key from [DXController.ControllerSettings] into the
    //corresponding members and clamps the curve parameters into their
    //valid ranges. Called from the constructor and from Reload().
    void LoadSettings();

    //Builds m_ResolvedButtonKeys from the compiled-in default button map (see
    //kButtonMap in Gamepad.cpp) layered under [DXController.GamepadButtonMap]
    //overrides, then backfills the ini section with any SDL button name it
    //didn't already contain (spec sec4). Called from Init() and Reload();
    //requires m_pViewport for EInputKey name resolution -- SDL button names
    //still resolve without it, but ini lines naming a key by name (rather
    //than a bare numeric byte) are rejected until a viewport is available.
    void LoadButtonMap();

    //Rebuilds m_AxisMap from [DXController.GamepadAxisMap]. Runs after
    //LoadButtonMap(): an entry whose destination collides with a fixed
    //stick/trigger slot, a resolved button mapping, or an earlier accepted
    //axis entry is logged and dropped (later line loses). Invalid source
    //names, slots and parameters are logged and ignored. No backfill.
    void LoadAxisMap();

    //Enables SDL_SENSOR_GYRO/ACCEL on the pad exactly when the axis map binds
    //that source kind, and disables them again when it stops. Applied to every
    //open pad (any of them may become active) on pad open and on Reload.
    void ApplyPadSensors(SOpenPad& Pad);
    void ApplyPadSensors();

    //Drains SDL's event queue: opens/closes pads on hotplug and moves the
    //active-pad selection to whichever pad the user just touched. Emits only
    //the releases/flushes that a disconnect or an active-pad change owes the
    //engine; all emission proper comes from the snapshot in Poll().
    void ProcessEvents(UEngine* pEngine, UViewport* pViewport);

    //Makes iPadId active, first releasing/flushing everything the outgoing pad
    //still holds so a mid-hold switch can't leave stuck input. No-op if iPadId
    //is already active or isn't open.
    void SetActivePad(UEngine* pEngine, UViewport* pViewport, std::uint32_t iPadId);

    //The open pad matching m_iActivePadId, or null when none is active.
    SDL_Gamepad* GetActivePad() const;

    //sDesc of an open pad, for log lines. L"(not open)" when iId isn't open.
    const wchar_t* OpenPadDesc(std::uint32_t iId) const;

    void ClosePad(std::uint32_t iPadId);

    //Zeroes every held button/axis and the cached raw magnitudes. Used by the
    //focus-loss, disconnect and pad-switch paths.
    void ReleaseAll(UEngine* pEngine, UViewport* pViewport);

    //The Elite-paddle seam (spec §7): the one point where a supplemental
    //button source may OR extra bits into the snapshot mask. Returns 0 --
    //this is structure only, no supplement is wired up.
    std::uint32_t SupplementalButtonMask(SDL_Gamepad* pPad) const;

    void EmitButtonChanges(UEngine* pEngine, UViewport* pViewport, std::uint32_t iNewButtons);
    void ReleaseHeldButtons(UEngine* pEngine, UViewport* pViewport);

    //Emits IST_Axis(eKey, 0.0f) for every analog channel whose cached prev
    //is non-zero, then zeros the prev. Used by the focus-loss and disconnect
    //paths so scripts see a clean release rather than a stuck last value.
    void FlushHeldAxes(UEngine* pEngine, UViewport* pViewport);

    //Reads each mapped source off pPad and emits it as
    //clamp(deadzone(source) * Scale, -1000, 1000) with the same zero-edge
    //contract the fixed axes use (spec §5). Sets bOutActivity when a
    //non-sensor entry emits a non-zero value -- gyro/accel are deliberately
    //excluded from the pad-activity signal (spec §6): a pad resting on a desk
    //registers small rates, and counting them would hide a mousing user's
    //cursor.
    void EmitAxisMap(UEngine* pEngine, UViewport* pViewport, SDL_Gamepad* pPad, bool& bOutActivity);

    //Logs, once per pad, every joyaxis.N the active pad cannot satisfy
    //(N >= its joystick's axis count) -- otherwise such an entry reads as a
    //constant zero with nothing to explain it. Counterpart to the missing-
    //sensor log in ApplyPadSensors; iNumAxes is the active pad's axis count.
    void ReportUnsatisfiedJoyAxes(int iNumAxes);

    //Emits IST_Axis(0.0f) for every axis-map entry holding a non-zero value,
    //then zeros it -- FlushHeldAxes' counterpart for the ini-mapped sources,
    //called from ReleaseAll (focus loss, disconnect, pad switch, reload).
    void FlushAxisMap(UEngine* pEngine, UViewport* pViewport);

    //Emits IST_Axis on (eKeyX, eKeyY) after applying radial deadzone with the
    //given iDeadzone parameter (Sint16 magnitude), then applying the configured
    //response curve to the post-deadzone magnitude (direction preserved), then
    //scaling the output magnitude by fScale (1.0 = full axis range).
    //Stores resulting values in fOutX/fOutY (zero when inside the deadzone),
    //in -1000..1000 axis units. iRawX/iRawY are in SDL's Sint16 range but taken
    //as int: the caller negates SDL's positive-down Y, which overflows Sint16.
    void EmitStickAxes(UEngine* pEngine, UViewport* pViewport,
                       int iRawX, int iRawY, int iDeadzone, const SStickCurve& Curve,
                       float fScale,
                       EInputKey eKeyX, EInputKey eKeyY,
                       float& fOutX, float& fOutY,
                       float fAddX = 0.0f, float fAddY = 0.0f);

    //Returns post-threshold value in [0, 1000]. Emits IST_Axis(eKey, fOut) when
    //fOut is non-zero, or IST_Axis(eKey, 0.0f) on the non-zero -> zero edge
    //(when fOut is zero but fPrev is non-zero). Caller passes the previous
    //tick's cached value as fPrev and SDL's 0..32767 trigger value as iRaw.
    float EmitTriggerAxis(UEngine* pEngine, UViewport* pViewport,
                          int iRaw, int iThreshold, float fPrev, EInputKey eKey);
};
