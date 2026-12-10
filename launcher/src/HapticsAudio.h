#pragma once
// HD haptics output: plays a Haptics::CWaveMixer on a DualSense's two haptic
// actuators, which are channels 3 and 4 of the pad's four-channel audio
// device. Covers a wired DualSense and the composite wired DualSense that
// Vibeshine presents to a streamed game (gamepad = auto with its haptics
// component), which forwards those channels to a Moonlight client.
//
// A thread of its own owns the WASAPI stream, so opening, rendering and a
// device that disappears never block the game thread. The game thread asks
// for an open, reads the state, and queues cues; nothing it calls waits on
// the device.
//
// The thread, its locks and the Windows audio headers stay in the .cpp: the
// launcher includes this beside the engine's headers, which break <thread>
// and <ctime> when those come after them.

#include "Haptics.h"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Haptics
{
    class CAudioOut
    {
    public:
        enum class EState { Closed, Opening, Running, Failed };

        CAudioOut();
        ~CAudioOut();
        CAudioOut(const CAudioOut&) = delete;
        CAudioOut& operator=(const CAudioOut&) = delete;

        // Starts looking for a playback device whose name contains
        // pszNameHint and has at least four channels, then plays silence on it
        // until a cue arrives. Returns at once; State() reports the outcome.
        // Ignored unless the state is Closed or Failed.
        void OpenAsync(const wchar_t* pszNameHint = L"DualSense");

        // Stops the stream and joins the thread. Safe in any state.
        void Close();

        EState State() const;
        bool IsRunning() const { return State() == EState::Running; }

        // The device in use once Running; why it failed once Failed.
        std::wstring Device() const;
        std::wstring Error() const;

        // Queue a cue or drop everything sounding. Cheap; never waits on the
        // device. Start and StartSample are ignored unless Running. fGain is the
        // output's level setting,
        // kept apart from the cue's strength (see CWaveMixer::Start).
        void Start(const SRecipe& Recipe, float fStrength, float fPan, float fGain = 1.0f);
        // fDelayMs holds a recorded wave back; hold a recipe back with Haptics::Delayed.
        void StartSample(const std::shared_ptr<const SSample>& pSample, const SRecipe& Recipe,
                         float fStrength, float fPan, float fGain = 1.0f, float fDelayMs = 0.0f);
        void Clear();

        // Game sounds on the pad's speaker channels (1 and 2), beside the
        // actuators. A loop holds iSlot (1 and up) until StopSound or another
        // LoopSound for that slot. Starts are ignored unless Running; Clear drops
        // them too.
        void StartSound(const std::shared_ptr<const SSample>& pSample, float fVolume, float fPitch = 1.0f, float fDelayMs = 0.0f);
        void LoopSound(int iSlot, const std::shared_ptr<const SSample>& pSample, float fVolume, float fDelayMs = 0.0f);
        void StopSound(int iSlot);

    private:
        struct SImpl;
        SImpl* m_pImpl;
    };

    // Reads every WAV file in sDir (no trailing separator) into a bank keyed
    // by recipe, named as ParseSampleFileName reads them. A file that doesn't
    // parse is skipped and noted in *pNotes; a missing folder gives an empty
    // bank.
    CSampleBank LoadSampleFolder(const std::wstring& sDir, std::vector<std::wstring>* pNotes);
}
