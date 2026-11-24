// hapticsprobe: plays the launcher's haptic recipes and DualSense trigger
// effects on a connected pad, outside the game. It shares Haptics.cpp with
// the launcher, so what it plays is what the game plays.
//
// These are the common verbs; an unknown verb prints the full list.
//
//   hapticsprobe info
//   hapticsprobe list
//   hapticsprobe feel <recipe> [strength] [pan] [times] [gap ms]
//   hapticsprobe recipe "<recipe text>" [strength] [pan]
//   hapticsprobe trigger <L|R|both> <effect...> [for <seconds>]
//   hapticsprobe fire <L|R> <effect...> [kick <hz> <step ms> <strengths...>] [auto <hz>] [every <ms>] [for <seconds>]
//   hapticsprobe reset
//   hapticsprobe demo
//
// "reset" is also the safety net after a crash: it zeroes rumble and clears
// both trigger effects, which otherwise stay on the pad.

#include "Haptics.h"
#include "../src/HapticsAudio.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <thread>

#include <SDL3/SDL.h>
#include <cstdio>
#include <cwchar>
#include <string>
#include <vector>

namespace
{
    SDL_Gamepad* g_pPad = nullptr;
    int g_iLastLow = 0;
    int g_iLastHigh = 0;
    bool g_bNudge = false;

    double NowMs()
    {
        return static_cast<double>(SDL_GetTicksNS()) / 1.0e6;
    }

    bool IsDualSense()
    {
        return g_pPad && SDL_GetRealGamepadType(g_pPad) == SDL_GAMEPAD_TYPE_PS5;
    }

    bool OpenPad(const int iTries)
    {
        if (!SDL_Init(SDL_INIT_GAMEPAD))
        {
            std::wprintf(L"SDL_Init failed: %hs\n", SDL_GetError());
            return false;
        }
        //Enumeration is asynchronous on Windows; give it a moment.
        for (int iTry = 0; iTry < iTries && !g_pPad; ++iTry)
        {
            SDL_PumpEvents();
            SDL_UpdateGamepads();
            int iCount = 0;
            SDL_JoystickID* const pIds = SDL_GetGamepads(&iCount);
            if (pIds)
            {
                //Prefer a DualSense when several pads are connected.
                for (int iPass = 0; iPass < 2 && !g_pPad; ++iPass)
                {
                    for (int i = 0; i < iCount && !g_pPad; ++i)
                    {
                        if (iPass == 1 || SDL_GetRealGamepadTypeForID(pIds[i]) == SDL_GAMEPAD_TYPE_PS5)
                        {
                            g_pPad = SDL_OpenGamepad(pIds[i]);
                        }
                    }
                }
                SDL_free(pIds);
            }
            if (!g_pPad)
            {
                SDL_Delay(50);
            }
        }
        if (!g_pPad)
        {
            std::wprintf(L"No gamepad found.\n");
            return false;
        }
        return true;
    }

    void SendRumble(const Haptics::SRumble& Mix, const bool bForce)
    {
        const int iLow  = Haptics::ToRumble16(Mix.fLow) >> 8;
        const int iHigh = Haptics::ToRumble16(Mix.fHigh) >> 8;
        if (!bForce && iLow == g_iLastLow && iHigh == g_iLastHigh)
        {
            return;
        }
        std::uint16_t iLow16  = static_cast<std::uint16_t>(iLow * 257);
        std::uint16_t iHigh16 = static_cast<std::uint16_t>(iHigh * 257);
        if (bForce)
        {
            g_bNudge = !g_bNudge;
            if (g_bNudge)
            {
                iLow16  ^= 1;
                iHigh16 ^= 1;
            }
        }
        if (!SDL_RumbleGamepad(g_pPad, iLow16, iHigh16, (iLow || iHigh) ? 400 : 0))
        {
            std::wprintf(L"rumble not sent: %hs\n", SDL_GetError());
        }
        g_iLastLow  = iLow;
        g_iLastHigh = iHigh;
    }

    //Runs the mixer until it is idle, then lets the last report go out.
    void PlayOut(Haptics::CMixer& Mixer)
    {
        double dLastForce = NowMs();
        while (!Mixer.IsIdle())
        {
            SDL_PumpEvents();
            const double dNow = NowMs();
            const bool bForce = (dNow - dLastForce) > 200.0;
            if (bForce)
            {
                dLastForce = dNow;
            }
            SendRumble(Mixer.Evaluate(dNow), bForce && !Mixer.IsIdle());
            SDL_Delay(4);
        }
        SendRumble(Haptics::SRumble(), false);
        SDL_Delay(30);
    }

    bool SendTriggers(const Haptics::STrigger* const pRight, const Haptics::STrigger* const pLeft)
    {
        if (!IsDualSense())
        {
            std::wprintf(L"Trigger effects need a DualSense; this pad is not one.\n");
            return false;
        }
        const auto Packet = Haptics::BuildTriggerPacket(pRight, pLeft);
        if (!SDL_SendGamepadEffect(g_pPad, Packet.data(), static_cast<int>(Packet.size())))
        {
            std::wprintf(L"trigger effect not sent: %hs\n", SDL_GetError());
            return false;
        }
        return true;
    }

    void Reset()
    {
        SDL_RumbleGamepad(g_pPad, 0, 0, 0);
        if (IsDualSense())
        {
            const Haptics::STrigger Off = Haptics::TriggerOff();
            SendTriggers(&Off, &Off);
        }
        SDL_Delay(60);
    }

    bool FindBuiltin(const std::wstring& sName, Haptics::SRecipe* const pOut)
    {
        for (size_t i = 0; i < Haptics::BuiltinCount(); ++i)
        {
            if (sName == Haptics::BuiltinName(i))
            {
                return Haptics::ParseRecipe(Haptics::BuiltinText(i), pOut, nullptr);
            }
        }
        return false;
    }

    //HD verbs: a name is its HD version unless written "classic:<name>".
    bool FindForHD(const std::wstring& sName, Haptics::SRecipe* const pOut)
    {
        static const std::wstring kClassic = L"classic:";
        if (sName.compare(0, kClassic.size(), kClassic) == 0)
        {
            return FindBuiltin(sName.substr(kClassic.size()), pOut);
        }
        const wchar_t* const pszHD = Haptics::HDBuiltinText(sName.c_str());
        return pszHD && Haptics::ParseRecipe(pszHD, pOut, nullptr);
    }

    float ArgFloat(const std::vector<std::wstring>& Args, const size_t i, const float fDefault)
    {
        return i < Args.size() ? static_cast<float>(_wtof(Args[i].c_str())) : fDefault;
    }

    void PlayRecipe(const Haptics::SRecipe& Recipe, const float fStrength, const float fPan, const int iTimes, const int iGapMs)
    {
        Haptics::CMixer Mixer;
        for (int i = 0; i < iTimes; ++i)
        {
            Mixer.Start(Recipe, fStrength, fPan, NowMs());
            PlayOut(Mixer);
            if (i + 1 < iTimes)
            {
                SDL_Delay(static_cast<Uint32>(iGapMs));
            }
        }
    }

    //Holds a trigger effect for a while and prints the pull, so the point
    //where the resistance breaks can be compared with the fire point.
    void HoldTrigger(const bool bRight, const bool bLeft, const Haptics::STrigger& Trigger, const double dSeconds)
    {
        if (!SendTriggers(bRight ? &Trigger : nullptr, bLeft ? &Trigger : nullptr))
        {
            return;
        }
        std::wprintf(L"Effect set for %.0f s. Pull the trigger.", dSeconds);
        if (Trigger.iFireRaw >= 0)
        {
            std::wprintf(L" The game would see the press at pull %d of 255.", Trigger.iFireRaw);
        }
        std::wprintf(L"\n");
        const double dEnd = NowMs() + dSeconds * 1000.0;
        int iLastShown = -1;
        int iPeak = 0;
        while (NowMs() < dEnd)
        {
            SDL_PumpEvents();
            SDL_UpdateGamepads();
            const SDL_GamepadAxis eAxis = bRight ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
            const int iPull = SDL_GetGamepadAxis(g_pPad, eAxis) * 255 / 32767;
            if (iPull > iPeak)
            {
                iPeak = iPull;
            }
            if (iPull / 8 != iLastShown / 8)
            {
                std::wprintf(L"\r  pull %3d  peak %3d ", iPull, iPeak);
                std::fflush(stdout);
                iLastShown = iPull;
            }
            SDL_Delay(8);
        }
        std::wprintf(L"\n");
    }

    //Holds a trigger effect and answers the pull as the game does: a shot
    //each time the pull crosses the fire point (and again every iEveryMs
    //while it stays there), followed by the kick, or a buzz for an automatic.
    void FireTrigger(const bool bRight, const Haptics::STrigger& Rest, const Haptics::SFiring& Spec, const double dSeconds)
    {
        const auto Send = [bRight](const Haptics::STrigger& T)
        {
            return SendTriggers(bRight ? &T : nullptr, bRight ? nullptr : &T);
        };
        if (!Send(Rest))
        {
            return;
        }
        std::wprintf(L"Effect set for %.0f s. Pull the trigger: it fires at pull %d of 255.\n", dSeconds, Spec.iFireRaw);
        std::fflush(stdout);
        Haptics::CFiring Firing(Spec);
        const SDL_GamepadAxis eAxis = bRight ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : SDL_GAMEPAD_AXIS_LEFT_TRIGGER;
        const double dEnd = NowMs() + dSeconds * 1000.0;
        int iPeak = 0;
        int iSent = -1;  //-1 rest, 0 buzz, 1..8 a kick level: what the pad has now
        while (NowMs() < dEnd)
        {
            SDL_PumpEvents();
            SDL_UpdateGamepads();
            const int iPull = SDL_GetGamepadAxis(g_pPad, eAxis) * 255 / 32767;
            iPeak = std::max(iPeak, iPull);
            const Haptics::SFiringStep Step = Firing.Step(iPull, NowMs());
            const int iWant = Step.eFeel == Haptics::CFiring::EFeel::Rest ? -1
                            : Step.eFeel == Haptics::CFiring::EFeel::Buzz ? 0 : Step.iLevel;
            if (iWant != iSent)
            {
                if (iWant < 0)
                {
                    Send(Rest);
                }
                else
                {
                    //The game script's automatic buzz, or a kick step as the launcher plays it.
                    Send(iWant == 0 ? Haptics::TriggerVibration(2, 5, Spec.iAutoHz)
                                    : Haptics::TriggerVibration(0, iWant, Spec.Kick.iHz));
                }
                iSent = iWant;
            }
            SDL_Delay(2);
        }
        std::wprintf(L"%d shot%s; deepest pull %d of 255; it fires at %d.\n", Firing.Shots(),
                     Firing.Shots() == 1 ? L"" : L"s", iPeak, Spec.iFireRaw);
    }

    void Announce(const wchar_t* const psz)
    {
        std::wprintf(L"%s\n", psz);
        std::fflush(stdout);
    }

    void Demo()
    {
        Haptics::SRecipe Recipe;
        Announce(L"1/7  Low rumble, left grip, one second.");
        Haptics::ParseRecipe(L"tone 50 k20 d100 a0.8; tone 50 k1 d400 a0.8 @120", &Recipe, nullptr);
        PlayRecipe(Recipe, 1.0f, 0.0f, 1, 0);
        SDL_Delay(700);

        Announce(L"2/7  High rumble, right grip, one second.");
        Haptics::ParseRecipe(L"tone 260 k20 d100 a0.8; tone 260 k1 d400 a0.8 @120", &Recipe, nullptr);
        PlayRecipe(Recipe, 1.0f, 0.0f, 1, 0);
        SDL_Delay(700);

        Announce(L"3/7  Three pistol shots.");
        FindBuiltin(L"shot_pistol", &Recipe);
        PlayRecipe(Recipe, 1.0f, 0.0f, 3, 350);
        SDL_Delay(700);

        Announce(L"4/7  A shotgun blast, then a heartbeat twice.");
        FindBuiltin(L"shot_shotgun", &Recipe);
        PlayRecipe(Recipe, 1.0f, 0.0f, 1, 0);
        SDL_Delay(500);
        FindBuiltin(L"heartbeat", &Recipe);
        PlayRecipe(Recipe, 1.0f, 0.0f, 2, 450);
        SDL_Delay(700);

        Announce(L"5/7  Footsteps: carpet, stone, metal, wood, four each.");
        for (const wchar_t* const pszStep : { L"step_soft", L"step_stone", L"step_metal", L"step_wood" })
        {
            FindBuiltin(pszStep, &Recipe);
            PlayRecipe(Recipe, 1.0f, 0.0f, 4, 320);
            SDL_Delay(400);
        }

        if (IsDualSense())
        {
            Announce(L"6/7  R2 as a pistol trigger: resistance that breaks partway down.");
            HoldTrigger(true, false, Haptics::TriggerWeapon(2, 4, 8), 8.0);
            Announce(L"7/7  L2 with light resistance, as when aiming through a scope.");
            HoldTrigger(false, true, Haptics::TriggerFeedback(3, 3), 6.0);
        }
        else
        {
            Announce(L"6/7 and 7/7 skipped: trigger effects need a DualSense.");
        }
        Reset();
        Announce(L"Done. Rumble is off and both triggers are cleared.");
    }
}

int wmain(const int argc, wchar_t** const argv)
{
    std::vector<std::wstring> Args;
    for (int i = 1; i < argc; ++i)
    {
        Args.push_back(argv[i]);
    }
    const std::wstring sVerb = Args.empty() ? L"" : Args[0];

    if (sVerb == L"list")
    {
        for (size_t i = 0; i < Haptics::BuiltinCount(); ++i)
        {
            std::wprintf(L"%s=%s\n", Haptics::BuiltinName(i), Haptics::BuiltinText(i));
        }
        return 0;
    }
    if (sVerb == L"listhd")
    {
        for (size_t i = 0; i < Haptics::HDBuiltinCount(); ++i)
        {
            std::wprintf(L"%s=%s\n", Haptics::HDBuiltinName(i), Haptics::HDBuiltinText(Haptics::HDBuiltinName(i)));
        }
        return 0;
    }
    if (sVerb == L"samples")
    {
        //Loads a folder the way the launcher loads System\HapticSamples.
        if (Args.size() < 2)
        {
            std::wprintf(L"hapticsprobe samples <folder>\n");
            return 2;
        }
        std::vector<std::wstring> Notes;
        const Haptics::CSampleBank Bank = Haptics::LoadSampleFolder(Args[1], &Notes);
        size_t nTakes = 0;
        for (const auto& Entry : Bank)
        {
            const bool bKnown = Haptics::HDBuiltinText(Entry.first.c_str()) != nullptr;
            for (const Haptics::STake& Take : Entry.second)
            {
                std::wprintf(L"%-14s from strength %.2f: %d ch, %d Hz, %.3f s%s\n", Entry.first.c_str(), Take.fMinStrength,
                    Take.pSample->iChannels, Take.pSample->iRate,
                    static_cast<double>(Take.pSample->Frames()) / Take.pSample->iRate, bKnown ? L"" : L"  (no cue has this name)");
                ++nTakes;
            }
        }
        for (const std::wstring& sNote : Notes)
        {
            std::wprintf(L"skipped: %s\n", sNote.c_str());
        }
        std::wprintf(L"%u takes for %u recipes\n", static_cast<unsigned int>(nTakes), static_cast<unsigned int>(Bank.size()));
        return Bank.empty() ? 1 : 0;
    }
    //HD verbs need no SDL pad: they talk to the pad's audio device.
    if (sVerb == L"speaker")
    {
        //hapticsprobe speaker <file.wav> [volume] [times] [gap ms]: a game sound on
        //the pad's speaker channels, through the launcher's own output.
        if (Args.size() < 2)
        {
            std::wprintf(L"hapticsprobe speaker <file.wav> [volume] [times] [gap ms]\n");
            return 2;
        }
        auto pSample = std::make_shared<Haptics::SSample>();
        std::vector<std::uint8_t> Bytes;
        FILE* pIn = nullptr;
        if (_wfopen_s(&pIn, Args[1].c_str(), L"rb") == 0 && pIn)
        {
            std::uint8_t Buf[65536];
            size_t n = 0;
            while ((n = std::fread(Buf, 1, sizeof(Buf), pIn)) > 0)
            {
                Bytes.insert(Bytes.end(), Buf, Buf + n);
            }
            std::fclose(pIn);
        }
        std::wstring sErr;
        if (!Haptics::ParseWav(Bytes.data(), Bytes.size(), pSample.get(), &sErr))
        {
            std::wprintf(L"Can't play %s: %s\n", Args[1].c_str(), Bytes.empty() ? L"can't read it" : sErr.c_str());
            return 2;
        }
        const float fVolume = Args.size() > 2 ? static_cast<float>(_wtof(Args[2].c_str())) : 1.0f;
        const int   iTimes  = Args.size() > 3 ? std::max(1, _wtoi(Args[3].c_str())) : 1;
        const int   iGapMs  = Args.size() > 4 ? std::max(0, _wtoi(Args[4].c_str())) : 600;
        //The pad's speaker is off until an effects packet turns it on.
        if (OpenPad(40) && IsDualSense())
        {
            const auto Packet = Haptics::BuildSpeakerPacket(0x64);
            std::wprintf(L"Speaker on: %hs\n", SDL_SendGamepadEffect(g_pPad, Packet.data(), static_cast<int>(Packet.size()))
                         ? "sent" : SDL_GetError());
        }
        else
        {
            std::wprintf(L"No DualSense to turn the speaker on; playing anyway.\n");
        }
        Haptics::CAudioOut Out;
        Out.OpenAsync(L"DualSense");
        for (int i = 0; i < 300 && Out.State() == Haptics::CAudioOut::EState::Opening; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!Out.IsRunning())
        {
            std::wprintf(L"No pad audio output: %s\n", Out.Error().c_str());
            return 1;
        }
        const int iMs = static_cast<int>(1000.0 * static_cast<double>(pSample->Frames()) / pSample->iRate);
        std::wprintf(L"Playing on '%s' channels 1 and 2: %d ms x%d\n", Out.Device().c_str(), iMs, iTimes);
        for (int i = 0; i < iTimes; ++i)
        {
            Out.StartSound(pSample, fVolume);
            std::this_thread::sleep_for(std::chrono::milliseconds(iMs + iGapMs));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        Out.Close();
        std::wprintf(L"Done.\n");
        return 0;
    }
    if (sVerb == L"render" || sVerb == L"hd" || sVerb == L"hdwav")
    {
        if (Args.size() < (sVerb == L"render" ? 3u : 2u))
        {
            std::wprintf(L"hapticsprobe render <recipe|classic:<recipe>|\"recipe text\"> <out.wav> [rate] [strength] [stereo]\n"
                         L"hapticsprobe hd <recipe|classic:<recipe>|\"recipe text\"> [strength] [pan] [times] [gap ms]\n"
                         L"hapticsprobe hdwav <file.wav> [strength] [pan] [times] [gap ms] [cue]\n");
            return 2;
        }
        Haptics::SRecipe Recipe;
        std::wstring sErr;
        std::shared_ptr<Haptics::SSample> pSample;
        if (sVerb == L"hdwav")
        {
            pSample = std::make_shared<Haptics::SSample>();
            FILE* pIn = nullptr;
            std::vector<std::uint8_t> Bytes;
            if (_wfopen_s(&pIn, Args[1].c_str(), L"rb") == 0 && pIn)
            {
                std::uint8_t Buf[65536];
                size_t n = 0;
                while ((n = std::fread(Buf, 1, sizeof(Buf), pIn)) > 0)
                {
                    Bytes.insert(Bytes.end(), Buf, Buf + n);
                }
                std::fclose(pIn);
            }
            if (!Haptics::ParseWav(Bytes.data(), Bytes.size(), pSample.get(), &sErr))
            {
                std::wprintf(L"Can't play %s: %s\n", Args[1].c_str(), Bytes.empty() ? L"can't read it" : sErr.c_str());
                return 2;
            }
            //The cue's HD recipe supplies the flags, ref and alternation the
            //game would play this wave with; without a cue, none.
            if (Args.size() > 6 && !FindForHD(Args[6], &Recipe))
            {
                std::wprintf(L"No HD recipe named %s\n", Args[6].c_str());
                return 2;
            }
            if (Args.size() <= 6)
            {
                Haptics::ParseRecipe(L"tone 1", &Recipe, nullptr);
            }
        }
        else if (!FindForHD(Args[1], &Recipe) && !Haptics::ParseRecipe(Args[1].c_str(), &Recipe, &sErr))
        {
            std::wprintf(L"Not a built-in recipe and not recipe text: %s\n", sErr.c_str());
            return 2;
        }
        if (sVerb == L"render")
        {
            //16-bit PCM: the left actuator alone (a centred recipe drives both
            //alike), or both with "stereo".
            const int iRate = Args.size() > 3 ? _wtoi(Args[3].c_str()) : 48000;
            const float fRenderStrength = Args.size() > 4 ? static_cast<float>(_wtof(Args[4].c_str())) : 1.0f;
            const bool bStereo = Args.size() > 5 && Args[5] == L"stereo";
            Haptics::CWaveMixer Mixer(iRate > 0 ? iRate : 48000);
            Mixer.Start(Recipe, fRenderStrength, 0.0f);
            std::vector<float> L(256), R(256);
            std::vector<short> Pcm;
            while (!Mixer.IsIdle() && Pcm.size() < static_cast<size_t>(Mixer.Rate()) * 60)
            {
                Mixer.Render(L.data(), R.data(), L.size());
                for (size_t i = 0; i < L.size(); ++i)
                {
                    Pcm.push_back(static_cast<short>(L[i] * 32767.0f));
                    if (bStereo)
                    {
                        Pcm.push_back(static_cast<short>(R[i] * 32767.0f));
                    }
                }
            }
            FILE* pFile = nullptr;
            if (_wfopen_s(&pFile, Args[2].c_str(), L"wb") != 0 || !pFile)
            {
                std::wprintf(L"Can't write %s\n", Args[2].c_str());
                return 1;
            }
            const unsigned int uData = static_cast<unsigned int>(Pcm.size() * 2);
            const unsigned int uRiff = 36 + uData;
            const unsigned int uRate = static_cast<unsigned int>(Mixer.Rate());
            const unsigned short uChannels = bStereo ? 2 : 1;
            const unsigned int uByteRate = uRate * 2u * uChannels;
            const unsigned int uFmtSize = 16;
            const unsigned short uPcm = 1, uAlign = static_cast<unsigned short>(2u * uChannels), uBits = 16;
            std::fwrite("RIFF", 1, 4, pFile); std::fwrite(&uRiff, 4, 1, pFile); std::fwrite("WAVEfmt ", 1, 8, pFile);
            std::fwrite(&uFmtSize, 4, 1, pFile); std::fwrite(&uPcm, 2, 1, pFile); std::fwrite(&uChannels, 2, 1, pFile);
            std::fwrite(&uRate, 4, 1, pFile); std::fwrite(&uByteRate, 4, 1, pFile); std::fwrite(&uAlign, 2, 1, pFile);
            std::fwrite(&uBits, 2, 1, pFile); std::fwrite("data", 1, 4, pFile); std::fwrite(&uData, 4, 1, pFile);
            std::fwrite(Pcm.data(), 2, Pcm.size(), pFile);
            std::fclose(pFile);
            std::wprintf(L"%s: %u frames at %u Hz\n", Args[2].c_str(), static_cast<unsigned int>(Pcm.size() / uChannels), uRate);
            return 0;
        }
        const float fStrength = Args.size() > 2 ? static_cast<float>(_wtof(Args[2].c_str())) : 1.0f;
        const float fPan      = Args.size() > 3 ? static_cast<float>(_wtof(Args[3].c_str())) : 0.0f;
        const int   iTimes    = Args.size() > 4 ? std::max(1, _wtoi(Args[4].c_str())) : 1;
        const int   iGapMs    = Args.size() > 5 ? std::max(0, _wtoi(Args[5].c_str())) : 600;
        Haptics::CAudioOut Out;
        Out.OpenAsync(L"DualSense");
        for (int i = 0; i < 300 && Out.State() == Haptics::CAudioOut::EState::Opening; ++i)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (!Out.IsRunning())
        {
            std::wprintf(L"No HD output: %s\n", Out.Error().c_str());
            return 1;
        }
        //Length of one play, from an offline render of the same recipe.
        Haptics::CWaveMixer Probe(48000);
        if (pSample)
        {
            Probe.StartSample(pSample, Recipe, 1.0f, 0.0f);
        }
        else
        {
            Probe.Start(Recipe, 1.0f, 0.0f);
        }
        std::vector<float> L(480), R(480);
        int iMs = 0;
        while (!Probe.IsIdle() && iMs < 30000)
        {
            Probe.Render(L.data(), R.data(), L.size());
            iMs += 10;
        }
        std::wprintf(L"Playing on '%s': %d ms x%d\n", Out.Device().c_str(), iMs, iTimes);
        for (int i = 0; i < iTimes; ++i)
        {
            if (pSample)
            {
                Out.StartSample(pSample, Recipe, fStrength, fPan);
            }
            else
            {
                Out.Start(Recipe, fStrength, fPan);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(iMs + iGapMs));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        const bool bStillRunning = Out.IsRunning();
        Out.Close();
        if (!bStillRunning)
        {
            std::wprintf(L"The output stopped: %s\n", Out.Error().c_str());
            return 1;
        }
        std::wprintf(L"Done.\n");
        return 0;
    }
    if (sVerb != L"info" && sVerb != L"feel" && sVerb != L"recipe" && sVerb != L"trigger" &&
        sVerb != L"kick" && sVerb != L"fire" && sVerb != L"reset" && sVerb != L"demo")
    {
        std::wprintf(L"hapticsprobe info | list | listhd | reset | demo | samples <folder>\n"
                     L"hapticsprobe feel <recipe> [strength] [pan] [times] [gap ms]\n"
                     L"hapticsprobe recipe \"<recipe text>\" [strength] [pan]\n"
                     L"hapticsprobe trigger <L|R|both> <effect...> [for <seconds>]\n"
                     L"hapticsprobe fire <L|R> <effect...> [kick <hz> <step ms> <strength>...] [auto <hz>] [every <ms>] [for <seconds>]\n"
                     L"hapticsprobe kick <L|R|both> <hz> <step ms> <strength> [...]   (plays it 5 times)\n"
                     L"hapticsprobe hd <recipe|classic:<recipe>|\"recipe text\"> [strength] [pan] [times] [gap ms]   (HD, the pad's audio device)\n"
                     L"hapticsprobe hdwav <file.wav> [strength] [pan] [times] [gap ms] [cue]   (plays a recorded wave there, as that cue)\n"
                     L"hapticsprobe speaker <file.wav> [volume] [times] [gap ms]   (plays a game sound on the pad's speaker channels)\n"
                     L"hapticsprobe render <recipe|classic:<recipe>|\"recipe text\"> <out.wav> [rate] [strength] [stereo]\n");
        return 2;
    }

    //"reset" is a cleanup verb, often run with no pad attached, so it gives up
    //sooner than the verbs someone is waiting on.
    if (!OpenPad(sVerb == L"reset" ? 20 : 40))
    {
        SDL_Quit();
        return 1;
    }

    int iResult = 0;
    if (sVerb == L"info")
    {
        const SDL_PropertiesID iProps = SDL_GetGamepadProperties(g_pPad);
        std::wprintf(L"pad: %hs\ntype: %hs\nconnection: %hs\nrumble: %hs\ntrigger effects: %hs\n",
            SDL_GetGamepadName(g_pPad),
            SDL_GetGamepadStringForType(SDL_GetRealGamepadType(g_pPad)),
            SDL_GetGamepadConnectionState(g_pPad) == SDL_JOYSTICK_CONNECTION_WIRELESS ? "wireless" : "wired",
            SDL_GetBooleanProperty(iProps, SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN, false) ? "yes" : "no",
            IsDualSense() ? "yes" : "no");
    }
    else if (sVerb == L"feel" || sVerb == L"recipe")
    {
        Haptics::SRecipe Recipe;
        std::wstring sErr;
        const bool bOk = Args.size() >= 2 &&
            (sVerb == L"feel" ? FindBuiltin(Args[1], &Recipe) : Haptics::ParseRecipe(Args[1].c_str(), &Recipe, &sErr));
        if (!bOk)
        {
            std::wprintf(L"%s\n", sVerb == L"feel" ? L"No such recipe; run 'hapticsprobe list'." : sErr.c_str());
            iResult = 2;
        }
        else
        {
            int iTimes = static_cast<int>(ArgFloat(Args, 4, 1.0f));
            if (iTimes < 1)  iTimes = 1;
            if (iTimes > 50) iTimes = 50;
            int iGapMs = static_cast<int>(ArgFloat(Args, 5, 350.0f));
            if (iGapMs < 0)    iGapMs = 0;
            if (iGapMs > 5000) iGapMs = 5000;
            PlayRecipe(Recipe, ArgFloat(Args, 2, 1.0f), ArgFloat(Args, 3, 0.0f), iTimes, iGapMs);
        }
    }
    else if (sVerb == L"trigger")
    {
        //hapticsprobe trigger R weapon 2 4 8 [fire N] [for S]
        double dSeconds = 8.0;
        std::vector<std::wstring> Effect(Args.begin() + (Args.size() >= 2 ? 2 : Args.size()), Args.end());
        if (Effect.size() >= 2 && Effect[Effect.size() - 2] == L"for")
        {
            dSeconds = _wtof(Effect.back().c_str());
            Effect.resize(Effect.size() - 2);
        }
        if (dSeconds < 0.0)  dSeconds = 0.0;
        if (dSeconds > 60.0) dSeconds = 60.0;
        std::wstring sEffect;
        for (const std::wstring& s : Effect)
        {
            sEffect += s + L" ";
        }
        const std::wstring sSide = Args.size() >= 2 ? Args[1] : L"";
        const bool bRight = sSide == L"R" || sSide == L"r" || sSide == L"both";
        const bool bLeft  = sSide == L"L" || sSide == L"l" || sSide == L"both";
        Haptics::STrigger Trigger;
        std::wstring sErr;
        if ((!bRight && !bLeft) || !Haptics::ParseTrigger(sEffect.c_str(), 1.0f, &Trigger, &sErr))
        {
            std::wprintf(L"%s\n", sErr.empty() ? L"Name a side: L, R or both." : sErr.c_str());
            iResult = 2;
        }
        else
        {
            HoldTrigger(bRight, bLeft, Trigger, dSeconds);
            Reset();
        }
    }
    else if (sVerb == L"fire")
    {
        //hapticsprobe fire R curve 0 1 1 2 4 6 0 0 0 0 kick 60 12 7 4 1 every 600 for 8
        const std::wstring sSide = Args.size() >= 2 ? Args[1] : L"";
        const bool bRight = sSide == L"R" || sSide == L"r";
        const bool bLeft  = sSide == L"L" || sSide == L"l";
        std::wstring sEffect, sKick, sErr;
        std::wstring* pPart = &sEffect;
        Haptics::SFiring Spec;
        double dSeconds = 8.0;
        bool bOk = bRight || bLeft;
        for (size_t i = 2; bOk && i < Args.size(); ++i)
        {
            const std::wstring& s = Args[i];
            const bool bLast = i + 1 >= Args.size();
            if (s == L"kick")
            {
                pPart = &sKick;
                Spec.bKick = true;
            }
            else if ((s == L"auto" || s == L"every" || s == L"for") && !bLast)
            {
                const std::wstring& sValue = Args[++i];
                if (s == L"auto")       Spec.iAutoHz = std::max(1, std::min(255, _wtoi(sValue.c_str())));
                else if (s == L"every") Spec.iEveryMs = std::max(0, std::min(10000, _wtoi(sValue.c_str())));
                else                    dSeconds = std::max(0.0, std::min(60.0, _wtof(sValue.c_str())));
                pPart = nullptr;
            }
            else if (pPart)
            {
                *pPart += s + L" ";
            }
            else
            {
                sErr = L"unexpected '" + s + L"' after a setting";
                bOk = false;
            }
        }
        Haptics::STrigger Rest;
        if (bOk && !Haptics::ParseTrigger(sEffect.c_str(), 1.0f, &Rest, &sErr))
        {
            bOk = false;
        }
        if (bOk && Spec.bKick && !Haptics::ParseKick(sKick.c_str(), &Spec.Kick, &sErr))
        {
            bOk = false;
        }
        if (!bOk)
        {
            std::wprintf(L"%s\n", sErr.empty() ? L"Name a side: L or R." : sErr.c_str());
            iResult = 2;
        }
        else
        {
            Spec.iFireRaw = Haptics::FiringPoint(Rest);
            FireTrigger(bRight, Rest, Spec, dSeconds);
            Reset();
        }
    }
    else if (sVerb == L"kick")
    {
        //hapticsprobe kick R 60 12 7 4 1: the same stepping the launcher does
        const std::wstring sSide = Args.size() >= 2 ? Args[1] : L"";
        const bool bRight = sSide == L"R" || sSide == L"r" || sSide == L"both";
        const bool bLeft  = sSide == L"L" || sSide == L"l" || sSide == L"both";
        std::wstring sKick;
        for (size_t i = 2; i < Args.size(); ++i)
        {
            sKick += Args[i] + L" ";
        }
        Haptics::SKick Kick;
        std::wstring sErr;
        if ((!bRight && !bLeft) || !Haptics::ParseKick(sKick.c_str(), &Kick, &sErr))
        {
            std::wprintf(L"%s\n", sErr.empty() ? L"Name a side: L, R or both." : sErr.c_str());
            iResult = 2;
        }
        else if (IsDualSense())
        {
            for (int iShot = 0; iShot < 5; ++iShot)
            {
                const double dStart = NowMs();
                int iLast = -1;
                for (;;)
                {
                    const int iLevel = Haptics::KickLevelAt(Kick, NowMs() - dStart, 1.0f);
                    if (iLevel < 0)
                    {
                        break;
                    }
                    if (iLevel != iLast)
                    {
                        const Haptics::STrigger Buzz = Haptics::TriggerVibration(0, iLevel, Kick.iHz);
                        SendTriggers(bRight ? &Buzz : nullptr, bLeft ? &Buzz : nullptr);
                        iLast = iLevel;
                    }
                    SDL_Delay(1);
                }
                const Haptics::STrigger Off = Haptics::TriggerOff();
                SendTriggers(bRight ? &Off : nullptr, bLeft ? &Off : nullptr);
                SDL_Delay(500);
            }
            Reset();
            std::wprintf(L"Played the kick 5 times.\n");
        }
        else
        {
            std::wprintf(L"Trigger kicks need a DualSense; this pad is not one.\n");
            iResult = 1;
        }
    }
    else if (sVerb == L"reset")
    {
        Reset();
        std::wprintf(L"Rumble off, triggers cleared.\n");
    }
    else
    {
        Demo();
    }

    SDL_CloseGamepad(g_pPad);
    SDL_Quit();
    return iResult;
}
