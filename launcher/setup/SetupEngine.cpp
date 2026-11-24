#include "SetupEngine.h"

#include "IniEdit.h"
#include "UcSource.h"
#include "UnrealPackage.h"

#pragma warning(push, 0)
#include <bcrypt.h>
#pragma warning(pop)

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cwctype>

#pragma comment(lib, "bcrypt.lib")

namespace
{
    //UCC's export crashes once its System folder's path reaches 124 characters
    //(measured: 123 works). The work folder stays well under that.
    const size_t kMaxWorkSystemPath = 100;
    const DWORD kUccTimeoutMs = 10 * 60 * 1000;

    std::wstring LowerW(std::wstring s)
    {
        for (wchar_t& c : s)
            c = static_cast<wchar_t>(std::towlower(c));
        return s;
    }

    bool EndsWithI(const std::wstring& s, const std::wstring& sSuffix)
    {
        return s.size() >= sSuffix.size() && LowerW(s.substr(s.size() - sSuffix.size())) == LowerW(sSuffix);
    }

    bool StartsWithI(const std::wstring& s, const std::wstring& sPrefix)
    {
        return s.size() >= sPrefix.size() && LowerW(s.substr(0, sPrefix.size())) == LowerW(sPrefix);
    }

    std::wstring Hex32(uint64_t u)
    {
        wchar_t sz[24];
        swprintf_s(sz, L"%08llX", u & 0xFFFFFFFFull);
        return sz;
    }

    //A fresh, short work folder: the short form of %TEMP%, else the system drive's root.
    std::wstring NewWorkFolder(SetupEngine::CReport& Report)
    {
        std::vector<std::wstring> Bases;
        wchar_t szTemp[MAX_PATH] = {};
        if (GetTempPathW(MAX_PATH, szTemp))
        {
            wchar_t szShort[MAX_PATH] = {};
            Bases.push_back(GetShortPathNameW(szTemp, szShort, MAX_PATH) ? szShort : szTemp);
        }
        wchar_t szDrive[8] = {};
        if (GetEnvironmentVariableW(L"SystemDrive", szDrive, 8))
            Bases.push_back(std::wstring(szDrive) + L"\\");
        for (std::wstring sBase : Bases)
        {
            if (!sBase.empty() && sBase.back() != L'\\')
                sBase += L'\\';
            const std::wstring sWork = sBase + L"DXGO-" + Hex32(GetTickCount64() ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 16));
            if ((sWork + L"\\System\\").size() > kMaxWorkSystemPath)
            {
                Report.Line(L"work folder: " + sBase + L" is too long a path for the compiler");
                continue;
            }
            if (CreateDirectoryW(sWork.c_str(), nullptr))
                return sWork;
            Report.Line(L"work folder: can't create " + sWork + L" (Windows code " + std::to_wstring(GetLastError()) + L")");
        }
        return std::wstring();
    }

    std::string LastLines(const std::string& sText, size_t Count)
    {
        size_t Pos = sText.size();
        for (size_t i = 0; i < Count && Pos > 0; ++i)
        {
            const size_t Nl = sText.rfind('\n', Pos - 1);
            if (Nl == std::string::npos)
            {
                Pos = 0;
                break;
            }
            Pos = Nl;
        }
        return sText.substr(Pos);
    }

    std::wstring Latin1ToWide(const std::string& s)
    {
        std::wstring w;
        w.reserve(s.size());
        for (const char c : s)
            w += static_cast<wchar_t>(static_cast<unsigned char>(c));
        return w;
    }

    bool IsWordChar(char c)
    {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

    //A UCC output line that reports a problem, by merge/build.py's rule.
    bool IsProblemLine(const std::string& sLine, const std::vector<std::string>& ExpectedMisses)
    {
        bool bWordError = false;
        for (size_t At = sLine.find("Error"); At != std::string::npos; At = sLine.find("Error", At + 1))
        {
            const bool bBefore = At == 0 || !IsWordChar(sLine[At - 1]);
            const bool bAfter = At + 5 >= sLine.size() || !IsWordChar(sLine[At + 5]);
            if (bBefore && bAfter)
                bWordError = true;
        }
        const bool bFlagged = bWordError || sLine.find("Warning") != std::string::npos ||
                              sLine.find("Critical") != std::string::npos || sLine.find("Failed") != std::string::npos;
        if (!bFlagged || sLine.find("Success - 0 Errors, 0 Warnings") != std::string::npos)
            return false;
        std::string sTrimmed = sLine;
        while (!sTrimmed.empty() && std::isspace(static_cast<unsigned char>(sTrimmed.back())))
            sTrimmed.pop_back();
        for (const std::string& sMiss : ExpectedMisses)
        {
            if (sTrimmed.size() >= sMiss.size() && sTrimmed.compare(sTrimmed.size() - sMiss.size(), sMiss.size(), sMiss) == 0)
                return false;
        }
        return true;
    }

    //The ini can only name a path in the system code page; a path outside it
    //is written in its short form, which is plain ASCII.
    std::string IniPath(const std::wstring& sPath)
    {
        BOOL bLossy = FALSE;
        const int n = WideCharToMultiByte(CP_ACP, WC_NO_BEST_FIT_CHARS, sPath.c_str(), -1, nullptr, 0, nullptr, &bLossy);
        std::wstring sUse = sPath;
        if (n <= 0 || bLossy)
        {
            wchar_t szShort[MAX_PATH] = {};
            if (GetShortPathNameW(sPath.c_str(), szShort, MAX_PATH))
                sUse = szShort;
        }
        const int m = WideCharToMultiByte(CP_ACP, 0, sUse.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string s(static_cast<size_t>(m > 0 ? m : 1), '\0');
        WideCharToMultiByte(CP_ACP, 0, sUse.c_str(), -1, &s[0], m, nullptr, nullptr);
        s.resize(s.size() - 1);
        return s;
    }

    //Deletes a folder and everything under it. A link inside is removed, never followed.
    bool RemoveTree(const std::wstring& sRoot)
    {
        WIN32_FIND_DATAW Fd;
        const HANDLE h = FindFirstFileW((sRoot + L"\\*").c_str(), &Fd);
        if (h != INVALID_HANDLE_VALUE)
        {
            do
            {
                const std::wstring sName = Fd.cFileName;
                if (sName == L"." || sName == L"..")
                    continue;
                const std::wstring sPath = sRoot + L"\\" + sName;
                const bool bDir = (Fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
                if (bDir && !(Fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
                {
                    RemoveTree(sPath);
                }
                else if (bDir)
                {
                    RemoveDirectoryW(sPath.c_str());
                }
                else
                {
                    SetFileAttributesW(sPath.c_str(), FILE_ATTRIBUTE_NORMAL);
                    DeleteFileW(sPath.c_str());
                }
            } while (FindNextFileW(h, &Fd));
            FindClose(h);
        }
        return RemoveDirectoryW(sRoot.c_str()) != FALSE;
    }

    bool HexToBytes(const std::string& sHex, std::string& sOut)
    {
        if (sHex.size() % 2)
            return false;
        sOut.clear();
        for (size_t i = 0; i < sHex.size(); i += 2)
        {
            char* pEnd = nullptr;
            const std::string sByte = sHex.substr(i, 2);
            const long l = std::strtol(sByte.c_str(), &pEnd, 16);
            if (*pEnd)
                return false;
            sOut += static_cast<char>(l);
        }
        return true;
    }
}

namespace SetupEngine
{
    void CReport::Line(const std::wstring& sLine)
    {
        std::wstring s = sLine;
        wchar_t szProfile[MAX_PATH] = {}, szShort[MAX_PATH] = {};
        if (GetEnvironmentVariableW(L"USERPROFILE", szProfile, MAX_PATH))
        {
            //Both spellings: the work folder can sit under the profile's 8.3 short form, such as PLAYER~1.
            std::vector<std::wstring> Forms = {LowerW(szProfile)};
            if (GetShortPathNameW(szProfile, szShort, MAX_PATH) && LowerW(szShort) != Forms[0])
                Forms.push_back(LowerW(szShort));
            for (const std::wstring& sProfile : Forms)
            {
                for (size_t At = LowerW(s).find(sProfile); !sProfile.empty() && At != std::wstring::npos;
                     At = LowerW(s).find(sProfile, At + 13))
                    s.replace(At, sProfile.size(), L"%USERPROFILE%");
            }
        }
        m_sText += s + L"\r\n";
    }

    bool CReport::Save(const std::wstring& sPath) const
    {
        return WriteAll(sPath, WideToUtf8(m_sText));
    }

    std::wstring Utf8ToWide(const std::string& s)
    {
        if (s.empty())
            return std::wstring();
        const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        std::wstring w(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
        return w;
    }

    std::string WideToUtf8(const std::wstring& w)
    {
        if (w.empty())
            return std::string();
        const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
        std::string s(static_cast<size_t>(n), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
        return s;
    }

    bool ReadAll(const std::wstring& sPath, std::string& sOut)
    {
        sOut.clear();
        const HANDLE h = CreateFileW(sPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                     FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        LARGE_INTEGER Size = {};
        bool bOk = GetFileSizeEx(h, &Size) && Size.QuadPart < (1ll << 31);
        if (bOk)
        {
            sOut.resize(static_cast<size_t>(Size.QuadPart));
            DWORD dwRead = 0;
            bOk = Size.QuadPart == 0 || (ReadFile(h, &sOut[0], static_cast<DWORD>(Size.QuadPart), &dwRead, nullptr) &&
                                         dwRead == static_cast<DWORD>(Size.QuadPart));
        }
        CloseHandle(h);
        return bOk;
    }

    bool WriteAll(const std::wstring& sPath, const std::string& sData)
    {
        const HANDLE h = CreateFileW(sPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        DWORD dwWritten = 0;
        const bool bOk = sData.empty() ||
                         (WriteFile(h, sData.data(), static_cast<DWORD>(sData.size()), &dwWritten, nullptr) &&
                          dwWritten == sData.size());
        return CloseHandle(h) && bOk;
    }

    bool FileExists(const std::wstring& sPath)
    {
        const DWORD dw = GetFileAttributesW(sPath.c_str());
        return dw != INVALID_FILE_ATTRIBUTES && !(dw & FILE_ATTRIBUTE_DIRECTORY);
    }

    bool DirExists(const std::wstring& sPath)
    {
        const DWORD dw = GetFileAttributesW(sPath.c_str());
        return dw != INVALID_FILE_ATTRIBUTES && (dw & FILE_ATTRIBUTE_DIRECTORY);
    }

    bool MakeDirs(const std::wstring& sPath)
    {
        if (sPath.empty() || DirExists(sPath))
            return true;
        const size_t Slash = sPath.find_last_of(L'\\');
        if (Slash != std::wstring::npos && Slash > 2 && !MakeDirs(sPath.substr(0, Slash)))
            return false;
        return CreateDirectoryW(sPath.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
    }

    std::vector<std::wstring> ListFiles(const std::wstring& sDir, const wchar_t* pszPattern)
    {
        std::vector<std::wstring> Names;
        WIN32_FIND_DATAW Fd;
        const HANDLE h = FindFirstFileW((sDir + L"\\" + pszPattern).c_str(), &Fd);
        if (h == INVALID_HANDLE_VALUE)
            return Names;
        do
        {
            if (!(Fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                Names.push_back(Fd.cFileName);
        } while (FindNextFileW(h, &Fd));
        FindClose(h);
        std::sort(Names.begin(), Names.end());
        return Names;
    }

    bool DeleteWorkTree(const std::wstring& sRoot)
    {
        const size_t Slash = sRoot.find_last_of(L'\\');
        if (Slash == std::wstring::npos || !StartsWithI(sRoot.substr(Slash + 1), L"DXGO-"))
            return false;
        return RemoveTree(sRoot);
    }

    uint64_t FileSize(const std::wstring& sPath)
    {
        WIN32_FILE_ATTRIBUTE_DATA Data;
        if (!GetFileAttributesExW(sPath.c_str(), GetFileExInfoStandard, &Data))
            return 0;
        return (static_cast<uint64_t>(Data.nFileSizeHigh) << 32) | Data.nFileSizeLow;
    }

    std::string Sha256Hex(const std::string& sData)
    {
        unsigned char Digest[32] = {};
        if (!BCRYPT_SUCCESS(BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0,
                                       reinterpret_cast<PUCHAR>(const_cast<char*>(sData.data())),
                                       static_cast<ULONG>(sData.size()), Digest, sizeof(Digest))))
            return std::string();
        static const char kHex[] = "0123456789ABCDEF";
        std::string sHex;
        for (const unsigned char b : Digest)
        {
            sHex += kHex[b >> 4];
            sHex += kHex[b & 15];
        }
        return sHex;
    }

    bool Sha256File(const std::wstring& sPath, std::string& sHex)
    {
        std::string sData;
        if (!ReadAll(sPath, sData))
            return false;
        sHex = Sha256Hex(sData);
        return !sHex.empty();
    }

    RunResult Run(const std::wstring& sExe, const std::wstring& sArgs, const std::wstring& sCwd, const std::string& sStdin,
                  DWORD dwTimeoutMs)
    {
        RunResult R;
        SECURITY_ATTRIBUTES Sa = {sizeof(Sa), nullptr, TRUE};
        HANDLE hInRead = nullptr, hInWrite = nullptr;
        if (!CreatePipe(&hInRead, &hInWrite, &Sa, 0))
            return R;
        SetHandleInformation(hInWrite, HANDLE_FLAG_INHERIT, 0);
        //Output goes to a file, not a pipe, so a chatty child can never block on a full pipe.
        wchar_t szTempDir[MAX_PATH] = {}, szOutFile[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, szTempDir);
        GetTempFileNameW(szTempDir, L"dxg", 0, szOutFile);
        const HANDLE hOut = CreateFileW(szOutFile, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &Sa,
                                        CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        STARTUPINFOW Si = {};
        Si.cb = sizeof(Si);
        Si.dwFlags = STARTF_USESTDHANDLES;
        Si.hStdInput = hInRead;
        Si.hStdOutput = hOut;
        Si.hStdError = hOut;
        std::wstring sCmd = L"\"" + sExe + L"\" " + sArgs;
        std::vector<wchar_t> Cmd(sCmd.begin(), sCmd.end());
        Cmd.push_back(L'\0');
        PROCESS_INFORMATION Pi = {};
        R.bStarted = hOut != INVALID_HANDLE_VALUE &&
                     CreateProcessW(sExe.c_str(), Cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, sCwd.c_str(),
                                    &Si, &Pi) != FALSE;
        CloseHandle(hInRead);
        if (hOut != INVALID_HANDLE_VALUE)
            CloseHandle(hOut);
        if (R.bStarted)
        {
            DWORD dwWritten = 0;
            if (!sStdin.empty())
                WriteFile(hInWrite, sStdin.data(), static_cast<DWORD>(sStdin.size()), &dwWritten, nullptr);
        }
        CloseHandle(hInWrite);
        if (R.bStarted)
        {
            if (WaitForSingleObject(Pi.hProcess, dwTimeoutMs) == WAIT_TIMEOUT)
            {
                R.bTimedOut = true;
                TerminateProcess(Pi.hProcess, 1);
                WaitForSingleObject(Pi.hProcess, 5000);
            }
            GetExitCodeProcess(Pi.hProcess, &R.dwExit);
            CloseHandle(Pi.hThread);
            CloseHandle(Pi.hProcess);
        }
        ReadAll(szOutFile, R.sOutput);
        DeleteFileW(szOutFile);
        return R;
    }

    std::string Payload::Bytes(const std::string& sName) const
    {
        const PayloadArchive::File* pFile = PayloadArchive::Find(A, sName);
        return pFile ? Bytes(*pFile) : std::string();
    }

    bool LoadPayload(const std::wstring& sFile, Payload& Out, std::wstring& sError)
    {
        if (!sFile.empty())
        {
            if (!ReadAll(sFile, Out.sData))
            {
                sError = L"can't read " + sFile;
                return false;
            }
        }
        else
        {
            const HRSRC hRes = FindResourceW(nullptr, MAKEINTRESOURCEW(1), RT_RCDATA);
            const HGLOBAL hData = hRes ? LoadResource(nullptr, hRes) : nullptr;
            const void* pData = hData ? LockResource(hData) : nullptr;
            const DWORD dwSize = hRes ? SizeofResource(nullptr, hRes) : 0;
            if (!pData || dwSize == 0)
            {
                sError = L"this copy of Setup carries no payload";
                return false;
            }
            Out.sData.assign(static_cast<const char*>(pData), dwSize);
        }
        std::string sParseError;
        if (!PayloadArchive::Parse(Out.sData, Out.A, sParseError))
        {
            sError = L"the payload is damaged: " + Utf8ToWide(sParseError);
            return false;
        }
        return true;
    }

    TranscendedSource FindTranscendedSource(const std::wstring& sGame, const std::string& sTestedHash)
    {
        TranscendedSource S;
        const std::wstring sDir = sGame + L"\\Optional Files\\Transcended";
        const std::wstring sLive = sDir + L"\\DeusEx.u";
        std::string sHash;
        if (FileExists(sLive) && Sha256File(sLive, sHash) && sHash == sTestedHash)
        {
            S.sPath = sLive;
            S.bTested = true;
            return S;
        }
        //A copy kept beside it, such as the backup a hand install leaves, is as good.
        for (const std::wstring& sName : ListFiles(sDir, L"DeusEx.u*"))
        {
            const std::wstring sPath = sDir + L"\\" + sName;
            if (LowerW(sName) != L"deusex.u" && Sha256File(sPath, sHash) && sHash == sTestedHash)
            {
                S.sPath = sPath;
                S.bTested = true;
                return S;
            }
        }
        if (!FileExists(sLive))
            return S;
        S.sPath = sLive;
        std::string sData;
        if (ReadAll(sLive, sData))
        {
            const UnrealPackage::Package Pkg = UnrealPackage::Parse(sData);
            S.bIsOverhaul = Pkg.bOk && std::find(Pkg.Names.begin(), Pkg.Names.end(), "PadHaptics") != Pkg.Names.end();
        }
        return S;
    }

    BuildResult BuildDeusEx(const Payload& P, const std::wstring& sGame, const TranscendedSource& Source, CReport& Report,
                            const Progress& OnProgress, const std::atomic<bool>* pCancel)
    {
        BuildResult R;
        //A content problem means the patches don't fit, unless this is the tested Transcended.
        const BuildOutcome eContentFailure = Source.bTested ? BuildOutcome::Failed : BuildOutcome::PatchesDontFit;
        auto Step = [&](int iPercent, const wchar_t* pszStep)
        {
            Report.Line(std::wstring(L"build: ") + pszStep);
            if (OnProgress)
                OnProgress(iPercent, pszStep);
        };
        auto Cancelled = [&]() { return pCancel && pCancel->load(); };
        auto Fail = [&](BuildOutcome e, const std::wstring& sWhy) -> BuildResult&
        {
            Report.Line(L"build: stopped: " + sWhy);
            R.eOutcome = e;
            return R;
        };
        if (Source.sPath.empty())
            return Fail(BuildOutcome::Failed, L"no Transcended DeusEx.u to build from");
        Report.Line(L"build: from " + Source.sPath + (Source.bTested ? L" (the tested version)" : L" (not the tested version)"));

        const std::wstring sGameSystem = sGame + L"\\System";
        const std::wstring sTr = sGame + L"\\Optional Files\\Transcended";
        const std::wstring sWork = NewWorkFolder(Report);
        if (sWork.empty())
            return Fail(BuildOutcome::Failed, L"no work folder");
        struct CCleanup
        {
            std::wstring s;
            ~CCleanup() { SetupEngine::DeleteWorkTree(s); }
        } Cleanup{sWork};
        Report.Line(L"build: work folder " + sWork);
        const std::wstring sSystem = sWork + L"\\System", sDeps = sWork + L"\\deps", sExport = sWork + L"\\export";
        const std::wstring sClasses = sWork + L"\\DeusEx\\Classes";
        for (const std::wstring& s : {sSystem, sDeps, sExport, sWork + L"\\Sounds", sClasses})
        {
            if (!MakeDirs(s))
                return Fail(BuildOutcome::Failed, L"can't create " + s);
        }

        Step(5, L"Reading your game's scripts");
        for (const std::wstring& sName : ListFiles(sGameSystem))
        {
            const std::wstring sLower = LowerW(sName);
            if (EndsWithI(sName, L".log") || sLower.find(L".bak") != std::wstring::npos || sLower == L"deusex.u" ||
                sLower == L"dxcontroller.u")
                continue;
            if (!CopyFileW((sGameSystem + L"\\" + sName).c_str(), (sSystem + L"\\" + sName).c_str(), FALSE))
                return Fail(BuildOutcome::Failed, L"can't copy System\\" + sName + L" (Windows code " + std::to_wstring(GetLastError()) + L")");
            if (Cancelled())
                return Fail(BuildOutcome::Cancelled, L"cancelled");
        }
        if (!CopyFileW((sTr + L"\\RF.u").c_str(), (sSystem + L"\\RF.u").c_str(), FALSE))
            return Fail(BuildOutcome::Failed, L"can't copy Transcended's RF.u");
        //Transcended's other packages go on Paths; its DeusEx.u must not, or UCC would load it instead of rebuilding.
        for (const std::wstring& sName : ListFiles(sTr))
        {
            const bool bPackage = EndsWithI(sName, L".u") || EndsWithI(sName, L".utx") || EndsWithI(sName, L".uax") ||
                                  EndsWithI(sName, L".umx");
            if (!bPackage || LowerW(sName) == L"deusex.u" || LowerW(sName) == L"rf.u")
                continue;
            if (FileExists(sSystem + L"\\" + sName))
                return Fail(BuildOutcome::Failed, sName + L" is in both System and Transcended's folder");
            if (!CopyFileW((sTr + L"\\" + sName).c_str(), (sDeps + L"\\" + sName).c_str(), FALSE))
                return Fail(BuildOutcome::Failed, L"can't copy Transcended's " + sName);
        }
        //Transcended's DeusEx.u loads "../Sounds/TranscendedSounds.uax" relative to System.
        if (!CopyFileW((sTr + L"\\TranscendedSounds.uax").c_str(), (sWork + L"\\Sounds\\TranscendedSounds.uax").c_str(), FALSE))
            return Fail(BuildOutcome::Failed, L"can't copy TranscendedSounds.uax");

        std::string sIni;
        if (!ReadAll(sSystem + L"\\DeusEx.ini", sIni))
            return Fail(BuildOutcome::Failed, L"System\\DeusEx.ini is missing");
        const std::string sGameIni = IniPath(sGame);
        const IniEdit::Result Ini = IniEdit::ForBuild(sIni, {"..\\System\\*.u", "..\\deps\\*.u", "..\\deps\\*.utx",
                                                             "..\\deps\\*.uax", "..\\deps\\*.umx",
                                                             sGameIni + "\\Languages\\GOTYE\\System\\*.u",
                                                             sGameIni + "\\Textures\\*.utx", sGameIni + "\\Sounds\\*.uax",
                                                             sGameIni + "\\Music\\*.umx"});
        if (!Ini.bOk || !WriteAll(sSystem + L"\\DeusEx.ini", Ini.sText))
            return Fail(BuildOutcome::Failed, L"can't prepare DeusEx.ini: " + Utf8ToWide(Ini.sError));

        const std::wstring sUcc = sSystem + L"\\UCC.exe";
        if (!CopyFileW(Source.sPath.c_str(), (sSystem + L"\\DeusEx.u").c_str(), FALSE))
            return Fail(BuildOutcome::Failed, L"can't copy Transcended's DeusEx.u");
        const RunResult Export = Run(sUcc, L"HTK.FullBatchExport DeusEx.u ..\\export\\DeusEx", sSystem, "", kUccTimeoutMs);
        DeleteFileW((sSystem + L"\\DeusEx.u").c_str());
        const std::wstring sExportClasses = sExport + L"\\DeusEx\\Classes";
        const std::vector<std::wstring> Exported = ListFiles(sExportClasses, L"*.uc");
        Report.Line(L"build: export exit " + std::to_wstring(Export.dwExit) + L", " + std::to_wstring(Exported.size()) + L" classes");
        if (!Export.bStarted || Export.bTimedOut || Exported.empty())
        {
            Report.Line(Latin1ToWide(LastLines(Export.sOutput, 30)));
            return Fail(BuildOutcome::Failed, L"the export produced no classes");
        }
        if (Cancelled())
            return Fail(BuildOutcome::Cancelled, L"cancelled");

        Step(30, L"Adding gamepad support");
        std::vector<std::string> ExportedNames;
        for (const std::wstring& sName : Exported)
        {
            ExportedNames.push_back(WideToUtf8(sName));
            std::string sText;
            if (!ReadAll(sExportClasses + L"\\" + sName, sText) || !WriteAll(sClasses + L"\\" + sName, UcSource::ToCrlf(sText)))
                return Fail(BuildOutcome::Failed, L"can't copy the exported " + sName);
        }
        std::vector<std::string> ObjLoadClasses;
        for (const std::string& sEntry : PayloadArchive::MetaAll(P.A, "obj_load"))
        {
            const size_t Space = sEntry.find(' ');
            const std::string sClass = sEntry.substr(0, Space), sPackage = Space == std::string::npos ? "" : sEntry.substr(Space + 1);
            ObjLoadClasses.push_back(sClass);
            const std::wstring sPath = sClasses + L"\\" + Utf8ToWide(sClass);
            std::string sText;
            if (!ReadAll(sPath, sText))
            {
                Report.Line(L"build: no " + Utf8ToWide(sClass) + L" in this Transcended, so no load is added to it");
                continue;
            }
            const UcSource::Result Loaded = UcSource::AddObjLoad(sText, sPackage);
            if (!Loaded.bOk || !WriteAll(sPath, Loaded.sText))
                return Fail(eContentFailure, Utf8ToWide(sClass) + L": " + Utf8ToWide(Loaded.sError));
        }
        size_t Patched = 0;
        for (const PayloadArchive::File& F : PayloadArchive::FilesIn(P.A, "patches"))
        {
            const std::string sFile = F.sName.substr(8);
            const std::string sTarget = UcSource::PatchTarget(ExportedNames, sFile);
            if (sTarget.empty())
                return Fail(eContentFailure, L"this Transcended has no class for " + Utf8ToWide(sFile));
            for (const std::string& sLoad : ObjLoadClasses)
            {
                if (LowerW(Utf8ToWide(sLoad)) == LowerW(Utf8ToWide(sTarget)))
                    return Fail(BuildOutcome::Failed, L"a patch for " + Utf8ToWide(sTarget) + L" would drop its added load");
            }
            std::string sBase;
            if (!ReadAll(sExportClasses + L"\\" + Utf8ToWide(sTarget), sBase))
                return Fail(BuildOutcome::Failed, L"can't read the exported " + Utf8ToWide(sTarget));
            const UcSource::Result Applied = UcSource::ApplyPatch(sTarget, UcSource::NormalizeLf(sBase), P.Bytes(F));
            if (!Applied.bOk)
                return Fail(eContentFailure, Utf8ToWide(Applied.sError));
            if (!WriteAll(sClasses + L"\\" + Utf8ToWide(sTarget), UcSource::ToCrlf(Applied.sText)))
                return Fail(BuildOutcome::Failed, L"can't write " + Utf8ToWide(sTarget));
            ++Patched;
        }
        size_t Added = 0;
        for (const PayloadArchive::File& F : PayloadArchive::FilesIn(P.A, "classes"))
        {
            const std::string sName = F.sName.substr(8);
            for (const std::string& sExported : ExportedNames)
            {
                if (LowerW(Utf8ToWide(sExported)) == LowerW(Utf8ToWide(sName)))
                    return Fail(eContentFailure, L"this Transcended already has a class named " + Utf8ToWide(sName));
            }
            if (!WriteAll(sClasses + L"\\" + Utf8ToWide(sName), UcSource::ToCrlf(P.Bytes(F))))
                return Fail(BuildOutcome::Failed, L"can't write " + Utf8ToWide(sName));
            ++Added;
        }
        Report.Line(L"build: patched " + std::to_wstring(Patched) + L" classes, added " + std::to_wstring(Added));
        if (!CopyFileW((sGameSystem + L"\\1112fm DeusEx\\IpDrv.u").c_str(), (sSystem + L"\\IpDrv.u").c_str(), FALSE))
            return Fail(BuildOutcome::Failed, L"the stock IpDrv.u the Community Update keeps is missing");
        if (Cancelled())
            return Fail(BuildOutcome::Cancelled, L"cancelled");

        Step(40, L"Building, about half a minute");
        const std::wstring sBuilt = sSystem + L"\\DeusEx.u";
        const std::vector<std::string> ExpectedMisses = {"'DeusEx.u'", "'..\\SystemConform\\DeusEx.u'"};
        for (int iPass = 1; iPass <= 5 && !FileExists(sBuilt); ++iPass)
        {
            DeleteFileW((sSystem + L"\\UCC.log").c_str());
            std::string sAnswers;
            for (int i = 0; i < 20; ++i)
                sAnswers += "n\r\n";
            const RunResult Make = Run(sUcc, L"make", sSystem, sAnswers, kUccTimeoutMs);
            std::string sLog;
            ReadAll(sSystem + L"\\UCC.log", sLog);
            const std::string sAll = Make.sOutput + "\n" + sLog;
            std::vector<std::string> Problems;
            size_t Start = 0;
            while (Start < sAll.size())
            {
                size_t End = sAll.find('\n', Start);
                if (End == std::string::npos)
                    End = sAll.size();
                std::string sLine = sAll.substr(Start, End - Start);
                if (!sLine.empty() && sLine.back() == '\r')
                    sLine.pop_back();
                if (IsProblemLine(sLine, ExpectedMisses))
                    Problems.push_back(sLine);
                Start = End + 1;
            }
            const bool bClean = sAll.find("Success - 0 Errors, 0 Warnings") != std::string::npos && Problems.empty();
            Report.Line(L"build: make pass " + std::to_wstring(iPass) + L": exit " + std::to_wstring(Make.dwExit) +
                        (bClean ? L", clean" : L", not clean") + (FileExists(sBuilt) ? L", built" : L", nothing built"));
            for (size_t i = 0; i < Problems.size() && i < 20; ++i)
                Report.Line(L"    " + Latin1ToWide(Problems[i]));
            if (!Make.bStarted || Make.bTimedOut)
                return Fail(BuildOutcome::Failed, Make.bTimedOut ? L"the compiler took too long" : L"the compiler didn't start");
            if (!bClean)
            {
                Report.Line(Latin1ToWide(LastLines(sAll, 30)));
                return Fail(eContentFailure, L"the compile reported problems");
            }
            if (Cancelled())
                return Fail(BuildOutcome::Cancelled, L"cancelled");
        }
        Step(85, L"Checking the result");
        std::string sPackage;
        if (!ReadAll(sBuilt, sPackage))
            return Fail(eContentFailure, L"the compile built nothing");
        const UnrealPackage::Package Pkg = UnrealPackage::Parse(sPackage);
        const size_t Expected = Exported.size() + Added;
        const size_t Classes = Pkg.bOk ? UnrealPackage::CountClasses(Pkg) : 0;
        Report.Line(L"build: " + std::to_wstring(Classes) + L" classes, expected " + std::to_wstring(Expected));
        if (Classes != Expected)
            return Fail(eContentFailure, L"the class count is wrong");
        std::string sGuid;
        if (!HexToBytes(PayloadArchive::Meta(P.A, "deusex_guid"), sGuid) || !UnrealPackage::StampGuid(sPackage, sGuid))
            return Fail(BuildOutcome::Failed, L"can't stamp the release's package GUID");
        const std::string sHash = Sha256Hex(sPackage);
        R.bMatchesRelease = sHash == PayloadArchive::Meta(P.A, "deusex_sha256");
        Report.Line(L"build: SHA-256 " + Utf8ToWide(sHash) + (R.bMatchesRelease ? L", matches the release" : L", differs from the release"));
        R.sPackage = sPackage;
        R.eOutcome = BuildOutcome::Built;
        return R;
    }
}
