// Setup's entry point. With no arguments it runs the installer's pages
// (SetupUi.cpp). The switches below run one job without any window, for the
// release script and for testing:
//
//   /build <game folder> <output file> [/transcended <DeusEx.u>]
//       Builds DeusEx.u from the game's Transcended and writes it; /transcended
//       names Transcended's own DeusEx.u when it isn't in the game's folder, as
//       merge/release.py's --transcended-deusex does after a hand install.
//       Exit 0: built and identical to the release's; 2: built but different;
//       3: the patches don't fit this Transcended; 1: anything else.
//   /silent-install <game folder>
//       Checks, builds and installs; prints the findings and the report.
//       Exit 0: installed; 4: a stop finding; 1: the build or copy failed.
//   /silent-uninstall <game folder>
//       Exit 0: removed; 5: some files were in use and are left, with the
//       record, for another run; 1: no install record there.
//
// /payload reads the archive from a file instead of Setup's own resources.

#include "SetupEngine.h"
#include "SetupInstall.h"
#include "SetupUi.h"

#pragma warning(push, 0)
#include <shellapi.h>
#pragma warning(pop)

#include <algorithm>
#include <string>
#include <vector>

#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace
{
    //A GUI program has no console of its own. Output goes to the handle the
    //caller passed (a script's pipe), else to the console it was run from.
    void Print(const std::wstring& sText)
    {
        static bool bChecked = false;
        if (!bChecked)
        {
            const HANDLE hGiven = GetStdHandle(STD_OUTPUT_HANDLE);
            if (!hGiven || hGiven == INVALID_HANDLE_VALUE)
                AttachConsole(ATTACH_PARENT_PROCESS);
            bChecked = true;
        }
        const HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        if (!h || h == INVALID_HANDLE_VALUE)
            return;
        const std::string s = SetupEngine::WideToUtf8(sText);
        DWORD dwWritten = 0;
        WriteFile(h, s.data(), static_cast<DWORD>(s.size()), &dwWritten, nullptr);
    }

    int HeadlessBuild(const std::wstring& sGame, const std::wstring& sOut, const std::wstring& sPayloadFile,
                      const std::wstring& sTranscended)
    {
        SetupEngine::CReport Report;
        SetupEngine::Payload P;
        std::wstring sError;
        if (!SetupEngine::LoadPayload(sPayloadFile, P, sError))
        {
            Print(L"setup: " + sError + L"\r\n");
            return 1;
        }
        const std::string sTested = PayloadArchive::Meta(P.A, "transcended_sha256");
        SetupEngine::TranscendedSource Source;
        if (sTranscended.empty())
        {
            Source = SetupEngine::FindTranscendedSource(sGame, sTested);
        }
        else
        {
            std::string sHash;
            if (!SetupEngine::Sha256File(sTranscended, sHash))
            {
                Print(L"setup: can't read " + sTranscended + L"\r\n");
                return 1;
            }
            Source.sPath = sTranscended;
            Source.bTested = sHash == sTested;
        }
        const SetupEngine::BuildResult R = SetupEngine::BuildDeusEx(P, sGame, Source, Report, nullptr, nullptr);
        Print(Report.Text());
        if (R.eOutcome != SetupEngine::BuildOutcome::Built)
            return R.eOutcome == SetupEngine::BuildOutcome::PatchesDontFit ? 3 : 1;
        if (!SetupEngine::WriteAll(sOut, R.sPackage))
        {
            Print(L"setup: can't write " + sOut + L"\r\n");
            return 1;
        }
        return R.bMatchesRelease ? 0 : 2;
    }

    int HeadlessInstall(const std::wstring& sGame, const std::wstring& sPayloadFile)
    {
        SetupEngine::CReport Report;
        SetupEngine::Payload P;
        std::wstring sError;
        if (!SetupEngine::LoadPayload(sPayloadFile, P, sError))
        {
            Print(L"setup: " + sError + L"\r\n");
            return 1;
        }
        const SetupInstall::Check C = SetupInstall::Gather(P, sGame);
        bool bStop = false;
        for (const SetupFindings::Id eId : SetupFindings::Evaluate(C.Facts))
        {
            const SetupFindings::Message M = SetupFindings::Describe(eId, C.Params);
            Print(std::wstring(M.eTier == SetupFindings::Tier::Stop ? L"STOP: " : L"WARN: ") + M.sTitle + L"\r\n");
            bStop = bStop || M.eTier == SetupFindings::Tier::Stop;
        }
        if (bStop)
            return 4;
        const SetupEngine::BuildResult B = SetupEngine::BuildDeusEx(P, sGame, C.Source, Report, nullptr, nullptr);
        int iExit = 1;
        if (B.eOutcome == SetupEngine::BuildOutcome::Built)
        {
            const SetupInstall::Result R = SetupInstall::Install(P, sGame, B.sPackage, SetupInstall::Options(), Report, nullptr);
            for (const SetupFindings::Id eId : R.Notes)
                Print(L"NOTE: " + SetupFindings::Describe(eId, R.Params).sTitle + L"\r\n");
            if (!B.bMatchesRelease)
                Print(L"NOTE: " + SetupFindings::Describe(SetupFindings::Id::BuildUnmatched, R.Params).sTitle + L"\r\n");
            iExit = R.bOk ? 0 : 1;
        }
        Print(Report.Text());
        return iExit;
    }

    int HeadlessUninstall(const std::wstring& sGame)
    {
        SetupEngine::CReport Report;
        const SetupInstall::Result R = SetupInstall::Uninstall(sGame, SetupInstall::Options(), Report);
        for (const SetupFindings::Id eId : R.Notes)
            Print(L"NOTE: " + SetupFindings::Describe(eId, R.Params).sTitle + L"\r\n");
        Print(Report.Text());
        SetupInstall::RemoveAfterExit(R.sRemoveOnExit);
        if (!R.bOk)
            return 1;
        const bool bIncomplete = std::find(R.Notes.begin(), R.Notes.end(), SetupFindings::Id::UninstallIncomplete) != R.Notes.end();
        return bIncomplete ? 5 : 0;
    }
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    int iArgc = 0;
    LPWSTR* ppszArgv = CommandLineToArgvW(GetCommandLineW(), &iArgc);
    std::vector<std::wstring> Args;
    for (int i = 1; ppszArgv && i < iArgc; ++i)
        Args.emplace_back(ppszArgv[i]);
    LocalFree(ppszArgv);

    //Takes "<name> <value>" out of the arguments and returns the value, or empty.
    auto TakeOption = [&Args](const wchar_t* pszName) -> std::wstring
    {
        for (size_t i = 0; i + 1 < Args.size(); ++i)
        {
            if (_wcsicmp(Args[i].c_str(), pszName) == 0)
            {
                const std::wstring sValue = Args[i + 1];
                Args.erase(Args.begin() + static_cast<std::ptrdiff_t>(i), Args.begin() + static_cast<std::ptrdiff_t>(i) + 2);
                return sValue;
            }
        }
        return std::wstring();
    };
    const std::wstring sPayloadFile = TakeOption(L"/payload");
    if (!Args.empty() && _wcsicmp(Args[0].c_str(), L"/build") == 0)
    {
        const std::wstring sTranscended = TakeOption(L"/transcended");
        if (Args.size() == 3)
            return HeadlessBuild(Args[1], Args[2], sPayloadFile, sTranscended);
    }
    if (Args.size() == 2 && _wcsicmp(Args[0].c_str(), L"/silent-install") == 0)
        return HeadlessInstall(Args[1], sPayloadFile);
    if (Args.size() == 2 && _wcsicmp(Args[0].c_str(), L"/silent-uninstall") == 0)
        return HeadlessUninstall(Args[1]);
    return SetupUi::Run(hInstance, Args, sPayloadFile);
}
