#pragma once

#include "PayloadArchive.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

#pragma warning(push, 0)
#include <windows.h>
#pragma warning(pop)

// Setup's Win32 layer: files, hashing, running UCC, and the build of
// DeusEx.u. The decisions live in the pure units beside it; this gathers
// facts and carries out what they decide.
namespace SetupEngine
{
    //A running record of what Setup did, saved as the report a player can
    //attach to a problem report. The user-profile folder is written as
    //%USERPROFILE%, so the report names no account.
    class CReport
    {
    public:
        void Line(const std::wstring& sLine);
        const std::wstring& Text() const { return m_sText; }
        bool Save(const std::wstring& sPath) const;

    private:
        std::wstring m_sText;
    };

    //Percent done and a plain step name, for the progress page.
    using Progress = std::function<void(int, const wchar_t*)>;

    std::wstring Utf8ToWide(const std::string& s);
    std::string WideToUtf8(const std::wstring& s);

    bool ReadAll(const std::wstring& sPath, std::string& sOut);
    bool WriteAll(const std::wstring& sPath, const std::string& sData);
    bool FileExists(const std::wstring& sPath);
    bool DirExists(const std::wstring& sPath);
    bool MakeDirs(const std::wstring& sPath);
    //File names (not paths) in a folder matching a pattern; files only.
    std::vector<std::wstring> ListFiles(const std::wstring& sDir, const wchar_t* pszPattern = L"*");
    //Deletes a folder Setup created; refuses any path without "DXGO-" in its last part.
    bool DeleteWorkTree(const std::wstring& sRoot);
    uint64_t FileSize(const std::wstring& sPath);

    std::string Sha256Hex(const std::string& sData);
    bool Sha256File(const std::wstring& sPath, std::string& sHex);

    struct RunResult
    {
        bool bStarted = false;
        bool bTimedOut = false;
        DWORD dwExit = 0;
        std::string sOutput; //stdout and stderr together
    };
    RunResult Run(const std::wstring& sExe, const std::wstring& sArgs, const std::wstring& sCwd,
                  const std::string& sStdin, DWORD dwTimeoutMs);

    struct Payload
    {
        std::string sData;
        PayloadArchive::Archive A;
        std::string Bytes(const PayloadArchive::File& F) const { return sData.substr(F.Offset, F.Size); }
        std::string Bytes(const std::string& sName) const;
    };
    //From Setup's own resources, or from a file when sFile is set (development).
    bool LoadPayload(const std::wstring& sFile, Payload& Out, std::wstring& sError);

    //Which DeusEx.u in Transcended's folder to build from.
    struct TranscendedSource
    {
        std::wstring sPath;          //empty when the folder has no DeusEx.u at all
        bool bTested = false;        //it has the hash the release was tested with
        bool bIsOverhaul = false;    //it is an earlier install of the merge (it holds PadHaptics)
    };
    TranscendedSource FindTranscendedSource(const std::wstring& sGame, const std::string& sTestedHash);

    enum class BuildOutcome
    {
        Built,
        PatchesDontFit, //this Transcended differs where the overhaul edits it
        Failed,         //anything else: a missing file, UCC failing, a full disk
        Cancelled,
    };

    struct BuildResult
    {
        BuildOutcome eOutcome = BuildOutcome::Failed;
        std::string sPackage;         //the stamped DeusEx.u when Built
        bool bMatchesRelease = false; //its SHA-256 equals the release's
    };

    BuildResult BuildDeusEx(const Payload& P, const std::wstring& sGame, const TranscendedSource& Source,
                            CReport& Report, const Progress& OnProgress, const std::atomic<bool>* pCancel);
}
