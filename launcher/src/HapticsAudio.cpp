#include "HapticsAudio.h"

//The launcher builds at a high warning level with warnings as errors; the
//Windows SDK's own headers trip C4324 (structure padding) under it.
#pragma warning(push)
#pragma warning(disable: 4324)
#include <windows.h>
#include <audioclient.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>
#include <ks.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#pragma warning(pop)

#include <algorithm>
#include <atomic>
#include <cwctype>
#include <mutex>
#include <thread>
#include <vector>

#pragma comment(lib, "ole32.lib")

namespace Haptics
{

namespace
{
    template <typename T>
    void SafeRelease(T*& p)
    {
        if (p)
        {
            p->Release();
            p = nullptr;
        }
    }

    std::wstring HrText(const wchar_t* pszWhat, const HRESULT hr)
    {
        wchar_t sz[96];
        swprintf_s(sz, L"%s failed (0x%08lx)", pszWhat, static_cast<unsigned long>(hr));
        return sz;
    }

    //How far ahead of the device the render loop keeps the buffer filled. Low
    //enough that a cue lands within a frame or two of the shot, high enough to
    //ride out a late wake-up of the thread.
    constexpr double kLeadMs  = 15.0;
    constexpr DWORD  kPollMs  = 4;
    constexpr REFERENCE_TIME kBufferHns = 400000; //40 ms requested from WASAPI
}

struct CAudioOut::SImpl
{
    struct SCue
    {
        SRecipe Recipe;
        float   fStrength;
        float   fPan;
        float   fGain;
        std::shared_ptr<const SSample> pSample; //set: play this instead of the recipe's layers
        float   fDelayMs = 0.0f;                //holds a sample back
    };

    struct SSound
    {
        int   iSlot;   //0 plays once; above 0 loops in that slot; below 0 stops slot -iSlot
        float fVolume;
        std::shared_ptr<const SSample> pSample;
        float fPitch = 1.0f;
        float fDelayMs = 0.0f;
    };

    std::thread         Thread;
    std::atomic<EState> eState{ EState::Closed };
    std::atomic<bool>   bStop{ false };

    mutable std::mutex Lock; //guards everything below
    std::vector<SCue>  Pending;
    std::vector<SSound> PendingSounds;
    bool               bClearPending = false;
    std::wstring       sDevice;
    std::wstring       sError;

    void Run(std::wstring sHint);
    void Fail(const std::wstring& sWhy)
    {
        {
            std::lock_guard<std::mutex> Guard(Lock);
            sError = sWhy;
        }
        eState = EState::Failed;
    }
};

CAudioOut::CAudioOut()
    : m_pImpl(new SImpl)
{
}

CAudioOut::~CAudioOut()
{
    Close();
    delete m_pImpl;
}

CAudioOut::EState CAudioOut::State() const
{
    return m_pImpl->eState.load();
}

void CAudioOut::OpenAsync(const wchar_t* const pszNameHint)
{
    SImpl& I = *m_pImpl;
    const EState eNow = I.eState.load();
    if (eNow != EState::Closed && eNow != EState::Failed)
    {
        return;
    }
    if (I.Thread.joinable())
    {
        I.Thread.join(); //a failed thread has already returned
    }
    {
        std::lock_guard<std::mutex> Guard(I.Lock);
        I.Pending.clear();
        I.bClearPending = false;
        I.sDevice.clear();
        I.sError.clear();
    }
    I.bStop = false;
    I.eState = EState::Opening;
    I.Thread = std::thread(&SImpl::Run, &I, std::wstring(pszNameHint ? pszNameHint : L"DualSense"));
}

void CAudioOut::Close()
{
    SImpl& I = *m_pImpl;
    I.bStop = true;
    if (I.Thread.joinable())
    {
        I.Thread.join();
    }
    I.eState = EState::Closed;
}

std::wstring CAudioOut::Device() const
{
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    return m_pImpl->sDevice;
}

std::wstring CAudioOut::Error() const
{
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    return m_pImpl->sError;
}

void CAudioOut::Start(const SRecipe& Recipe, const float fStrength, const float fPan, const float fGain)
{
    if (!IsRunning())
    {
        return;
    }
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    if (m_pImpl->Pending.size() < 64) //a stalled render thread must not grow this forever
    {
        m_pImpl->Pending.push_back({ Recipe, fStrength, fPan, fGain, nullptr, 0.0f });
    }
}

void CAudioOut::StartSample(const std::shared_ptr<const SSample>& pSample, const SRecipe& Recipe,
                            const float fStrength, const float fPan, const float fGain, const float fDelayMs)
{
    if (!IsRunning() || !pSample)
    {
        return;
    }
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    if (m_pImpl->Pending.size() < 64)
    {
        m_pImpl->Pending.push_back({ Recipe, fStrength, fPan, fGain, pSample, fDelayMs });
    }
}

void CAudioOut::Clear()
{
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    m_pImpl->Pending.clear();
    m_pImpl->PendingSounds.clear();
    m_pImpl->bClearPending = true;
}

void CAudioOut::StartSound(const std::shared_ptr<const SSample>& pSample, const float fVolume, const float fPitch,
                           const float fDelayMs)
{
    if (!IsRunning() || !pSample)
    {
        return;
    }
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    if (m_pImpl->PendingSounds.size() < 64)
    {
        m_pImpl->PendingSounds.push_back({ 0, fVolume, pSample, fPitch, fDelayMs });
    }
}

void CAudioOut::LoopSound(const int iSlot, const std::shared_ptr<const SSample>& pSample, const float fVolume,
                          const float fDelayMs)
{
    if (!IsRunning() || !pSample || iSlot <= 0)
    {
        return;
    }
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    if (m_pImpl->PendingSounds.size() < 64)
    {
        m_pImpl->PendingSounds.push_back({ iSlot, fVolume, pSample, 1.0f, fDelayMs });
    }
}

void CAudioOut::StopSound(const int iSlot)
{
    if (iSlot <= 0)
    {
        return;
    }
    std::lock_guard<std::mutex> Guard(m_pImpl->Lock);
    m_pImpl->PendingSounds.push_back({ -iSlot, 0.0f, nullptr });
}

void CAudioOut::SImpl::Run(const std::wstring sHint)
{
    const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IMMDeviceEnumerator* pEnum   = nullptr;
    IMMDeviceCollection* pList   = nullptr;
    IMMDevice*           pDevice = nullptr;
    IAudioClient*        pClient = nullptr;
    IAudioRenderClient*  pRender = nullptr;
    WAVEFORMATEX*        pMix    = nullptr;
    bool bStarted = false;

    auto Cleanup = [&]()
    {
        if (bStarted && pClient)
        {
            pClient->Stop();
        }
        SafeRelease(pRender);
        SafeRelease(pClient);
        if (pMix)
        {
            CoTaskMemFree(pMix);
            pMix = nullptr;
        }
        SafeRelease(pDevice);
        SafeRelease(pList);
        SafeRelease(pEnum);
        if (SUCCEEDED(hrCo))
        {
            CoUninitialize();
        }
    };

    HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&pEnum));
    if (FAILED(hr)) { Fail(HrText(L"device enumerator", hr)); Cleanup(); return; }
    hr = pEnum->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &pList);
    if (FAILED(hr)) { Fail(HrText(L"endpoint list", hr)); Cleanup(); return; }

    //The first active playback device whose name holds the hint and that has
    //the four channels the actuators need.
    std::wstring sName;
    UINT nCount = 0;
    pList->GetCount(&nCount);
    for (UINT i = 0; i < nCount && !pDevice; ++i)
    {
        IMMDevice* pCandidate = nullptr;
        if (FAILED(pList->Item(i, &pCandidate)))
        {
            continue;
        }
        IPropertyStore* pProps = nullptr;
        std::wstring sCandidate;
        if (SUCCEEDED(pCandidate->OpenPropertyStore(STGM_READ, &pProps)))
        {
            PROPVARIANT Var;
            PropVariantInit(&Var);
            if (SUCCEEDED(pProps->GetValue(PKEY_Device_FriendlyName, &Var)) && Var.vt == VT_LPWSTR && Var.pwszVal)
            {
                sCandidate = Var.pwszVal;
            }
            PropVariantClear(&Var);
            SafeRelease(pProps);
        }
        bool bFits = false;
        if (sCandidate.find(sHint) != std::wstring::npos)
        {
            IAudioClient* pProbe = nullptr;
            if (SUCCEEDED(pCandidate->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pProbe))))
            {
                WAVEFORMATEX* pFmt = nullptr;
                if (SUCCEEDED(pProbe->GetMixFormat(&pFmt)) && pFmt)
                {
                    bFits = pFmt->nChannels >= 4;
                    CoTaskMemFree(pFmt);
                }
                SafeRelease(pProbe);
            }
        }
        if (bFits)
        {
            pDevice = pCandidate;
            sName = sCandidate;
        }
        else
        {
            SafeRelease(pCandidate);
        }
    }
    if (!pDevice)
    {
        Fail(L"no four-channel playback device named like '" + sHint + L"'");
        Cleanup();
        return;
    }

    hr = pDevice->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&pClient));
    if (FAILED(hr)) { Fail(HrText(L"activate", hr)); Cleanup(); return; }
    hr = pClient->GetMixFormat(&pMix);
    if (FAILED(hr) || !pMix) { Fail(HrText(L"mix format", hr)); Cleanup(); return; }
    const bool bFloat = pMix->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
        (pMix->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
         reinterpret_cast<WAVEFORMATEXTENSIBLE*>(pMix)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT);
    if (!bFloat && pMix->wBitsPerSample != 16)
    {
        Fail(L"unsupported sample format on " + sName);
        Cleanup();
        return;
    }
    hr = pClient->Initialize(AUDCLNT_SHAREMODE_SHARED, 0, kBufferHns, 0, pMix, nullptr);
    if (FAILED(hr)) { Fail(HrText(L"initialize", hr)); Cleanup(); return; }
    hr = pClient->GetService(IID_PPV_ARGS(&pRender));
    if (FAILED(hr)) { Fail(HrText(L"render service", hr)); Cleanup(); return; }
    UINT32 nBuffer = 0;
    pClient->GetBufferSize(&nBuffer);
    hr = pClient->Start();
    if (FAILED(hr)) { Fail(HrText(L"start", hr)); Cleanup(); return; }
    bStarted = true;

    {
        std::lock_guard<std::mutex> Guard(Lock);
        sDevice = sName;
    }
    eState = EState::Running;

    const int iRate = static_cast<int>(pMix->nSamplesPerSec);
    const int iChannels = pMix->nChannels;
    const UINT32 nLead = std::min<UINT32>(nBuffer, static_cast<UINT32>(kLeadMs / 1000.0 * iRate));
    CWaveMixer Mixer(iRate);
    CSpeakerMixer Speaker(iRate);
    std::vector<float> Left(nBuffer), Right(nBuffer), SpeakerLeft(nBuffer), SpeakerRight(nBuffer);
    std::vector<SCue> Taken;
    std::vector<SSound> TakenSounds;

    while (!bStop)
    {
        {
            std::lock_guard<std::mutex> Guard(Lock);
            if (bClearPending)
            {
                Mixer.Clear();
                Speaker.Clear();
                bClearPending = false;
            }
            Taken.swap(Pending);
            TakenSounds.swap(PendingSounds);
        }
        for (const SSound& Sound : TakenSounds)
        {
            if (Sound.iSlot < 0)       Speaker.Stop(-Sound.iSlot);
            else if (Sound.iSlot == 0) Speaker.Play(Sound.pSample, Sound.fVolume, Sound.fPitch, Sound.fDelayMs);
            else                       Speaker.Loop(Sound.iSlot, Sound.pSample, Sound.fVolume, Sound.fDelayMs);
        }
        TakenSounds.clear();
        for (const SCue& Cue : Taken)
        {
            if (Cue.pSample)
            {
                Mixer.StartSample(Cue.pSample, Cue.Recipe, Cue.fStrength, Cue.fPan, Cue.fGain, Cue.fDelayMs);
            }
            else
            {
                Mixer.Start(Cue.Recipe, Cue.fStrength, Cue.fPan, Cue.fGain);
            }
        }
        Taken.clear();

        UINT32 nPadding = 0;
        hr = pClient->GetCurrentPadding(&nPadding);
        if (FAILED(hr))
        {
            Fail(HrText(L"padding", hr)); //AUDCLNT_E_DEVICE_INVALIDATED when the pad or the stream goes away
            break;
        }
        if (nPadding < nLead)
        {
            const UINT32 nFrames = nLead - nPadding;
            BYTE* pData = nullptr;
            hr = pRender->GetBuffer(nFrames, &pData);
            if (FAILED(hr))
            {
                Fail(HrText(L"get buffer", hr));
                break;
            }
            DWORD dwFlags = 0;
            if (Mixer.IsIdle() && Speaker.IsIdle())
            {
                dwFlags = AUDCLNT_BUFFERFLAGS_SILENT;
                Mixer.Render(Left.data(), Right.data(), nFrames); //keeps the mixer's clock with the device's
            }
            else
            {
                Mixer.Render(Left.data(), Right.data(), nFrames);
                Speaker.Render(SpeakerLeft.data(), SpeakerRight.data(), nFrames);
                //Channels 1 and 2 are the speaker (or a headset in the pad's jack), 3 and 4 the actuators.
                for (UINT32 f = 0; f < nFrames; ++f)
                {
                    for (int c = 0; c < iChannels; ++c)
                    {
                        const float v = c == 0 ? SpeakerLeft[f] : c == 1 ? SpeakerRight[f] :
                                        c == 2 ? Left[f] : c == 3 ? Right[f] : 0.0f;
                        if (bFloat)
                        {
                            reinterpret_cast<float*>(pData)[f * iChannels + c] = v;
                        }
                        else
                        {
                            reinterpret_cast<short*>(pData)[f * iChannels + c] = static_cast<short>(v * 32767.0f);
                        }
                    }
                }
            }
            hr = pRender->ReleaseBuffer(nFrames, dwFlags);
            if (FAILED(hr))
            {
                Fail(HrText(L"release buffer", hr));
                break;
            }
        }
        Sleep(kPollMs);
    }

    if (eState.load() == EState::Running)
    {
        eState = EState::Closed;
    }
    Cleanup();
}


CSampleBank LoadSampleFolder(const std::wstring& sDir, std::vector<std::wstring>* const pNotes)
{
    CSampleBank Bank;
    WIN32_FIND_DATAW Find;
    const HANDLE hFind = FindFirstFileW((sDir + L"\\*.wav").c_str(), &Find);
    if (hFind == INVALID_HANDLE_VALUE)
    {
        return Bank;
    }
    do
    {
        if (Find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        {
            continue;
        }
        const std::wstring sFile = Find.cFileName;
        std::wstring sName;
        float fMinStrength = 0.0f;
        if (!ParseSampleFileName(sFile, &sName, &fMinStrength))
        {
            if (pNotes) pNotes->push_back(sFile + L": not named <recipe>[@<min strength>][.<take>].wav, skipped");
            continue;
        }
        if (Find.nFileSizeHigh != 0 || Find.nFileSizeLow > 32u * 1024u * 1024u)
        {
            if (pNotes) pNotes->push_back(sFile + L": over 32 MB, skipped");
            continue;
        }
        const HANDLE hFile = CreateFileW((sDir + L"\\" + sFile).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE)
        {
            if (pNotes) pNotes->push_back(sFile + L": can't open");
            continue;
        }
        std::vector<std::uint8_t> Bytes(Find.nFileSizeLow);
        DWORD dwRead = 0;
        const BOOL bRead = Bytes.empty() ? TRUE : ReadFile(hFile, Bytes.data(), static_cast<DWORD>(Bytes.size()), &dwRead, nullptr);
        CloseHandle(hFile);
        if (!bRead || dwRead != Bytes.size())
        {
            if (pNotes) pNotes->push_back(sFile + L": read failed");
            continue;
        }
        auto pSample = std::make_shared<SSample>();
        std::wstring sErr;
        if (!ParseWav(Bytes.data(), Bytes.size(), pSample.get(), &sErr))
        {
            if (pNotes) pNotes->push_back(sFile + L": " + sErr);
            continue;
        }
        STake Take;
        Take.pSample = pSample;
        Take.fMinStrength = fMinStrength;
        Bank[sName].push_back(Take);
    }
    while (FindNextFileW(hFind, &Find));
    FindClose(hFind);
    return Bank;
}

}
