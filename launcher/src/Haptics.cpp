#include "Haptics.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <utility>

namespace Haptics
{

namespace
{
    float Clamp(const float f, const float fLo, const float fHi)
    {
        return std::min(fHi, std::max(fLo, f));
    }

    int ClampInt(const int i, const int iLo, const int iHi)
    {
        return std::min(iHi, std::max(iLo, i));
    }

    bool Fail(std::wstring* const psErr, const std::wstring& sMsg)
    {
        if (psErr)
        {
            *psErr = sMsg;
        }
        return false;
    }

    std::wstring Trim(const std::wstring& s)
    {
        size_t iStart = 0;
        size_t iEnd = s.size();
        while (iStart < iEnd && std::iswspace(s[iStart]))
        {
            ++iStart;
        }
        while (iEnd > iStart && std::iswspace(s[iEnd - 1]))
        {
            --iEnd;
        }
        return s.substr(iStart, iEnd - iStart);
    }

    std::wstring Lower(std::wstring s)
    {
        for (wchar_t& c : s)
        {
            c = static_cast<wchar_t>(std::towlower(c));
        }
        return s;
    }

    std::vector<std::wstring> SplitOn(const std::wstring& s, const wchar_t cSep)
    {
        std::vector<std::wstring> Parts;
        size_t iStart = 0;
        for (;;)
        {
            const size_t iAt = s.find(cSep, iStart);
            if (iAt == std::wstring::npos)
            {
                Parts.push_back(s.substr(iStart));
                break;
            }
            Parts.push_back(s.substr(iStart, iAt - iStart));
            iStart = iAt + 1;
        }
        return Parts;
    }

    std::vector<std::wstring> Words(const std::wstring& s)
    {
        std::vector<std::wstring> Out;
        size_t i = 0;
        while (i < s.size())
        {
            while (i < s.size() && std::iswspace(s[i]))
            {
                ++i;
            }
            const size_t iStart = i;
            while (i < s.size() && !std::iswspace(s[i]))
            {
                ++i;
            }
            if (i > iStart)
            {
                Out.push_back(s.substr(iStart, i - iStart));
            }
        }
        return Out;
    }

    bool ParseNumber(const std::wstring& s, float* const pfOut)
    {
        if (s.empty())
        {
            return false;
        }
        wchar_t* pEnd = nullptr;
        const double d = std::wcstod(s.c_str(), &pEnd);
        if (pEnd == s.c_str() || *pEnd != L'\0' || !std::isfinite(d))
        {
            return false;
        }
        *pfOut = static_cast<float>(d);
        return true;
    }

    bool ParseWhole(const std::wstring& s, int* const piOut)
    {
        float f = 0.0f;
        if (!ParseNumber(s, &f) || f != std::floor(f) || f < -100000.0f || f > 100000.0f)
        {
            return false;
        }
        *piOut = static_cast<int>(f);
        return true;
    }

    bool ParseLayer(const std::vector<std::wstring>& Tokens, SLayer* const pOut, std::wstring* const psErr)
    {
        SLayer Layer;
        const std::wstring& sType = Tokens[0];
        if      (sType == L"click") Layer.eType = ELayer::Click;
        else if (sType == L"tone")  Layer.eType = ELayer::Tone;
        else if (sType == L"noise") Layer.eType = ELayer::Noise;
        else return Fail(psErr, L"unknown segment '" + sType + L"'");

        if (Tokens.size() < 2)
        {
            return Fail(psErr, sType + L" needs a frequency");
        }
        const std::wstring& sFreq = Tokens[1];
        if (Layer.eType == ELayer::Noise)
        {
            const size_t iDash = sFreq.find(L'-', 1);
            if (iDash == std::wstring::npos ||
                !ParseNumber(sFreq.substr(0, iDash), &Layer.fHz) ||
                !ParseNumber(sFreq.substr(iDash + 1), &Layer.fToHz) ||
                Layer.fToHz <= Layer.fHz)
            {
                return Fail(psErr, L"noise needs a band like 180-420, got '" + sFreq + L"'");
            }
        }
        else
        {
            const size_t iSweep = sFreq.find(L'>');
            const bool bSweep = iSweep != std::wstring::npos;
            const size_t iRange = sFreq.find(L'-', 1);
            if (bSweep && Layer.eType == ELayer::Click)
            {
                return Fail(psErr, L"a click has one frequency, got '" + sFreq + L"'");
            }
            if (iRange != std::wstring::npos)
            {
                //A grained click draws each grain's pitch from a range.
                if (Layer.eType != ELayer::Click ||
                    !ParseNumber(sFreq.substr(0, iRange), &Layer.fHz) ||
                    !ParseNumber(sFreq.substr(iRange + 1), &Layer.fToHz) ||
                    Layer.fToHz <= Layer.fHz)
                {
                    return Fail(psErr, L"bad frequency '" + sFreq + L"'");
                }
            }
            else if (!ParseNumber(bSweep ? sFreq.substr(0, iSweep) : sFreq, &Layer.fHz) ||
                (bSweep && !ParseNumber(sFreq.substr(iSweep + 1), &Layer.fToHz)))
            {
                return Fail(psErr, L"bad frequency '" + sFreq + L"'");
            }
        }
        if (Layer.fHz < 1.0f || Layer.fHz > 2000.0f || Layer.fToHz < 0.0f || Layer.fToHz > 2000.0f)
        {
            return Fail(psErr, L"frequency out of range in '" + sFreq + L"'");
        }

        for (size_t i = 2; i < Tokens.size(); ++i)
        {
            const std::wstring& sTok = Tokens[i];
            float fValue = 0.0f;
            if (sTok.size() < 2 || !ParseNumber(sTok.substr(1), &fValue))
            {
                return Fail(psErr, L"bad parameter '" + sTok + L"'");
            }
            switch (sTok[0])
            {
            case L'a': Layer.fAmp      = Clamp(fValue, 0.0f, 1.0f);      break;
            case L'd': Layer.fDecayMs  = Clamp(fValue, 1.0f, 5000.0f);   break;
            case L'k': Layer.fAttackMs = Clamp(fValue, 0.0f, 2000.0f);   break;
            case L'h': Layer.fHoldMs   = Clamp(fValue, 0.0f, 5000.0f);   break;
            case L'c': Layer.fCycles   = Clamp(fValue, 0.5f, 50.0f);     break;
            case L'p': Layer.fPan      = Clamp(fValue, -1.0f, 1.0f);     break;
            case L'@': Layer.fDelayMs  = Clamp(fValue, 0.0f, 5000.0f);   break;
            case L'w':
                if (Layer.eType == ELayer::Noise)
                {
                    return Fail(psErr, L"a noise layer has no shape, got '" + sTok + L"'");
                }
                if (fValue != std::floor(fValue) || fValue < 0.0f || fValue > 3.0f)
                {
                    return Fail(psErr, L"shape is 0 sine, 1 triangle, 2 square or 3 stepped noise, got '" + sTok + L"'");
                }
                Layer.iShape = static_cast<int>(fValue);
                break;
            case L'l': Layer.fLfoHz       = Clamp(fValue, 0.0f, 200.0f); break;
            case L'm': Layer.fLfoDepth    = Clamp(fValue, 0.0f, 1.0f);   break;
            case L'j': Layer.fJitter      = Clamp(fValue, 0.0f, 1.0f);   break;
            case L's': Layer.fSpread      = Clamp(fValue, -1.0f, 1.0f);  break;
            case L'v': Layer.fMinStrength = Clamp(fValue, 0.0f, 2.0f);   break;
            case L'n':
                if (Layer.eType != ELayer::Click)
                {
                    return Fail(psErr, L"only a click has grains, got '" + sTok + L"'");
                }
                if (fValue != std::floor(fValue) || fValue < 1.0f)
                {
                    return Fail(psErr, L"grains is a whole number from 1, got '" + sTok + L"'");
                }
                Layer.nGrains = static_cast<int>(Clamp(fValue, 1.0f, static_cast<float>(kMaxGrains)));
                break;
            case L't':
                if (Layer.eType != ELayer::Click)
                {
                    return Fail(psErr, L"only a click's grains have a span, got '" + sTok + L"'");
                }
                Layer.fSpanMs = Clamp(fValue, 0.0f, 2000.0f);
                break;
            case L'g':
                if (Layer.eType != ELayer::Tone)
                {
                    return Fail(psErr, L"only a tone glides, got '" + sTok + L"'");
                }
                if (fValue != 0.0f && fValue != 1.0f)
                {
                    return Fail(psErr, L"glide is 0 (during the decay) or 1 (over the rise and hold), got '" + sTok + L"'");
                }
                Layer.iGlide = static_cast<int>(fValue);
                break;
            default:
                return Fail(psErr, L"unknown parameter '" + sTok + L"'");
            }
        }
        if (Layer.eType == ELayer::Click && Layer.nGrains > 1 && !(Layer.fSpanMs > 0.0f))
        {
            return Fail(psErr, L"grains need a span to scatter over, like n12 t140");
        }
        if (Layer.eType == ELayer::Click && Layer.fToHz > 0.0f && Layer.nGrains < 2)
        {
            return Fail(psErr, L"a click's pitch range needs grains to draw from it, like n12 t140");
        }
        if (Layer.iGlide == 1 && !(Layer.fToHz > 0.0f))
        {
            return Fail(psErr, L"g1 needs a sweep like 50>150 to glide along");
        }
        *pOut = Layer;
        return true;
    }

    float SoftClip(const float f)
    {
        constexpr float kKnee = 0.7f;
        if (f <= 0.0f)
        {
            return 0.0f;
        }
        if (f <= kKnee)
        {
            return f;
        }
        return kKnee + (1.0f - kKnee) * std::tanh((f - kKnee) / (1.0f - kKnee));
    }

    int ScaleLevel(const int iLevel, const float fScale)
    {
        if (iLevel <= 0 || fScale <= 0.0f)
        {
            return 0;
        }
        const int iScaled = static_cast<int>(std::lround(static_cast<float>(iLevel) * std::min(1.0f, fScale)));
        return ClampInt(iScaled, 1, 8);
    }

    void PackZones(STrigger& Trigger, const std::uint8_t iMode, const int iFrom, const int iLevel)
    {
        std::uint32_t iActive = 0;
        std::uint32_t iPacked = 0;
        for (int i = ClampInt(iFrom, 0, 9); i < 10; ++i)
        {
            iActive |= 1u << i;
            iPacked |= static_cast<std::uint32_t>((iLevel - 1) & 7) << (3 * i);
        }
        Trigger.Block[0] = iMode;
        Trigger.Block[1] = static_cast<std::uint8_t>(iActive & 0xFF);
        Trigger.Block[2] = static_cast<std::uint8_t>((iActive >> 8) & 0xFF);
        for (int i = 0; i < 4; ++i)
        {
            Trigger.Block[static_cast<size_t>(3 + i)] = static_cast<std::uint8_t>((iPacked >> (8 * i)) & 0xFF);
        }
    }

    struct SBuiltin
    {
        const wchar_t* pszName;
        const wchar_t* pszText;
    };

    // Starting values, tuned by feel from here. "combat" recipes halve the
    // "ambient" ones for a few seconds so footsteps don't mask a fight.
    const SBuiltin kBuiltins[] =
    {
        // Weapons
        { L"shot_pistol",   L"combat; click 260 a1 p0.5; tone 95>62 d26 a0.75 p0.5; noise 180-420 d14 a0.35 @8 p0.6" },
        { L"shot_stealth",  L"combat; click 220 a0.55 p0.5; tone 80>60 d14 a0.4 p0.5" },
        { L"shot_rifle",    L"combat; click 280 a0.8 p0.5; tone 90>60 d18 a0.6 p0.5" },
        { L"shot_shotgun",  L"combat; click 240 a1 p0.4; tone 70>38 d60 a1 p0.3; noise 60-300 d45 a0.6 @6" },
        { L"shot_sniper",   L"combat; click 300 a1 p0.5; tone 80>40 d70 a1 p0.4; noise 120-400 d30 a0.4 @10" },
        { L"shot_heavy",    L"combat; tone 60>30 k4 d140 a1; noise 40-200 k6 d120 a0.7" },
        { L"shot_plasma",   L"combat; tone 140>60 k3 d60 a0.8 p0.4; noise 200-500 d50 a0.5" },
        { L"shot_flame",    L"combat; noise 80-260 k10 d60 a0.45 p0.4" },
        { L"shot_dart",     L"combat; click 300 a0.7 p0.5; tone 120>90 d16 a0.4 p0.5" },
        { L"shot_prod",     L"combat; noise 250-520 k2 d40 a0.7 p0.5; tone 120 d25 a0.4 p0.5" },
        { L"shot_throw",    L"click 200 a0.5 p0.5; tone 70 d20 a0.3 p0.5" },
        { L"melee_swing",   L"noise 100-260 k18 d30 a0.35 p0.5" },
        { L"melee_hit",     L"combat; click 200 a0.9 p0.5; tone 70>45 d35 a0.8 p0.4" },
        { L"dry_fire",      L"click 320 a0.7 p0.6; tone 240 d10 a0.2 p0.6" },
        { L"reload_out",    L"noise 150-400 k6 d10 a0.25 p-0.2; click 220 a0.6 @18 p-0.2" },
        { L"reload_in",     L"noise 150-400 k8 d10 a0.2 p-0.2; click 240 a0.7 @20 p0.2" },
        // Damage taken
        { L"hit_bullet",    L"combat; click 170 a1; tone 60>40 k1 d60 a1; noise 40-140 d50 a0.5" },
        { L"hit_blunt",     L"combat; tone 55>35 k2 d70 a1; noise 40-120 d40 a0.4" },
        { L"hit_explosion", L"combat; tone 50>28 k2 d180 a1; noise 25-140 k10 d300 a0.7" },
        { L"hit_burn",      L"combat; noise 120-380 k8 d90 a0.6" },
        { L"hit_shock",     L"combat; noise 260-560 k1 d120 a0.8; tone 180 d60 a0.4" },
        { L"hit_gas",       L"noise 180-420 k4 d50 a0.35" },
        { L"hit_poison",    L"tone 45>32 k10 d120 a0.5" },
        { L"hit_drown",     L"tone 42>30 k20 d160 a0.7" },
        // Movement
        { L"land",          L"tone 50>34 k3 d55 a1; noise 40-140 d35 a0.4" },
        { L"jump",          L"tone 70 k2 d14 a0.25" },
        { L"step_soft",     L"ambient; tone 58>48 k4 d20 a0.3" },
        { L"step_earth",    L"ambient; tone 62>50 k3 d18 a0.6; noise 80-220 k2 d16 a0.2" },
        { L"step_metal",    L"ambient; click 300 a0.6; tone 120>100 d24 a0.5; tone 70 k2 d12 a0.35" },
        { L"step_tile",     L"ambient; click 320 c1.5 a0.7; tone 88 k1 d9 a0.55" },
        { L"step_wood",     L"ambient; click 260 a0.55; tone 105>95 k1 d26 a0.45; tone 68 k2 d14 a0.4" },
        { L"step_stone",    L"ambient; tone 70>58 k2 d14 a0.7; click 240 a0.3" },
        { L"step_water",    L"ambient; tone 44 k3 d26 a0.45; noise 80-260 k3 d32 a0.45" },
        { L"water_enter",   L"tone 44 k3 d30 a0.6; noise 80-300 k4 d80 a0.6" },
        // Body
        { L"heartbeat",     L"ambient; tone 48>36 k6 d35 a0.6 p-0.5; tone 44>34 k6 d30 a0.4 p-0.5 @240" },
        { L"breath",        L"ambient; tone 40>30 k40 d120 a0.5" },
        // Tools and augmentations
        { L"pick_tick",     L"click 300 a0.5 p0.5; tone 180 d8 a0.2 p0.5" },
        { L"pick_done",     L"click 220 a0.9; tone 80>60 d40 a0.7 @6" },
        { L"hack_tick",     L"click 340 a0.4 p0.5; noise 300-560 d12 a0.2 p0.5" },
        { L"hack_done",     L"tone 120>200 k10 d60 a0.6; click 300 a0.6 @70" },
        { L"aug_on",        L"tone 60>150 k60 d60 a0.5" },
        { L"aug_off",       L"tone 150>60 k10 d90 a0.4" },
        // World and interface
        { L"shake",         L"tone 45>30 k8 d160 a1; noise 30-120 k8 d200 a0.6" },
        { L"pickup",        L"click 280 a0.35; tone 160 d10 a0.15" },
        { L"detect",        L"click 330 a0.5; tone 200 d10 a0.2" },
        { L"ui_tick",       L"click 320 a0.3" },
        { L"ui_confirm",    L"click 260 a0.5; tone 140 d12 a0.25 @3" },
        { L"ui_deny",       L"tone 70>55 k3 d40 a0.5" },
    };

    // The HD versions, for waveform output:
    //  - Shots: full level at once,
    //    a plateau at 55-60 Hz held 20-150 ms by weight (the rifle's is 90 Hz),
    //    then a lower, rougher tail at 20-50 Hz; the plasma gun is one 60 Hz swell.
    //  - Handling: a magazine out is 150 Hz and falls
    //    away, a magazine in swells at 45 Hz into its seat, a cock rises at
    //    250 Hz, each about 100 ms and well under a shot.
    //  - Hits: 60 Hz, a 20-40 ms swell to
    //    full, held, then a second swell; bigger hits add a held tail and
    //    aftershocks, gated here by the cue's strength (the damage). The side
    //    of the hit plays first and hands across.
    //  - Explosions, fire and shock: long surging 50-130 Hz swells,
    //    crackling 55-105 Hz, and irregular 85-370 Hz buzz on each side.
    //  - Footsteps: one actuator per foot, in three families, because by
    //    vibration alone people tell the families apart far better than the
    //    floors inside one. Each floor's attack, length and impacts follow the
    //    game's own step sounds for it.
    //    Hard floors (stone, tile, wood, metal) are a heel tap and a quieter toe
    //    tap, each a cycle or two, over in about 60 ms: more vibration reads as
    //    softer ground, so a hard floor gets little of it. Stone is the highest
    //    and has no tail, tile sits lower, wood has a short hollow tail and
    //    metal a ring.
    //    Carpet is one pitch with a slow rise and no click: a soft double swell.
    //    Earth and grass are loose ground: a scatter of single-cycle grains at
    //    random pitches over 150 ms, different every step.
    //    Water follows the RDR2 mod's tuned recipe.
    //  - Landing: a
    //    65 Hz swell; harder landings go lower and longer.
    //  - Melee: a 50-70 ms full-level 60-70 Hz
    //    jolt that hands from side to side; a swing is a rising 40-55 Hz push.
    //  - Tools and switches: a 30 Hz tick per step, a 25-35 Hz thump on unlock,
    //    a bright 120 Hz tap on one side and a low thump on the other.
    //  - Heartbeat (the RDR2 mod), breath and set-piece shakes: low swells with a slow
    //    modulator. Low cues use triangle or square shapes, whose harmonics
    //    keep 25-45 Hz content above the hand's threshold.
    // The lock and
    // hack ticks, the breath and the assault rifle are one tick, swell or shot,
    // sized to how often PadHaptics plays them; footsteps, ticks, breaths and
    // the automatic guns vary a little each play.
    struct SHDBuiltin
    {
        const wchar_t* pszName;
        const wchar_t* pszText;
    };

    const SHDBuiltin kHDBuiltins[] =
    {
        // Weapons
        { L"shot_pistol",   L"combat; vary 0.04 0.12; tone 58 k10 h60 d40 a1 p0.1; tone 45 w1 k20 h100 d80 a0.25 @110; tone 190 w3 k40 h300 d150 a0.22 j0.6 l25 @150" },
        { L"shot_stealth",  L"combat; click 60 a0.9 p0.3; tone 120 k1 d6 a0.3 p0.5" },
        { L"shot_rifle",    L"combat; vary 0.04 0.12; tone 90 k1 h25 d10 a1 p0.4; tone 30 w3 k10 h50 d25 a0.38 j0.6 l40 @30" },
        { L"shot_shotgun",  L"combat; tone 58 k1 h150 d30 a1; tone 22 w3 k20 h200 d200 a0.6 j0.7 l12 p0.6 @150; tone 45 w1 k20 h150 d150 a0.35 j0.6 l8 p0.6 @300" },
        { L"shot_sniper",   L"combat; tone 55 k1 h20 d25 a1; tone 50 k20 h280 d80 a0.12 @50" },
        { L"shot_heavy",    L"combat; tone 60 k3 h50 d20 a0.85; tone 20 w2 k10 h90 d60 a1 @150; tone 120>60 w3 k5 d200 a0.35 j0.8 l20 @260" },
        { L"shot_plasma",   L"combat; tone 60 k25 h10 d190 a1" },
        { L"shot_flame",    L"combat; tone 30 w3 k60 h900 d500 a0.7 j0.8 l12 m0.5; noise 15-60 k40 h900 d400 a0.4" },
        { L"shot_dart",     L"combat; click 120 a0.8 p0.5; tone 55 k1 h15 d20 a0.9 p0.5; tone 160>110 k1 d25 a0.3 p0.5 @5" },
        { L"shot_prod",     L"combat; noise 100-300 k5 h420 d60 a0.9 l8 m0.3" },
        { L"shot_throw",    L"click 60 a0.6 p-0.3; click 90 a0.45 p0.5 @12; tone 40>55 w1 k30 d40 a0.3 p0.5 @20" },
        { L"melee_swing",   L"tone 40>55 w1 k10 h60 d90 a0.35 m0.2 l14 p0.6; noise 120-260 k40 d40 a0.2 p0.6" },
        { L"melee_hit",     L"combat; click 180 a0.6; tone 60 k1 h45 d8 a1 p-0.4; tone 70 k5 h45 d10 a1 p0.5 @15" },
        { L"dry_fire",      L"tone 260 k48 d2 a1 p0.15; tone 120 k1 h40 d4 a0.7 l110 m1 p0.15 @55" },
        { L"reload_out",    L"tone 150 k1 h5 d22 a1 p-0.1; tone 230 k2 h15 d30 a0.65 p-0.1 @120; tone 230 w3 k10 h160 d40 a0.2 j0.4 p-0.1 @160" },
        { L"reload_in",     L"noise 250-450 k8 d12 a0.15 p-0.2; tone 45 w1 k60 h15 d12 a0.55 p0.2; click 240 a0.5 p0.2 @75; tone 255 k60 h20 d10 a0.35 p0.4 @110" },
        // Damage taken. Strength is 0.45 + damage / 40 (PadHaptics.uc), so v0.85 opens at 16
        // damage and v1.2 at 30.
        { L"hit_bullet",    L"combat; click 285 a0.5; tone 60 k25 h70 d20 a1; tone 60 k20 h60 d25 a0.9 s-0.6 @40; tone 45>35 w1 k15 h40 d40 a0.8 v0.85 @130; tone 35>28 w1 k10 h80 d80 a0.8 j0.6 l15 v1.2 @200" },
        { L"hit_blunt",     L"combat; tone 55 w1 k30 h70 d25 a1; tone 50 k25 h50 d30 a0.85 s-0.6 @50; tone 40>32 w1 k15 h60 d50 a0.8 v0.85 @150; tone 32 w1 k10 h120 d80 a0.7 j0.6 l12 v1.2 @220" },
        { L"hit_explosion", L"combat; tone 60 k2 h70 d10 a1; tone 60 k5 h80 d150 a0.9 @120; tone 42 w1 k20 h500 d500 a0.4 j0.7 l6 @250; tone 50 w3 k50 h300 d400 a0.15 j0.8 l3 p-0.7 @1100" },
        { L"hit_burn",      L"combat; tone 55 k40 h100 d20 a1 j0.3 l12; tone 55 k20 h100 d30 a0.75 j0.3 l12 @180; tone 45 w1 k20 h420 d200 a0.3 j0.3 l15 @320" },
        { L"hit_shock",     L"combat; tone 260 w3 k2 h380 d60 a0.7 j0.9 l28 p-0.3; tone 120 w3 k2 h380 d60 a0.6 j0.9 l23 p0.3; tone 80 w2 k2 h40 d30 a0.7" },
        { L"hit_gas",       L"tone 30 k1 h40 d10 a1; tone 30 k1 h30 d20 a0.7 @70; tone 50>145 g1 k2100 h200 d250 a0.45 @160" },
        { L"hit_poison",    L"tone 150>55 k20 h60 d20 a0.8 p-0.8; noise 30-400 k200 h250 d150 a0.4 p-0.8 @300; tone 140 k20 h60 d20 a1 p-0.8 @940" },
        { L"hit_drown",     L"tone 120 w1 k40 h1250 d120 a0.6 l3 m0.5 j0.6; noise 100-150 k40 h1250 d120 a0.35 l12 m0.8; tone 48 w1 k40 h1250 d120 a0.35 l1.4 m1" },
        // Movement
        { L"land",          L"click 135 a0.4; tone 65 k25 h40 d20 a0.75; tone 50>38 w1 k5 h40 d60 a0.8 v0.7 @40; tone 34>26 w1 k10 h100 d150 a0.9 j0.4 l9 v1 @80" },
        { L"jump",          L"tone 50 w1 k20 h20 d20 a0.3" },
        // Carpet is the faintest floor: a0.3, and ref 0.75 where the others have 0.45, so a
        // recorded wave is quieter too.
        { L"step_soft",     L"ambient; alternate 0.85; ref 0.75; tone 55 k30 d16 a0.3; tone 50 k30 d16 a0.15 @70" },
        { L"step_earth",    L"ambient; alternate 0.85; ref 0.45; click 150-320 n11 t150 j0.6 a0.45; tone 60 k20 d14 a0.2" },
        { L"step_metal",    L"ambient; alternate 0.85; ref 0.45; vary 0.06 0.2; click 300 c2 a0.45; tone 230>210 k1 d5 a0.5; tone 255 k2 d35 a0.18 @6; click 280 a0.2 @55" },
        { L"step_tile",     L"ambient; alternate 0.85; ref 0.45; click 200 c1.5 a0.6; tone 170>140 k1 d4 a0.45; click 180 a0.25 @60" },
        { L"step_wood",     L"ambient; alternate 0.85; ref 0.45; click 170 c1.5 a0.45; tone 110>85 k1 d10 a0.55; click 150 a0.2 @55" },
        { L"step_stone",    L"ambient; alternate 0.85; ref 0.45; vary 0.06 0.2; click 280 c1.5 a0.6; tone 240>190 k1 d3 a0.5; click 250 a0.3 @50" },
        { L"step_water",    L"ambient; alternate 0.85; ref 0.45; noise 170-260 k100 h150 d100 a0.8; tone 35 w1 k20 h300 d80 a0.15 @350" },
        { L"water_enter",   L"tone 50>30 w1 k3 h60 d150 a0.9; tone 220 w3 k20 h200 d250 a0.4 j0.7 l25 @30; noise 40-200 k5 d250 a0.4" },
        // Body
        { L"heartbeat",     L"ambient; tone 48>38 w1 k8 h40 d45 a0.85 p-0.5; tone 44>35 w1 k8 h30 d40 a0.6 p-0.5 @240" },
        { L"breath",        L"ambient; vary 0.05 0.25; tone 30 w1 k380 h40 d25 a0.45" },
        // Tools and augmentations
        { L"pick_tick",     L"vary 0.05 0.25; noise 220-250 k5 h25 d12 a0.9 p0.5; tone 28 w1 k3 h15 d12 a0.5 p0.5" },
        { L"pick_done",     L"click 200 a0.7; tone 35 w1 k1 h20 d40 a0.85 @5; tone 90>60 k5 d60 a0.4 @10" },
        { L"hack_tick",     L"vary 0.05 0.25; tone 28 w1 k5 h25 d12 a1 p0.5; tone 200 w3 k5 h20 d12 a0.3 j0.5 p0.5" },
        { L"hack_done",     L"noise 100-360 k280 h20 d80 a0.9 p-0.2 @80" },
        { L"aug_on",        L"tone 60 k10 h10 d10 a0.65; tone 70 k5 h10 d10 a1 @115; tone 92 w1 k10 h170 d60 a0.28 j0.5 l20 @140; tone 310 k20 h100 d30 a0.05 @560" },
        { L"aug_off",       L"tone 22 w2 k20 h30 d25 a0.4 p-0.6; tone 150>60 k10 h20 d70 a0.3 @20; tone 120 k5 h20 d15 a0.3 p0.6 @60" },
        // World and interface
        { L"shake",         L"tone 62 k40 h200 d350 a1 j0.6 l6; tone 75 w1 k100 h700 d250 a0.25 j0.8 l4 @200" },
        { L"pickup",        L"tone 45>260 k20 h15 d30 a0.75" },
        { L"detect",        L"tone 50 w1 k10 h560 d80 a0.9 l14 m0.3" },
        { L"ui_tick",       L"tone 195 k1 h25 d5 a0.3" },
        { L"ui_confirm",    L"tone 195 k1 h20 d5 a0.3; tone 30 w1 k1 h20 d25 a0.5 @10" },
        { L"ui_deny",       L"tone 70>55 w1 k3 h40 d40 a0.5; tone 70>55 w1 k3 h40 d40 a0.5 @150" },
    };
}

bool ParseRecipe(const wchar_t* const pszText, SRecipe* const pOut, std::wstring* const psErr)
{
    if (!pszText || !pOut)
    {
        return Fail(psErr, L"no recipe text");
    }
    SRecipe Recipe;
    for (const std::wstring& sRaw : SplitOn(pszText, L';'))
    {
        const std::vector<std::wstring> Tokens = Words(Lower(Trim(sRaw)));
        if (Tokens.empty())
        {
            continue;
        }
        if (Tokens[0] == L"ambient" && Tokens.size() == 1)
        {
            Recipe.bAmbient = true;
        }
        else if (Tokens[0] == L"combat" && Tokens.size() == 1)
        {
            Recipe.bCombat = true;
        }
        else if (Tokens[0] == L"gain")
        {
            float fGain = 0.0f;
            if (Tokens.size() != 2 || !ParseNumber(Tokens[1], &fGain))
            {
                return Fail(psErr, L"gain needs one number");
            }
            Recipe.fGain = Clamp(fGain, 0.0f, 4.0f);
        }
        else if (Tokens[0] == L"alternate")
        {
            float fAmount = 0.0f;
            if (Tokens.size() != 2 || !ParseNumber(Tokens[1], &fAmount))
            {
                return Fail(psErr, L"alternate needs one number, 0..1");
            }
            Recipe.fAlternate = Clamp(fAmount, 0.0f, 1.0f);
        }
        else if (Tokens[0] == L"ref")
        {
            float fRef = 0.0f;
            if (Tokens.size() != 2 || !ParseNumber(Tokens[1], &fRef) || fRef <= 0.0f)
            {
                return Fail(psErr, L"ref needs one strength above 0");
            }
            Recipe.fRef = Clamp(fRef, 0.05f, 4.0f);
        }
        else if (Tokens[0] == L"vary")
        {
            float fPitch = 0.0f, fLevel = 0.0f;
            if (Tokens.size() != 3 || !ParseNumber(Tokens[1], &fPitch) || !ParseNumber(Tokens[2], &fLevel) ||
                fPitch < 0.0f || fPitch > 0.5f || fLevel < 0.0f || fLevel >= 1.0f)
            {
                return Fail(psErr, L"vary needs a pitch range 0..0.5 and a level range 0..below 1");
            }
            Recipe.fVaryPitch = fPitch;
            Recipe.fVaryLevel = fLevel;
        }
        else
        {
            SLayer Layer;
            if (!ParseLayer(Tokens, &Layer, psErr))
            {
                return false;
            }
            Recipe.Layers.push_back(Layer);
        }
    }
    if (Recipe.Layers.empty())
    {
        return Fail(psErr, L"a recipe needs at least one layer");
    }
    *pOut = Recipe;
    return true;
}

size_t BuiltinCount()
{
    return sizeof(kBuiltins) / sizeof(kBuiltins[0]);
}

const wchar_t* BuiltinName(const size_t i)
{
    return i < BuiltinCount() ? kBuiltins[i].pszName : L"";
}

const wchar_t* BuiltinText(const size_t i)
{
    return i < BuiltinCount() ? kBuiltins[i].pszText : L"";
}

size_t HDBuiltinCount()
{
    return sizeof(kHDBuiltins) / sizeof(kHDBuiltins[0]);
}

const wchar_t* HDBuiltinName(const size_t i)
{
    return i < HDBuiltinCount() ? kHDBuiltins[i].pszName : L"";
}

const wchar_t* HDBuiltinText(const wchar_t* const pszName)
{
    if (!pszName)
    {
        return nullptr;
    }
    for (const SHDBuiltin& Entry : kHDBuiltins)
    {
        if (std::wcscmp(Entry.pszName, pszName) == 0)
        {
            return Entry.pszText;
        }
    }
    return nullptr;
}

namespace
{
    std::uint32_t ReadLE(const std::uint8_t* const p, const int nBytes)
    {
        std::uint32_t u = 0;
        for (int i = 0; i < nBytes; ++i)
        {
            u |= static_cast<std::uint32_t>(p[i]) << (8 * i);
        }
        return u;
    }
}

bool ParseWav(const void* const pData, const size_t nBytes, SSample* const pOut, std::wstring* const psErr)
{
    if (!pData || !pOut || nBytes < 12)
    {
        return Fail(psErr, L"not a WAV file (too short)");
    }
    const std::uint8_t* const p = static_cast<const std::uint8_t*>(pData);
    if (std::memcmp(p, "RIFF", 4) != 0 || std::memcmp(p + 8, "WAVE", 4) != 0)
    {
        return Fail(psErr, L"not a RIFF/WAVE file");
    }
    int iFormat = 0, iChannels = 0, iRate = 0, iBits = 0;
    const std::uint8_t* pSamples = nullptr;
    size_t nSampleBytes = 0;
    size_t iAt = 12;
    while (iAt + 8 <= nBytes)
    {
        const std::uint8_t* const pChunk = p + iAt;
        const size_t nChunk = ReadLE(pChunk + 4, 4);
        const size_t nAvail = nBytes - iAt - 8;
        if (std::memcmp(pChunk, "fmt ", 4) == 0)
        {
            if (nChunk < 16 || nChunk > nAvail)
            {
                return Fail(psErr, L"bad fmt chunk");
            }
            iFormat   = static_cast<int>(ReadLE(pChunk + 8, 2));
            iChannels = static_cast<int>(ReadLE(pChunk + 10, 2));
            iRate     = static_cast<int>(ReadLE(pChunk + 12, 4));
            iBits     = static_cast<int>(ReadLE(pChunk + 22, 2));
            if (iFormat == 0xFFFE)
            {
                if (nChunk < 40)
                {
                    return Fail(psErr, L"bad extensible fmt chunk");
                }
                iFormat = static_cast<int>(ReadLE(pChunk + 8 + 24, 2)); //the sub-format GUID starts with the tag
            }
        }
        else if (std::memcmp(pChunk, "data", 4) == 0)
        {
            pSamples = pChunk + 8;
            nSampleBytes = std::min(nChunk, nAvail); //a truncated last chunk still plays what it has
        }
        iAt += 8 + nChunk + (nChunk & 1);
    }
    if (iFormat == 0 || !pSamples)
    {
        return Fail(psErr, L"WAV file without fmt or data");
    }
    const bool bFloat = iFormat == 3 && iBits == 32;
    const bool bPcm = iFormat == 1 && (iBits == 8 || iBits == 16 || iBits == 24 || iBits == 32);
    if (!bFloat && !bPcm)
    {
        return Fail(psErr, L"unsupported WAV sample format");
    }
    if (iChannels < 1 || iChannels > 2)
    {
        return Fail(psErr, L"a haptic wave has one or two channels");
    }
    if (iRate < 1000 || iRate > 384000)
    {
        return Fail(psErr, L"unsupported WAV sample rate");
    }
    const size_t nPer = static_cast<size_t>(iBits / 8);
    const size_t nFrames = nSampleBytes / (nPer * static_cast<size_t>(iChannels));
    if (nFrames == 0)
    {
        return Fail(psErr, L"WAV file has no samples");
    }
    SSample Out;
    Out.iRate = iRate;
    Out.iChannels = iChannels;
    Out.Data.resize(nFrames * static_cast<size_t>(iChannels));
    for (size_t i = 0; i < Out.Data.size(); ++i)
    {
        const std::uint8_t* const q = pSamples + i * nPer;
        float f = 0.0f;
        if (bFloat)
        {
            const std::uint32_t u = ReadLE(q, 4);
            std::memcpy(&f, &u, 4);
            if (!std::isfinite(f))
            {
                f = 0.0f;
            }
        }
        else if (iBits == 8)
        {
            f = (static_cast<float>(q[0]) - 128.0f) / 128.0f;
        }
        else if (iBits == 16)
        {
            f = static_cast<float>(static_cast<std::int16_t>(ReadLE(q, 2))) / 32768.0f;
        }
        else if (iBits == 24)
        {
            const std::uint32_t u = ReadLE(q, 3);
            const std::int32_t s = static_cast<std::int32_t>(u << 8) >> 8;
            f = static_cast<float>(s) / 8388608.0f;
        }
        else
        {
            f = static_cast<float>(static_cast<double>(static_cast<std::int32_t>(ReadLE(q, 4))) / 2147483648.0);
        }
        Out.Data[i] = Clamp(f, -1.0f, 1.0f);
    }
    *pOut = std::move(Out);
    return true;
}

bool ParseSampleFileName(const std::wstring& sFile, std::wstring* const psRecipe, float* const pfMinStrength)
{
    std::wstring s = Lower(sFile);
    if (s.size() <= 4 || s.compare(s.size() - 4, 4, L".wav") != 0)
    {
        return false;
    }
    s.resize(s.size() - 4);
    //After '@' the strength takes up to one decimal point ("@0.85", "@1.0");
    //a further ".<digits>" numbers a take. Without '@', a trailing
    //".<digits>" numbers a take.
    float fMin = 0.0f;
    const size_t iAt = s.find(L'@');
    std::wstring sTail = iAt == std::wstring::npos ? s : s.substr(iAt + 1);
    const size_t iFirstDot = sTail.find(L'.');
    const size_t iTakeDot = iAt == std::wstring::npos ? sTail.rfind(L'.')
                          : (iFirstDot == std::wstring::npos ? std::wstring::npos : sTail.find(L'.', iFirstDot + 1));
    if (iTakeDot != std::wstring::npos)
    {
        if (iTakeDot + 1 >= sTail.size() || sTail.find_first_not_of(L"0123456789", iTakeDot + 1) != std::wstring::npos)
        {
            if (iAt != std::wstring::npos)
            {
                return false; //"@1.2.x"
            }
        }
        else
        {
            sTail.resize(iTakeDot);
        }
    }
    if (iAt != std::wstring::npos)
    {
        if (!ParseNumber(sTail, &fMin) || fMin < 0.0f)
        {
            return false;
        }
        s.resize(iAt);
    }
    else
    {
        s = sTail;
    }
    if (s.empty())
    {
        return false;
    }
    if (psRecipe) *psRecipe = s;
    if (pfMinStrength) *pfMinStrength = Clamp(fMin, 0.0f, 2.0f);
    return true;
}

size_t PickTake(const std::vector<STake>& Takes, const float fStrength, const std::uint32_t uRandom, const size_t iLast)
{
    if (Takes.empty())
    {
        return SIZE_MAX;
    }
    //The size: the largest minimum the strength reaches, else the smallest there is.
    float fSize = -1.0f;
    float fSmallest = Takes[0].fMinStrength;
    for (const STake& Take : Takes)
    {
        fSmallest = std::min(fSmallest, Take.fMinStrength);
        if (Take.fMinStrength <= fStrength + 1e-6f)
        {
            fSize = std::max(fSize, Take.fMinStrength);
        }
    }
    if (fSize < 0.0f)
    {
        fSize = fSmallest;
    }
    std::vector<size_t> Candidates;
    for (size_t i = 0; i < Takes.size(); ++i)
    {
        if (Takes[i].fMinStrength == fSize && (i != iLast || Takes.size() == 1))
        {
            Candidates.push_back(i);
        }
    }
    if (Candidates.empty()) //the size has one take, and it played last
    {
        return iLast;
    }
    return Candidates[uRandom % Candidates.size()];
}


namespace
{
    //The envelope LayerLevel and WaveLevel share; only a click's length differs.
    float Envelope(const SLayer& Layer, const float tMs, const float fClickMinMs, bool* const pbDone)
    {
        bool  bDone  = false;
        float fLevel = 0.0f;
        const float t = tMs - Layer.fDelayMs;
        if (t < 0.0f)
        {
            //not started
        }
        else if (Layer.eType == ELayer::Click)
        {
            const float fLenMs = std::max(fClickMinMs, Layer.fCycles * 1000.0f / Layer.fHz);
            if (t <= fLenMs)
            {
                fLevel = Layer.fAmp;
            }
            else
            {
                bDone = true;
            }
        }
        else if (t < Layer.fAttackMs)
        {
            fLevel = Layer.fAmp * (t / Layer.fAttackMs);
        }
        else if (t < Layer.fAttackMs + Layer.fHoldMs)
        {
            fLevel = Layer.fAmp;
        }
        else
        {
            const float fDecay = std::exp(-(t - Layer.fAttackMs - Layer.fHoldMs) / Layer.fDecayMs);
            if (fDecay < 0.02f)
            {
                bDone = true;
            }
            else
            {
                fLevel = Layer.fAmp * fDecay;
            }
        }
        if (pbDone)
        {
            *pbDone = bDone;
        }
        return fLevel;
    }
}

float LayerLevel(const SLayer& Layer, const float tMs, bool* const pbDone)
{
    return Envelope(Layer, tMs, kMinClickMs, pbDone);
}

float WaveLevel(const SLayer& Layer, const float tMs, bool* const pbDone)
{
    return Envelope(Layer, tMs, 0.0f, pbDone);
}

float LayerLowShare(const SLayer& Layer)
{
    float fCenter = Layer.fHz;
    if (Layer.eType == ELayer::Noise)
    {
        fCenter = std::sqrt(Layer.fHz * Layer.fToHz);
    }
    else if (Layer.eType == ELayer::Tone && Layer.fToHz > 0.0f)
    {
        fCenter = 0.5f * (Layer.fHz + Layer.fToHz);
    }
    return Clamp((kHighAboveHz - fCenter) / (kHighAboveHz - kLowBelowHz), 0.0f, 1.0f);
}

void CMixer::Start(const SRecipe& Recipe, const float fStrength, const float fPan, const double dNowMs)
{
    if (Recipe.Layers.empty() || fStrength <= 0.0f)
    {
        return;
    }
    if (m_Voices.size() >= kMaxVoices)
    {
        m_Voices.erase(m_Voices.begin());
    }
    if (Recipe.bCombat)
    {
        m_dDuckUntilMs = dNowMs + static_cast<double>(kDuckMs);
    }
    SVoice Voice;
    Voice.Recipe    = Recipe;
    Voice.fStrength = Clamp(fStrength, 0.0f, 2.0f);
    Voice.fPan      = Clamp(fPan, -1.0f, 1.0f);
    Voice.dStartMs  = dNowMs;
    m_Voices.push_back(Voice);
}

SRumble CMixer::Evaluate(const double dNowMs)
{
    constexpr float kPanShift = 0.7f;
    float fLowSum  = 0.0f;
    float fHighSum = 0.0f;
    const bool bDucking = dNowMs < m_dDuckUntilMs;

    for (size_t i = 0; i < m_Voices.size();)
    {
        const SVoice& Voice = m_Voices[i];
        const float t = static_cast<float>(dNowMs - Voice.dStartMs);
        float fLow  = 0.0f;
        float fHigh = 0.0f;
        bool  bAllDone = true;
        for (const SLayer& Layer : Voice.Recipe.Layers)
        {
            bool bDone = false;
            const float fLevel = LayerLevel(Layer, t, &bDone);
            if (!bDone)
            {
                bAllDone = false;
            }
            if (fLevel <= 0.0f)
            {
                continue;
            }
            const float fShare = LayerLowShare(Layer);
            float fL = fLevel * fShare;
            float fH = fLevel * (1.0f - fShare);
            const float fPan = Clamp(Layer.fPan + Voice.fPan, -1.0f, 1.0f);
            if (fPan < 0.0f)
            {
                const float fMove = fH * -fPan * kPanShift;
                fH -= fMove;
                fL += fMove;
            }
            else if (fPan > 0.0f)
            {
                const float fMove = fL * fPan * kPanShift;
                fL -= fMove;
                fH += fMove;
            }
            fLow  += fL;
            fHigh += fH;
        }
        if (bAllDone)
        {
            m_Voices.erase(m_Voices.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        float fScale = Voice.fStrength * Voice.Recipe.fGain;
        if (bDucking && Voice.Recipe.bAmbient)
        {
            fScale *= kDuckFactor;
        }
        fLowSum  += fLow * fScale;
        fHighSum += fHigh * fScale;
        ++i;
    }

    SRumble Out;
    Out.fLow  = SoftClip(fLowSum);
    Out.fHigh = SoftClip(fHighSum);
    return Out;
}

void CMixer::Clear()
{
    m_Voices.clear();
    m_dDuckUntilMs = 0.0;
}

float CWaveMixer::SBiquad::Run(const float x)
{
    const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1; x1 = x;
    y2 = y1; y1 = y;
    return y;
}

SRecipe Delayed(const SRecipe& Recipe, const float fDelayMs)
{
    SRecipe Out = Recipe;
    const float fAdd = Clamp(fDelayMs, 0.0f, 1000.0f);
    for (SLayer& Layer : Out.Layers)
    {
        Layer.fDelayMs += fAdd;
    }
    return Out;
}

CWaveMixer::CWaveMixer(const int iRate)
    : m_iRate(std::max(1000, iRate))
{
}

bool CWaveMixer::Admit(const SRecipe& Recipe, const float fStrength, const float fPan, const float fGain, SVoice* const pVoice)
{
    if (fStrength <= 0.0f || !(fGain > 0.0f))
    {
        return false;
    }
    if (m_Voices.size() >= kMaxVoices)
    {
        m_Voices.erase(m_Voices.begin());
    }
    if (Recipe.bCombat)
    {
        m_iDuckUntil = m_iSample + static_cast<std::uint64_t>(kDuckMs / 1000.0f * static_cast<float>(m_iRate));
    }
    float fVoicePan = Clamp(fPan, -1.0f, 1.0f);
    if (Recipe.fAlternate > 0.0f)
    {
        //An alternating recipe (footsteps): each start lands on the other
        //actuator, as a left foot and a right foot do.
        m_bAlternateRight = !m_bAlternateRight;
        fVoicePan = Clamp(fVoicePan + (m_bAlternateRight ? Recipe.fAlternate : -Recipe.fAlternate), -1.0f, 1.0f);
    }
    pVoice->Recipe    = Granulated(Recipe, m_uSeedNext); //loose ground scatters anew each start
    pVoice->fStrength = Clamp(fStrength, 0.0f, 2.0f);
    pVoice->fGain     = Clamp(fGain, 0.0f, 4.0f);
    pVoice->fPan      = fVoicePan;
    pVoice->iStart    = m_iSample;
    if (Recipe.fVaryPitch > 0.0f || Recipe.fVaryLevel > 0.0f)
    {
        //A cue that repeats (footsteps, a held gun) shifts a little each start so
        //it doesn't feel stamped. Only a varied recipe draws, so a mixer that
        //never plays one keeps its seed sequence; once one plays, later starts
        //take different (still random) seeds.
        auto Draw = [this]()
        {
            m_uSeedNext = m_uSeedNext * 1664525u + 1013904223u;
            return static_cast<float>(m_uSeedNext >> 8) / 16777215.0f;
        };
        pVoice->fPitch = 1.0f + Recipe.fVaryPitch * (2.0f * Draw() - 1.0f);
        pVoice->fGain *= 1.0f - Recipe.fVaryLevel * Draw();
        for (SLayer& Layer : pVoice->Recipe.Layers)
        {
            Layer.fHz = Clamp(Layer.fHz * pVoice->fPitch, 1.0f, 2000.0f);
            if (Layer.fToHz > 0.0f)
            {
                Layer.fToHz = Clamp(Layer.fToHz * pVoice->fPitch, 1.0f, 2000.0f);
            }
        }
    }
    return true;
}

void CWaveMixer::Start(const SRecipe& Recipe, const float fStrength, const float fPan, const float fGain)
{
    SVoice Voice;
    if (Recipe.Layers.empty() || !Admit(Recipe, fStrength, fPan, fGain, &Voice))
    {
        return;
    }
    for (const SLayer& Layer : Voice.Recipe.Layers) //the voice's copy carries this start's pitch
    {
        SLayerState State;
        if (Layer.eType == ELayer::Noise)
        {
            //Two RBJ high-passes at the band's low edge and two low-passes at its
            //high edge (Butterworth Q, 24 dB per octave each side). A single
            //band-pass lets so much white noise above the band through that its
            //zero-crossing rate lands several times above the band. The gain
            //brings the output RMS to about 0.35 of the layer's level for an
            //ideal band of that width.
            const float fRate = static_cast<float>(m_iRate);
            const float fLo = Clamp(std::min(Layer.fHz, Layer.fToHz > 0.0f ? Layer.fToHz : Layer.fHz), 1.0f, 0.4f * fRate);
            const float fHi = Clamp(std::max(Layer.fHz, Layer.fToHz), fLo + 1.0f, 0.45f * fRate);
            auto Make = [fRate](const bool bHigh, const float fHz)
            {
                const float w0 = 2.0f * 3.14159265f * fHz / fRate;
                const float fAlpha = std::sin(w0) / (2.0f * 0.7071f);
                const float c = std::cos(w0);
                const float a0 = 1.0f + fAlpha;
                SBiquad B;
                B.b0 = (bHigh ? (1.0f + c) : (1.0f - c)) / 2.0f / a0;
                B.b1 = (bHigh ? -(1.0f + c) : (1.0f - c)) / a0;
                B.b2 = B.b0;
                B.a1 = -2.0f * c / a0;
                B.a2 = (1.0f - fAlpha) / a0;
                return B;
            };
            State.Band = { Make(true, fLo), Make(true, fLo), Make(false, fHi), Make(false, fHi) };
            const float fPassed = 0.577f * std::sqrt((fHi - fLo) / (0.5f * fRate));
            State.fNoiseGain = Clamp(0.35f / std::max(fPassed, 1e-4f), 1.0f, 20.0f);
        }
        m_uSeedNext = m_uSeedNext * 1664525u + 1013904223u;
        State.uSeed = m_uSeedNext | 1u;
        m_uSeedNext = m_uSeedNext * 1664525u + 1013904223u;
        State.uJitterSeed = m_uSeedNext | 1u;
        Voice.States.push_back(State);
    }
    m_Voices.push_back(std::move(Voice));
}

void CWaveMixer::StartSample(const std::shared_ptr<const SSample>& pSample, const SRecipe& Recipe,
                             const float fStrength, const float fPan, const float fGain, const float fDelayMs)
{
    if (!pSample || pSample->Frames() == 0 || pSample->iRate <= 0 || pSample->iChannels < 1)
    {
        return;
    }
    SVoice Voice;
    if (!Admit(Recipe, fStrength, fPan, fGain, &Voice))
    {
        return;
    }
    Voice.pSample = pSample;
    Voice.dStep = static_cast<double>(pSample->iRate) / static_cast<double>(m_iRate) * static_cast<double>(Voice.fPitch);
    Voice.nWait = static_cast<size_t>(std::lround(Clamp(fDelayMs, 0.0f, 1000.0f) / 1000.0f * static_cast<float>(m_iRate)));
    m_Voices.push_back(std::move(Voice));
}

namespace
{
    std::uint32_t NextRandom(std::uint32_t& uSeed)
    {
        uSeed = uSeed * 1664525u + 1013904223u;
        return uSeed;
    }

    //0..1
    float Random01(std::uint32_t& uSeed)
    {
        return static_cast<float>(NextRandom(uSeed) >> 8) / 16777215.0f;
    }
}

SRecipe Granulated(const SRecipe& Recipe, std::uint32_t& uSeed)
{
    bool bAny = false;
    for (const SLayer& Layer : Recipe.Layers)
    {
        bAny = bAny || (Layer.eType == ELayer::Click && Layer.nGrains > 1);
    }
    if (!bAny)
    {
        return Recipe; //and the seed is left alone
    }
    SRecipe Out = Recipe;
    Out.Layers.clear();
    for (const SLayer& Layer : Recipe.Layers)
    {
        if (Layer.eType != ELayer::Click || Layer.nGrains < 2)
        {
            Out.Layers.push_back(Layer);
            continue;
        }
        //One grain at a random point in each equal slice of the span: scattered,
        //but the first always lands in the first slice, so the cue starts on time.
        const float fSlotMs = Layer.fSpanMs / static_cast<float>(Layer.nGrains);
        for (int i = 0; i < Layer.nGrains; ++i)
        {
            SLayer Grain = Layer;
            Grain.nGrains  = 1;
            Grain.fSpanMs  = 0.0f;
            Grain.fToHz    = 0.0f;
            Grain.fJitter  = 0.0f;
            Grain.fDelayMs = Layer.fDelayMs + fSlotMs * (static_cast<float>(i) + 0.999f * Random01(uSeed));
            if (Layer.fToHz > 0.0f)
            {
                Grain.fHz = Layer.fHz + (Layer.fToHz - Layer.fHz) * Random01(uSeed);
            }
            Grain.fAmp = Layer.fAmp * (1.0f - Layer.fJitter * Random01(uSeed));
            Out.Layers.push_back(Grain);
        }
    }
    return Out;
}

void CWaveMixer::Render(float* const pLeft, float* const pRight, const size_t nFrames)
{
    constexpr double kTwoPi = 6.283185307179586;
    constexpr double kPi = 3.141592653589793;
    const double dRate = static_cast<double>(m_iRate);
    for (size_t f = 0; f < nFrames; ++f)
    {
        pLeft[f]  = 0.0f;
        pRight[f] = 0.0f;
    }
    for (size_t v = 0; v < m_Voices.size();)
    {
        SVoice& Voice = m_Voices[v];
        const float fScale = Voice.fGain * (Voice.pSample ? Voice.fStrength / Voice.Recipe.fRef
                                                          : Voice.fStrength * Voice.Recipe.fGain);
        auto DuckAt = [&](const std::uint64_t iAt)
        {
            return (Voice.Recipe.bAmbient && iAt < m_iDuckUntil) ? kDuckFactor : 1.0f;
        };
        bool bAllDone = true;
        if (Voice.pSample)
        {
            const SSample& Smp = *Voice.pSample;
            const size_t nSrc = Smp.Frames();
            const size_t nCh = static_cast<size_t>(Smp.iChannels);
            const float fGainL = std::min(1.0f, 1.0f - Voice.fPan) * fScale;
            const float fGainR = std::min(1.0f, 1.0f + Voice.fPan) * fScale;
            for (size_t f = 0; f < nFrames; ++f)
            {
                if (Voice.nWait > 0)
                {
                    --Voice.nWait; //held back to land with a sound on the TV
                    continue;
                }
                if (Voice.dPos >= static_cast<double>(nSrc))
                {
                    break;
                }
                const size_t i0 = static_cast<size_t>(Voice.dPos);
                const float fFrac = static_cast<float>(Voice.dPos - static_cast<double>(i0));
                auto At = [&](const size_t iFrame, const size_t iChannel)
                {
                    return iFrame < nSrc ? Smp.Data[iFrame * nCh + std::min(iChannel, nCh - 1)] : 0.0f;
                };
                const float l = At(i0, 0) + (At(i0 + 1, 0) - At(i0, 0)) * fFrac;
                const float r = At(i0, 1) + (At(i0 + 1, 1) - At(i0, 1)) * fFrac;
                const float fDuck = DuckAt(m_iSample + f);
                pLeft[f]  += l * fGainL * fDuck;
                pRight[f] += r * fGainR * fDuck;
                Voice.dPos += Voice.dStep;
            }
            bAllDone = Voice.dPos >= static_cast<double>(nSrc);
        }
        for (size_t l = 0; l < Voice.Recipe.Layers.size() && !Voice.pSample; ++l)
        {
            const SLayer& Layer = Voice.Recipe.Layers[l];
            SLayerState& State = Voice.States[l];
            if (Voice.fStrength + 1e-6f < Layer.fMinStrength)
            {
                continue; //gated off: counts as done
            }
            const float fPan = Clamp(Layer.fPan + Voice.fPan * Layer.fSpread, -1.0f, 1.0f);
            const float fGainL = std::min(1.0f, 1.0f - fPan) * fScale;
            const float fGainR = std::min(1.0f, 1.0f + fPan) * fScale;
            const float fModHz = Layer.fLfoHz > 0.0f ? Layer.fLfoHz : 25.0f;
            bool bLayerDone = false;
            for (size_t f = 0; f < nFrames; ++f)
            {
                const std::uint64_t iAt = m_iSample + f;
                const float tMs = static_cast<float>(static_cast<double>(iAt - Voice.iStart) * 1000.0 / dRate);
                bool bDone = false;
                float fLevel = WaveLevel(Layer, tMs, &bDone);
                if (bDone)
                {
                    bLayerDone = true;
                    break;
                }
                if (fLevel <= 0.0f)
                {
                    continue;
                }
                const double dLayerSec = std::max(0.0, (static_cast<double>(tMs) - Layer.fDelayMs) / 1000.0);
                if (Layer.fLfoDepth > 0.0f && Layer.fLfoHz > 0.0f)
                {
                    //Full at the start of each period, dipping by the depth half way through it.
                    fLevel *= 1.0f - Layer.fLfoDepth * static_cast<float>(0.5 - 0.5 * std::cos(kTwoPi * Layer.fLfoHz * dLayerSec));
                }
                if (Layer.fJitter > 0.0f)
                {
                    //A new random level each period, reached over its first fifth so it
                    //surges rather than clicks.
                    const double dCycle = dLayerSec * fModHz;
                    const std::int64_t iCycle = static_cast<std::int64_t>(dCycle);
                    if (iCycle != State.iJitterCycle)
                    {
                        const float fNew = 1.0f - Layer.fJitter * Random01(State.uJitterSeed);
                        State.fJitterFrom = State.iJitterCycle < 0 ? fNew : State.fJitterTo;
                        State.fJitterTo = fNew;
                        State.iJitterCycle = iCycle;
                    }
                    const float fRamp = std::min(1.0f, static_cast<float>(dCycle - static_cast<double>(iCycle)) / 0.2f);
                    fLevel *= State.fJitterFrom + (State.fJitterTo - State.fJitterFrom) * fRamp;
                }
                float fSample = 0.0f;
                if (Layer.eType == ELayer::Noise)
                {
                    State.uSeed = State.uSeed * 1664525u + 1013904223u;
                    float y = static_cast<float>(State.uSeed >> 8) / 8388608.0f - 1.0f;
                    for (SBiquad& B : State.Band)
                    {
                        y = B.Run(y);
                    }
                    fSample = y * State.fNoiseGain;
                }
                else
                {
                    double dHz = Layer.fHz;
                    if (Layer.eType == ELayer::Tone && Layer.fToHz > 0.0f && Layer.iGlide == 1)
                    {
                        //Glide linearly over the rise and hold, then stay at the target,
                        //for a tail that climbs in pitch while it swells.
                        const float fSpanMs = Layer.fAttackMs + Layer.fHoldMs;
                        const float fFrac = fSpanMs > 0.0f ? Clamp((tMs - Layer.fDelayMs) / fSpanMs, 0.0f, 1.0f) : 1.0f;
                        dHz = Layer.fHz + (Layer.fToHz - Layer.fHz) * fFrac;
                    }
                    else if (Layer.eType == ELayer::Tone && Layer.fToHz > 0.0f)
                    {
                        //Glide toward the second frequency with the decay's time constant.
                        const float tSweep = std::max(0.0f, tMs - Layer.fDelayMs - Layer.fAttackMs - Layer.fHoldMs);
                        dHz = Layer.fToHz + (Layer.fHz - Layer.fToHz) * std::exp(-tSweep / Layer.fDecayMs);
                    }
                    const double dPhase = State.dPhase;
                    switch (Layer.iShape)
                    {
                    case 1: //triangle, peak 1
                        fSample = static_cast<float>(2.0 / kPi * std::asin(std::sin(dPhase)));
                        break;
                    case 2: //square
                        fSample = dPhase < kPi ? 1.0f : -1.0f;
                        break;
                    case 3: //stepped noise: one random level per half cycle
                    {
                        const int iHalf = dPhase < kPi ? 0 : 1;
                        if (iHalf != State.iHalf)
                        {
                            State.fStep = 2.0f * Random01(State.uSeed) - 1.0f;
                            State.iHalf = iHalf;
                        }
                        fSample = State.fStep;
                        break;
                    }
                    default:
                        fSample = static_cast<float>(std::sin(dPhase));
                        break;
                    }
                    State.dPhase += kTwoPi * dHz / dRate;
                    if (State.dPhase >= kTwoPi)
                    {
                        State.dPhase -= kTwoPi;
                    }
                }
                const float fOut = fSample * fLevel * DuckAt(iAt);
                pLeft[f]  += fOut * fGainL;
                pRight[f] += fOut * fGainR;
            }
            if (!bLayerDone)
            {
                bAllDone = false;
            }
        }
        if (bAllDone)
        {
            m_Voices.erase(m_Voices.begin() + static_cast<std::ptrdiff_t>(v));
            continue;
        }
        ++v;
    }
    for (size_t f = 0; f < nFrames; ++f)
    {
        pLeft[f]  = std::copysign(SoftClip(std::fabs(pLeft[f])),  pLeft[f]);
        pRight[f] = std::copysign(SoftClip(std::fabs(pRight[f])), pRight[f]);
    }
    m_iSample += nFrames;
}

void CWaveMixer::Clear()
{
    m_Voices.clear();
    m_iDuckUntil = 0;
}

STrigger TriggerOff()
{
    STrigger Trigger;
    Trigger.Block.fill(0);
    Trigger.Block[0] = 0x05;
    Trigger.iFireRaw = -1;
    return Trigger;
}

STrigger TriggerFeedback(const int iPosition, const int iStrength)
{
    STrigger Trigger = TriggerOff();
    const int iLevel = ClampInt(iStrength, 0, 8);
    if (iLevel > 0)
    {
        PackZones(Trigger, 0x21, iPosition, iLevel);
    }
    return Trigger;
}

STrigger TriggerWeapon(const int iStart, const int iEnd, const int iStrength)
{
    STrigger Trigger = TriggerOff();
    const int iLevel = ClampInt(iStrength, 0, 8);
    if (iLevel > 0)
    {
        const int iFrom = ClampInt(iStart, 2, 7);
        const int iTo   = ClampInt(iEnd, iFrom + 1, 8);
        const std::uint32_t iZones = (1u << iFrom) | (1u << iTo);
        Trigger.Block[0] = 0x25;
        Trigger.Block[1] = static_cast<std::uint8_t>(iZones & 0xFF);
        Trigger.Block[2] = static_cast<std::uint8_t>((iZones >> 8) & 0xFF);
        Trigger.Block[3] = static_cast<std::uint8_t>(iLevel - 1);
        //A zone is about a tenth of the pull. The break finishes as the pull
        //passes the end zone, so the press lands a little after it.
        Trigger.iFireRaw = std::min(250, iTo * 26 + 6);
    }
    return Trigger;
}

STrigger TriggerVibration(const int iPosition, const int iAmplitude, const int iFrequencyHz)
{
    STrigger Trigger = TriggerOff();
    const int iLevel = ClampInt(iAmplitude, 0, 8);
    const int iHz    = ClampInt(iFrequencyHz, 0, 255);
    if (iLevel > 0 && iHz > 0)
    {
        PackZones(Trigger, 0x26, iPosition, iLevel);
        Trigger.Block[9] = static_cast<std::uint8_t>(iHz);
    }
    return Trigger;
}

int ZoneStartRaw(const int iZone)
{
    return static_cast<int>(std::lround(ClampInt(iZone, 0, 9) * 25.5));
}

STrigger TriggerCurve(const std::array<int, 10>& Levels)
{
    STrigger Trigger = TriggerOff();
    std::uint32_t iActive = 0;
    std::uint32_t iPacked = 0;
    int iLastLive = -1;
    for (int i = 0; i < 10; ++i)
    {
        const int iLevel = ClampInt(Levels[static_cast<size_t>(i)], 0, 8);
        if (iLevel > 0)
        {
            iActive |= 1u << i;
            iPacked |= static_cast<std::uint32_t>((iLevel - 1) & 7) << (3 * i);
            iLastLive = i;
        }
    }
    if (iActive == 0)
    {
        return Trigger;
    }
    Trigger.Block[0] = 0x21;
    Trigger.Block[1] = static_cast<std::uint8_t>(iActive & 0xFF);
    Trigger.Block[2] = static_cast<std::uint8_t>((iActive >> 8) & 0xFF);
    for (int i = 0; i < 4; ++i)
    {
        Trigger.Block[static_cast<size_t>(3 + i)] = static_cast<std::uint8_t>((iPacked >> (8 * i)) & 0xFF);
    }
    //The break is the first free zone after the wall; a wall that runs to the
    //end of the travel has none.
    if (iLastLive < 9)
    {
        Trigger.iFireRaw = ZoneStartRaw(iLastLive + 1);
    }
    return Trigger;
}

bool ParseKick(const wchar_t* const pszText, SKick* const pOut, std::wstring* const psErr)
{
    if (!pszText || !pOut)
    {
        return Fail(psErr, L"no kick text");
    }
    const std::vector<std::wstring> Tokens = Words(pszText);
    if (Tokens.size() < 3)
    {
        return Fail(psErr, L"a kick needs <hz> <step ms> and at least one strength");
    }
    if (Tokens.size() - 2 > 16)
    {
        return Fail(psErr, L"a kick has at most 16 steps");
    }
    SKick Kick;
    if (!ParseWhole(Tokens[0], &Kick.iHz) || Kick.iHz < 1 || Kick.iHz > 255)
    {
        return Fail(psErr, L"kick frequency must be 1 to 255 Hz, got '" + Tokens[0] + L"'");
    }
    if (!ParseWhole(Tokens[1], &Kick.iStepMs) || Kick.iStepMs < 1 || Kick.iStepMs > 200)
    {
        return Fail(psErr, L"kick step must be 1 to 200 ms, got '" + Tokens[1] + L"'");
    }
    for (size_t i = 2; i < Tokens.size(); ++i)
    {
        int iStep = 0;
        if (!ParseWhole(Tokens[i], &iStep) || iStep < 1 || iStep > 8)
        {
            return Fail(psErr, L"kick strengths must be 1 to 8, got '" + Tokens[i] + L"'");
        }
        Kick.Steps.push_back(iStep);
    }
    *pOut = Kick;
    return true;
}

int KickLevelAt(const SKick& Kick, const double dElapsedMs, const float fScale)
{
    if (Kick.Steps.empty() || Kick.iStepMs <= 0 || fScale <= 0.0f)
    {
        return -1;
    }
    const double dT = dElapsedMs < 0.0 ? 0.0 : dElapsedMs;
    const size_t iStep = static_cast<size_t>(dT / Kick.iStepMs);
    if (iStep >= Kick.Steps.size())
    {
        return -1;
    }
    return ScaleLevel(Kick.Steps[iStep], fScale);
}

int FiringPoint(const STrigger& Trigger)
{
    return Trigger.iFireRaw >= 0 ? Trigger.iFireRaw : kDefaultFireRaw;
}

SFiringStep CFiring::Step(const int iPull, const double dNowMs)
{
    SFiringStep Out;
    const bool bHeld = iPull >= m_Spec.iFireRaw;
    if (bHeld && (!m_bDown || (m_Spec.iEveryMs > 0 && dNowMs >= m_dNextShot)))
    {
        Out.bShot = true;
        ++m_iShots;
        m_dNextShot = dNowMs + m_Spec.iEveryMs;
        if (m_Spec.bKick && m_Spec.iAutoHz <= 0)
        {
            m_dKickStart = dNowMs;
        }
    }
    m_bDown = bHeld;

    if (m_Spec.iAutoHz > 0 && bHeld)
    {
        Out.eFeel = EFeel::Buzz;
        return Out;
    }
    if (m_dKickStart >= 0.0)
    {
        const int iLevel = KickLevelAt(m_Spec.Kick, dNowMs - m_dKickStart, 1.0f);
        if (iLevel > 0)
        {
            Out.eFeel = EFeel::Kick;
            Out.iLevel = iLevel;
            return Out;
        }
        m_dKickStart = -1.0;
    }
    return Out;
}

bool ParseTrigger(const wchar_t* const pszText, const float fStrengthScale, STrigger* const pOut, std::wstring* const psErr)
{
    if (!pszText || !pOut)
    {
        return Fail(psErr, L"no trigger effect text");
    }
    std::vector<std::wstring> Tokens = Words(Lower(pszText));
    if (Tokens.empty())
    {
        return Fail(psErr, L"no trigger effect text");
    }

    int iFire = -1;
    bool bFire = false;
    if (Tokens.size() >= 2 && Tokens[Tokens.size() - 2] == L"fire")
    {
        if (!ParseWhole(Tokens.back(), &iFire) || iFire < 0 || iFire > 255)
        {
            return Fail(psErr, L"fire needs a pull from 0 to 255");
        }
        bFire = true;
        Tokens.resize(Tokens.size() - 2);
        if (Tokens.empty())
        {
            return Fail(psErr, L"fire follows an effect");
        }
    }

    if (Tokens[0] == L"curve")
    {
        if (Tokens.size() != 11)
        {
            return Fail(psErr, L"curve needs ten levels, one per zone");
        }
        std::array<int, 10> Levels = {};
        for (size_t i = 0; i < 10; ++i)
        {
            int iLevel = 0;
            if (!ParseWhole(Tokens[i + 1], &iLevel) || iLevel < 0 || iLevel > 8)
            {
                return Fail(psErr, L"curve levels must be 0 to 8, got '" + Tokens[i + 1] + L"'");
            }
            Levels[i] = ScaleLevel(iLevel, fStrengthScale);
        }
        //A strength of 0 frees every zone, so TriggerCurve returns off and the
        //fire override below is skipped.
        STrigger Curve = TriggerCurve(Levels);
        if (bFire && Curve.Block[0] != 0x05)
        {
            Curve.iFireRaw = iFire;
        }
        *pOut = Curve;
        return true;
    }

    int aArgs[3] = { 0, 0, 0 };
    const size_t iArgCount = Tokens.size() - 1;
    if (iArgCount > 3)
    {
        return Fail(psErr, L"too many numbers for '" + Tokens[0] + L"'");
    }
    for (size_t i = 0; i < iArgCount; ++i)
    {
        if (!ParseWhole(Tokens[i + 1], &aArgs[i]))
        {
            return Fail(psErr, L"bad number '" + Tokens[i + 1] + L"'");
        }
    }

    STrigger Trigger = TriggerOff();
    const std::wstring& sMode = Tokens[0];
    if (sMode == L"off" && iArgCount == 0)
    {
        //as built
    }
    else if (sMode == L"feedback" && iArgCount == 2)
    {
        Trigger = TriggerFeedback(aArgs[0], ScaleLevel(aArgs[1], fStrengthScale));
    }
    else if (sMode == L"weapon" && iArgCount == 3)
    {
        Trigger = TriggerWeapon(aArgs[0], aArgs[1], ScaleLevel(aArgs[2], fStrengthScale));
    }
    else if (sMode == L"vibration" && iArgCount == 3)
    {
        Trigger = TriggerVibration(aArgs[0], ScaleLevel(aArgs[1], fStrengthScale), aArgs[2]);
    }
    else
    {
        return Fail(psErr, L"expected off, feedback <pos> <strength>, weapon <start> <end> <strength> or vibration <pos> <amplitude> <hz>");
    }
    if (bFire)
    {
        Trigger.iFireRaw = iFire;
    }
    *pOut = Trigger;
    return true;
}

std::array<std::uint8_t, kEffectsPacket> BuildTriggerPacket(const STrigger* const pRight, const STrigger* const pLeft)
{
    constexpr size_t kRightAt = 10;
    constexpr size_t kLeftAt  = 21;
    std::array<std::uint8_t, kEffectsPacket> Packet;
    Packet.fill(0);
    if (pRight)
    {
        Packet[0] |= 0x04;
        std::copy(pRight->Block.begin(), pRight->Block.end(), Packet.begin() + kRightAt);
    }
    if (pLeft)
    {
        Packet[0] |= 0x08;
        std::copy(pLeft->Block.begin(), pLeft->Block.end(), Packet.begin() + kLeftAt);
    }
    return Packet;
}

std::array<std::uint8_t, kEffectsPacket> BuildSpeakerPacket(const int iVolume)
{
    std::array<std::uint8_t, kEffectsPacket> Packet;
    Packet.fill(0);
    Packet[0]  = 0x20 | 0x80; //speaker volume and audio control are valid
    Packet[1]  = 0x80;        //audio control 2 (the speaker preamp) is valid
    Packet[5]  = static_cast<std::uint8_t>(std::min(std::max(iVolume, 0), 255));
    Packet[7]  = 0x3 << 4;    //output path: headphones muted, right channel to the speaker
    Packet[37] = 0x2;         //speaker preamp gain +6 dB
    return Packet;
}

std::uint16_t ToRumble16(const float f01)
{
    return static_cast<std::uint16_t>(std::lround(Clamp(f01, 0.0f, 1.0f) * 65535.0f));
}

// ---- Pad speaker ------------------------------------------------------------

void CSpeakerMixer::Add(const int iSlot, const std::shared_ptr<const SSample>& pSample, const float fVolume,
                        const float fPitch, const float fDelayMs)
{
    if (!pSample || pSample->Frames() == 0 || pSample->iRate <= 0)
    {
        return;
    }
    if (m_Voices.size() >= 32) //a burst of one-shots must not grow this without end
    {
        m_Voices.erase(m_Voices.begin());
    }
    SVoice V;
    V.pSample = pSample;
    V.fVolume = Clamp(fVolume, 0.0f, 2.0f);
    V.iSlot = iSlot;
    V.dStep = static_cast<double>(pSample->iRate) / static_cast<double>(m_iRate) * Clamp(fPitch, 0.25f, 4.0f);
    V.nWait = static_cast<size_t>(std::lround(Clamp(fDelayMs, 0.0f, 1000.0f) / 1000.0f * static_cast<float>(m_iRate)));
    m_Voices.push_back(V);
}

void CSpeakerMixer::Play(const std::shared_ptr<const SSample>& pSample, const float fVolume, const float fPitch,
                         const float fDelayMs)
{
    Add(0, pSample, fVolume, fPitch, fDelayMs);
}

void CSpeakerMixer::Loop(const int iSlot, const std::shared_ptr<const SSample>& pSample, const float fVolume,
                         const float fDelayMs)
{
    Stop(iSlot);
    Add(iSlot > 0 ? iSlot : 1, pSample, fVolume, 1.0f, fDelayMs);
}

void CSpeakerMixer::Stop(const int iSlot)
{
    m_Voices.erase(std::remove_if(m_Voices.begin(), m_Voices.end(),
                                  [iSlot](const SVoice& V) { return V.iSlot != 0 && V.iSlot == iSlot; }),
                   m_Voices.end());
}

void CSpeakerMixer::Render(float* const pLeft, float* const pRight, const size_t nFrames)
{
    std::fill(pLeft, pLeft + nFrames, 0.0f);
    std::fill(pRight, pRight + nFrames, 0.0f);
    for (SVoice& V : m_Voices)
    {
        const SSample& S = *V.pSample;
        const size_t nLen = S.Frames();
        const int iCh = S.iChannels;
        for (size_t f = 0; f < nFrames; ++f)
        {
            if (V.nWait > 0)
            {
                --V.nWait;
                continue;
            }
            if (V.dPos >= static_cast<double>(nLen))
            {
                if (V.iSlot == 0)
                {
                    break;
                }
                V.dPos = std::fmod(V.dPos, static_cast<double>(nLen));
            }
            const size_t i = static_cast<size_t>(V.dPos);
            const size_t j = i + 1 < nLen ? i + 1 : (V.iSlot != 0 ? 0 : i);
            const float t = static_cast<float>(V.dPos - static_cast<double>(i));
            const float l0 = S.Data[i * iCh], l1 = S.Data[j * iCh];
            const float r0 = S.Data[i * iCh + (iCh > 1 ? 1 : 0)], r1 = S.Data[j * iCh + (iCh > 1 ? 1 : 0)];
            pLeft[f]  += (l0 + (l1 - l0) * t) * V.fVolume;
            pRight[f] += (r0 + (r1 - r0) * t) * V.fVolume;
            V.dPos += V.dStep;
        }
    }
    m_Voices.erase(std::remove_if(m_Voices.begin(), m_Voices.end(),
                                  [](const SVoice& V) { return V.iSlot == 0 && V.dPos >= static_cast<double>(V.pSample->Frames()); }),
                   m_Voices.end());
    for (size_t f = 0; f < nFrames; ++f)
    {
        pLeft[f]  = Clamp(pLeft[f], -1.0f, 1.0f);
        pRight[f] = Clamp(pRight[f], -1.0f, 1.0f);
    }
}

}
