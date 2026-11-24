#include "SetupInstall.h"

#include "FileSwap.h"
#include "IniEdit.h"
#include "InstallManifest.h"
#include "UnrealPackage.h"

#pragma warning(push, 0)
#include <objbase.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#pragma warning(pop)

#include <algorithm>
#include <cwctype>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

using SetupEngine::CReport;
using SetupEngine::FileExists;
using SetupEngine::Utf8ToWide;
using SetupEngine::WideToUtf8;

namespace
{
    const wchar_t* const kszSetupFolder = L"Gamepad Overhaul";
    const wchar_t* const kszPackageFolder = L"Optional Files\\Gamepad Overhaul";
    const wchar_t* const kszManifest = L"Gamepad Overhaul\\install-manifest.txt";
    const wchar_t* const kszUninstallKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\DeusExGamepadOverhaul";
    const char* const kszOurPackagePath = "..\\Optional Files\\Gamepad Overhaul\\*.u";
    const char* const kszSteamAppId = "6910";
    //What the game folder gains beyond the work folder, rounded up: the two packages, the launcher, pad sounds, backups.
    const uint64_t kGameFolderNeedMb = 80;

    std::wstring LowerW(std::wstring s)
    {
        for (wchar_t& c : s)
            c = static_cast<wchar_t>(std::towlower(c));
        return s;
    }

    bool StartsWithI(const std::wstring& s, const std::wstring& sPrefix)
    {
        return s.size() >= sPrefix.size() && LowerW(s.substr(0, sPrefix.size())) == LowerW(sPrefix);
    }

    std::wstring KnownFolder(REFKNOWNFOLDERID Id)
    {
        PWSTR psz = nullptr;
        std::wstring s;
        if (SUCCEEDED(SHGetKnownFolderPath(Id, 0, nullptr, &psz)))
            s = psz;
        CoTaskMemFree(psz);
        return s;
    }

    std::wstring RegString(HKEY hRoot, const wchar_t* pszKey, const wchar_t* pszValue, REGSAM View)
    {
        wchar_t sz[MAX_PATH * 2] = {};
        DWORD dwSize = sizeof(sz);
        if (RegGetValueW(hRoot, pszKey, pszValue, RRF_RT_REG_SZ | (View == KEY_WOW64_32KEY ? RRF_SUBKEY_WOW6432KEY : 0), nullptr,
                         sz, &dwSize) != ERROR_SUCCESS)
            return std::wstring();
        return sz;
    }

    bool RegDword(HKEY hRoot, const wchar_t* pszKey, const wchar_t* pszValue, DWORD& dwOut)
    {
        DWORD dwSize = sizeof(dwOut);
        return RegGetValueW(hRoot, pszKey, pszValue, RRF_RT_REG_DWORD | RRF_SUBKEY_WOW6432KEY, nullptr, &dwOut, &dwSize) ==
               ERROR_SUCCESS;
    }

    std::wstring OwnPath()
    {
        wchar_t sz[MAX_PATH * 2] = {};
        GetModuleFileNameW(nullptr, sz, MAX_PATH * 2);
        return sz;
    }

    std::wstring Parent(const std::wstring& s)
    {
        const size_t Slash = s.find_last_of(L'\\');
        return Slash == std::wstring::npos ? std::wstring() : s.substr(0, Slash);
    }

    std::wstring FileName(const std::wstring& s)
    {
        const size_t Slash = s.find_last_of(L'\\');
        return Slash == std::wstring::npos ? s : s.substr(Slash + 1);
    }

    //A file's version as four 16-bit parts packed high to low; 0 when it has none.
    uint64_t FileVersion(const std::wstring& sPath)
    {
        DWORD dwHandle = 0;
        const DWORD dwSize = GetFileVersionInfoSizeW(sPath.c_str(), &dwHandle);
        if (!dwSize)
            return 0;
        std::vector<char> Buf(dwSize);
        VS_FIXEDFILEINFO* pInfo = nullptr;
        UINT uLen = 0;
        if (!GetFileVersionInfoW(sPath.c_str(), 0, dwSize, Buf.data()) ||
            !VerQueryValueW(Buf.data(), L"\\", reinterpret_cast<void**>(&pInfo), &uLen) || !pInfo)
            return 0;
        return (static_cast<uint64_t>(pInfo->dwFileVersionMS) << 32) | pInfo->dwFileVersionLS;
    }

    uint64_t VersionFromText(const std::string& s)
    {
        uint64_t Parts[4] = {};
        size_t i = 0;
        for (size_t Start = 0; i < 4 && Start <= s.size(); ++i)
        {
            const size_t Dot = s.find('.', Start);
            Parts[i] = static_cast<uint64_t>(std::strtoul(s.substr(Start, Dot - Start).c_str(), nullptr, 10)) & 0xFFFF;
            if (Dot == std::string::npos)
                break;
            Start = Dot + 1;
        }
        return (Parts[0] << 48) | (Parts[1] << 32) | (Parts[2] << 16) | Parts[3];
    }

    bool VcRuntimeOk(const std::string& sMin, const std::wstring& sGameSystem)
    {
        const uint64_t Min = VersionFromText(sMin);
        DWORD dwInstalled = 0, dwMajor = 0, dwMinor = 0;
        const wchar_t* const pszKey = L"SOFTWARE\\Microsoft\\VisualStudio\\14.0\\VC\\Runtimes\\x86";
        if (RegDword(HKEY_LOCAL_MACHINE, pszKey, L"Installed", dwInstalled) && dwInstalled &&
            RegDword(HKEY_LOCAL_MACHINE, pszKey, L"Major", dwMajor) && RegDword(HKEY_LOCAL_MACHINE, pszKey, L"Minor", dwMinor) &&
            ((static_cast<uint64_t>(dwMajor) << 48) | (static_cast<uint64_t>(dwMinor) << 32)) >= Min)
            return true;
        //A 32-bit program's System32 is the 32-bit system folder; a copy beside the game's exe counts too.
        wchar_t szSys[MAX_PATH] = {};
        GetSystemDirectoryW(szSys, MAX_PATH);
        for (const std::wstring& sDir : {std::wstring(szSys), sGameSystem})
        {
            if (FileVersion(sDir + L"\\msvcp140.dll") >= Min && FileVersion(sDir + L"\\vcruntime140.dll") >= Min)
                return true;
        }
        return false;
    }

    bool AnyProcessIn(const std::wstring& sFolder)
    {
        const HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (hSnap == INVALID_HANDLE_VALUE)
            return false;
        PROCESSENTRY32W Pe = {};
        Pe.dwSize = sizeof(Pe);
        bool bFound = false;
        for (BOOL b = Process32FirstW(hSnap, &Pe); b && !bFound; b = Process32NextW(hSnap, &Pe))
        {
            if (Pe.th32ProcessID == GetCurrentProcessId())
                continue;
            const HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, Pe.th32ProcessID);
            if (!hProc)
                continue;
            wchar_t sz[MAX_PATH * 2] = {};
            DWORD dwLen = MAX_PATH * 2;
            if (QueryFullProcessImageNameW(hProc, 0, sz, &dwLen) && StartsWithI(sz, sFolder + L"\\"))
                bFound = true;
            CloseHandle(hProc);
        }
        CloseHandle(hSnap);
        return bFound;
    }

    bool CanWriteIn(const std::wstring& sFolder)
    {
        const HANDLE h = CreateFileW((sFolder + L"\\dxgo-write-check.tmp").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h == INVALID_HANDLE_VALUE)
            return false;
        CloseHandle(h);
        return true;
    }

    uint64_t FreeMbOn(const std::wstring& sPath)
    {
        ULARGE_INTEGER Free = {};
        return GetDiskFreeSpaceExW(sPath.c_str(), &Free, nullptr, nullptr) ? Free.QuadPart / (1024 * 1024) : 0;
    }

    std::wstring DriveOf(const std::wstring& sPath)
    {
        wchar_t sz[MAX_PATH] = {};
        return GetVolumePathNameW(sPath.c_str(), sz, MAX_PATH) ? std::wstring(sz) : sPath.substr(0, 3);
    }

    std::wstring ShortcutPath(REFKNOWNFOLDERID Folder, const std::wstring& sName)
    {
        const std::wstring sDir = KnownFolder(Folder);
        return sDir.empty() ? std::wstring() : sDir + L"\\" + sName + L".lnk";
    }

    bool MakeShortcut(const std::wstring& sLink, const std::wstring& sTarget)
    {
        IShellLinkW* pLink = nullptr;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pLink))))
            return false;
        pLink->SetPath(sTarget.c_str());
        pLink->SetWorkingDirectory(Parent(sTarget).c_str());
        pLink->SetIconLocation(sTarget.c_str(), 0);
        pLink->SetDescription(L"Deus Ex with the Gamepad Overhaul");
        IPersistFile* pFile = nullptr;
        bool bOk = SUCCEEDED(pLink->QueryInterface(IID_PPV_ARGS(&pFile)));
        if (bOk)
        {
            bOk = SUCCEEDED(pFile->Save(sLink.c_str(), TRUE));
            pFile->Release();
        }
        pLink->Release();
        return bOk;
    }

    //Removes a shortcut only when it points at the launcher this install made.
    void RemoveShortcutTo(const std::wstring& sLink, const std::wstring& sTarget, CReport& Report)
    {
        if (sLink.empty() || !FileExists(sLink))
            return;
        IShellLinkW* pLink = nullptr;
        if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pLink))))
            return;
        IPersistFile* pFile = nullptr;
        wchar_t szPath[MAX_PATH * 2] = {};
        if (SUCCEEDED(pLink->QueryInterface(IID_PPV_ARGS(&pFile))))
        {
            if (SUCCEEDED(pFile->Load(sLink.c_str(), STGM_READ)) &&
                SUCCEEDED(pLink->GetPath(szPath, MAX_PATH * 2, nullptr, SLGP_RAWPATH)) && LowerW(szPath) == LowerW(sTarget))
            {
                DeleteFileW(sLink.c_str());
                Report.Line(L"removed shortcut " + sLink);
            }
            pFile->Release();
        }
        pLink->Release();
    }

    struct CItem
    {
        std::wstring sRel;
        std::string sData;
        bool bSdl3 = false;
    };

    //The player's own Community Update settings first, so their renderer and resolution carry over;
    //skipped when they name a renderer this game doesn't have, as an ini from another install can.
    std::wstring SeedIniSource(const std::wstring& sGameSystem, CReport& Report)
    {
        const std::wstring sDocs = KnownFolder(FOLDERID_Documents);
        for (const std::wstring& s : {sDocs.empty() ? std::wstring() : sDocs + L"\\Deus Ex\\System\\Deus Ex Community Update.ini",
                                      sGameSystem + L"\\Deus Ex Community Update.ini", sGameSystem + L"\\DeusEx.ini"})
        {
            std::string sText;
            if (s.empty() || !SetupEngine::ReadAll(s, sText))
                continue;
            const std::string sRenderer = IniEdit::RenderDevicePackage(sText);
            if (!sRenderer.empty() && !FileExists(sGameSystem + L"\\" + Utf8ToWide(sRenderer) + L".dll"))
            {
                Report.Line(L"install: not using " + s + L": its renderer " + Utf8ToWide(sRenderer) + L" isn't in this game");
                continue;
            }
            return s;
        }
        return std::wstring();
    }

    //The pad's speaker sounds, cut from the player's own DeusExSounds.u. Empty when the routed set isn't all there.
    std::vector<CItem> PadSounds(const SetupEngine::Payload& P, const std::wstring& sGameSystem, CReport& Report)
    {
        std::vector<CItem> Items;
        std::string sData;
        if (!SetupEngine::ReadAll(sGameSystem + L"\\DeusExSounds.u", sData))
        {
            Report.Line(L"pad sounds: can't read DeusExSounds.u");
            return Items;
        }
        const UnrealPackage::Package Pkg = UnrealPackage::Parse(sData);
        if (!Pkg.bOk)
        {
            Report.Line(L"pad sounds: DeusExSounds.u is unreadable: " + Utf8ToWide(Pkg.sError));
            return Items;
        }
        const std::vector<std::string> Patterns = PayloadArchive::MetaAll(P.A, "pad_sound");
        std::vector<std::string> Found;
        for (const UnrealPackage::Sound& S : UnrealPackage::Sounds(Pkg, sData))
        {
            const std::string sName = "DeusExSounds." + S.sPath;
            if (std::any_of(Patterns.begin(), Patterns.end(), [&sName](const std::string& p) { return UnrealPackage::GlobMatch(p, sName); }))
            {
                Items.push_back({L"System\\PadSounds\\" + Utf8ToWide(sName) + L".wav", sData.substr(S.Offset, S.Size), false});
                Found.push_back(sName);
            }
        }
        for (const std::string& sPattern : Patterns)
        {
            if (sPattern.find('*') == std::string::npos && std::find(Found.begin(), Found.end(), sPattern) == Found.end())
            {
                Report.Line(L"pad sounds: " + Utf8ToWide(sPattern) + L" is missing, so none are installed");
                return {};
            }
        }
        Report.Line(L"pad sounds: " + std::to_wstring(Items.size()));
        return Items;
    }

    InstallManifest::Manifest ReadManifest(const std::wstring& sGame, bool& bFound, const wchar_t* pszSuffix = L"")
    {
        InstallManifest::Manifest M;
        std::string sText, sError;
        bFound = SetupEngine::ReadAll(sGame + L"\\" + kszManifest + pszSuffix, sText) && InstallManifest::Read(sText, M, sError);
        return M;
    }

    const InstallManifest::Entry* FindEntry(const InstallManifest::Manifest& M, const std::string& sPath)
    {
        for (const InstallManifest::Entry& E : M.Entries)
        {
            if (LowerW(Utf8ToWide(E.sPath)) == LowerW(Utf8ToWide(sPath)))
                return &E;
        }
        return nullptr;
    }

    void RegisterUninstall(const std::wstring& sGame, const std::wstring& sLauncher, const std::string& sVersion, CReport& Report)
    {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, kszUninstallKey, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS)
        {
            Report.Line(L"can't add the Installed apps entry");
            return;
        }
        auto Str = [hKey](const wchar_t* pszName, const std::wstring& sValue)
        {
            RegSetValueExW(hKey, pszName, 0, REG_SZ, reinterpret_cast<const BYTE*>(sValue.c_str()),
                           static_cast<DWORD>((sValue.size() + 1) * sizeof(wchar_t)));
        };
        auto Dw = [hKey](const wchar_t* pszName, DWORD dw)
        {
            RegSetValueExW(hKey, pszName, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&dw), sizeof(dw));
        };
        const std::wstring sSetup = sGame + L"\\" + kszSetupFolder + L"\\Setup.exe";
        Str(L"DisplayName", L"Deus Ex Gamepad Overhaul");
        Str(L"DisplayVersion", Utf8ToWide(sVersion));
        Str(L"Publisher", L"Deus Ex Gamepad Overhaul");
        Str(L"DisplayIcon", sLauncher + L",0");
        Str(L"InstallLocation", sGame);
        Str(L"UninstallString", L"\"" + sSetup + L"\" /uninstall");
        Dw(L"NoModify", 1);
        Dw(L"NoRepair", 1);
        RegCloseKey(hKey);
    }

}

namespace SetupInstall
{
    std::wstring ReportPath()
    {
        const std::wstring sDir = KnownFolder(FOLDERID_LocalAppData);
        return sDir.empty() ? std::wstring() : sDir + L"\\DeusExGamepadOverhaul\\setup-report.txt";
    }

    GameLocator::Candidate Probe(const std::wstring& sFolder)
    {
        GameLocator::Candidate C;
        C.sPath = GameLocator::NormalizeFolder(sFolder);
        const std::wstring& s = C.sPath;
        C.bHasGame = FileExists(s + L"\\System\\DeusEx.exe");
        C.bHasCommunityUpdate = FileExists(s + L"\\System\\UCC.exe") && FileExists(s + L"\\System\\HTK.dll") &&
                                FileExists(s + L"\\System\\1112fm DeusEx\\IpDrv.u");
        C.bHasTranscended = FileExists(s + L"\\Optional Files\\Transcended\\RF.u") &&
                            FileExists(s + L"\\Optional Files\\Transcended\\TranscendedSounds.uax");
        C.bHasOverhaul = FileExists(s + L"\\" + kszManifest);
        return C;
    }

    std::vector<GameLocator::Candidate> FindGames()
    {
        std::vector<std::wstring> Folders;
        //Setup inside a game folder (its own installed copy, or dropped there by the player).
        for (const std::wstring& s : GameLocator::PickedCandidates(Parent(OwnPath())))
            Folders.push_back(s);
        //Steam: every library's install of app 6910.
        std::vector<std::wstring> SteamRoots = {RegString(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath", 0),
                                                RegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", KEY_WOW64_32KEY)};
        for (const std::wstring& sRoot : SteamRoots)
        {
            if (sRoot.empty())
                continue;
            std::vector<std::wstring> Libraries = {GameLocator::NormalizeFolder(sRoot)};
            std::string sVdf;
            if (SetupEngine::ReadAll(GameLocator::NormalizeFolder(sRoot) + L"\\steamapps\\libraryfolders.vdf", sVdf))
                for (const std::string& sLib : GameLocator::LibraryPaths(sVdf))
                    Libraries.push_back(GameLocator::NormalizeFolder(Utf8ToWide(sLib)));
            for (const std::wstring& sLib : Libraries)
            {
                std::string sAcf, sDir = "Deus Ex";
                if (SetupEngine::ReadAll(sLib + L"\\steamapps\\appmanifest_" + Utf8ToWide(kszSteamAppId) + L".acf", sAcf) &&
                    !GameLocator::AcfInstallDir(sAcf).empty())
                    sDir = GameLocator::AcfInstallDir(sAcf);
                Folders.push_back(sLib + L"\\steamapps\\common\\" + Utf8ToWide(sDir));
            }
        }
        //GOG: every game GOG lists; Probe keeps only the ones holding Deus Ex.
        HKEY hGog = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\GOG.com\\Games", 0, KEY_READ | KEY_WOW64_32KEY, &hGog) == ERROR_SUCCESS)
        {
            wchar_t szSub[256];
            for (DWORD i = 0;; ++i)
            {
                DWORD dwLen = 256;
                if (RegEnumKeyExW(hGog, i, szSub, &dwLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
                    break;
                const std::wstring sKey = std::wstring(L"SOFTWARE\\GOG.com\\Games\\") + szSub;
                const std::wstring sPath = RegString(HKEY_LOCAL_MACHINE, sKey.c_str(), L"path", KEY_WOW64_32KEY);
                if (!sPath.empty())
                    Folders.push_back(sPath);
            }
            RegCloseKey(hGog);
        }
        Folders.push_back(RegString(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Unreal Technology\\Installed Apps\\Deus Ex", L"Folder", KEY_WOW64_32KEY));
        Folders.push_back(L"C:\\GOG Games\\Deus Ex GOTY");
        Folders.push_back(L"C:\\Program Files (x86)\\GOG Galaxy\\Games\\Deus Ex GOTY");

        std::vector<GameLocator::Candidate> Found;
        for (const std::wstring& s : Folders)
        {
            if (!s.empty())
                Found.push_back(Probe(s));
        }
        return GameLocator::Rank(Found);
    }

    Check Gather(const SetupEngine::Payload& P, const std::wstring& sGame)
    {
        Check C;
        const GameLocator::Candidate G = Probe(sGame);
        SetupFindings::Facts& F = C.Facts;
        F.bGameFound = G.bHasGame;
        F.bHasCommunityUpdate = G.bHasCommunityUpdate;
        C.Source = SetupEngine::FindTranscendedSource(G.sPath, PayloadArchive::Meta(P.A, "transcended_sha256"));
        F.bHasTranscended = G.bHasTranscended && !C.Source.sPath.empty();
        F.bTranscendedOriginalFound = C.Source.bTested;
        F.bTranscendedIsOverhaul = C.Source.bIsOverhaul;
        //The packages the build reads besides Transcended's DeusEx.u: Revision Framework, OpenAugTree, and
        //the stock IpDrv.u the compile runs against, which build.py also requires by hash.
        std::vector<std::string> Pinned = PayloadArchive::MetaAll(P.A, "framework_sha256");
        const std::string sIpDrvHash = PayloadArchive::Meta(P.A, "stock_ipdrv_sha256");
        if (!sIpDrvHash.empty())
            Pinned.push_back("System\\1112fm DeusEx\\IpDrv.u " + sIpDrvHash);
        for (const std::string& sEntry : Pinned)
        {
            const size_t Space = sEntry.find_last_of(' ');
            std::string sHash;
            if (Space == std::string::npos ||
                !SetupEngine::Sha256File(G.sPath + L"\\" + Utf8ToWide(sEntry.substr(0, Space)), sHash) ||
                sHash != sEntry.substr(Space + 1))
                F.bFrameworkMatches = false;
        }
        const std::wstring sSystem = G.sPath + L"\\System";
        F.bGameRunning = F.bGameFound && AnyProcessIn(sSystem);
        F.bCanWrite = !F.bGameFound || (CanWriteIn(sSystem) && CanWriteIn(G.sPath + L"\\Optional Files") && CanWriteIn(G.sPath));
        F.bVcRuntimeOk = VcRuntimeOk(PayloadArchive::Meta(P.A, "vc_runtime_min"), sSystem);

        //The work folder takes a copy of System; the game folder takes the installed files.
        uint64_t WorkMb = 60;
        for (const std::wstring& sName : SetupEngine::ListFiles(sSystem))
            WorkMb += SetupEngine::FileSize(sSystem + L"\\" + sName) / (1024 * 1024);
        wchar_t szTemp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, szTemp);
        const std::wstring sGameDrive = DriveOf(G.sPath), sTempDrive = DriveOf(szTemp);
        const bool bSameDrive = LowerW(sGameDrive) == LowerW(sTempDrive);
        struct CNeed { std::wstring sDrive; uint64_t Mb; };
        std::vector<CNeed> Needs = {{sGameDrive, kGameFolderNeedMb + (bSameDrive ? WorkMb : 0)}};
        if (!bSameDrive)
            Needs.push_back({sTempDrive, WorkMb});
        F.NeededMb = Needs[0].Mb;
        F.FreeMb = F.bGameFound ? FreeMbOn(Needs[0].sDrive) : 0;
        C.Params.sDrive = Needs[0].sDrive;
        for (const CNeed& N : Needs)
        {
            const uint64_t Free = FreeMbOn(N.sDrive);
            if (Free < N.Mb)
            {
                F.NeededMb = N.Mb;
                F.FreeMb = Free;
                C.Params.sDrive = N.sDrive;
                break;
            }
        }
        if (!C.Params.sDrive.empty() && C.Params.sDrive.back() == L'\\')
            C.Params.sDrive.pop_back();
        C.Params.NeededMb = F.NeededMb;
        C.Params.FreeMb = F.FreeMb;
        C.Params.sGameFolder = G.sPath;
        C.Params.sLauncherPath = LauncherPath(G.sPath, P);
        return C;
    }

    std::string InstalledVersion(const std::wstring& sGame)
    {
        bool bFound = false;
        const InstallManifest::Manifest M = ReadManifest(sGame, bFound);
        return bFound ? (M.sVersion.empty() ? std::string("?") : M.sVersion) : std::string();
    }

    std::wstring LauncherPath(const std::wstring& sGame, const SetupEngine::Payload& P)
    {
        return sGame + L"\\System\\" + Utf8ToWide(PayloadArchive::Meta(P.A, "launcher_name")) + L".exe";
    }

    void RemoveAfterExit(const std::wstring& sSetupFolder)
    {
        if (sSetupFolder.empty())
            return;
        //A hidden cmd waits about three seconds, by which time Setup has exited, then deletes the copy and the folder if empty.
        wchar_t szTemp[MAX_PATH] = {}, szSys[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, szTemp);
        GetSystemDirectoryW(szSys, MAX_PATH);
        const std::wstring sCmdExe = std::wstring(szSys) + L"\\cmd.exe";
        const std::wstring sExe = sSetupFolder + L"\\Setup.exe";
        const std::wstring sLine = L"\"" + sCmdExe + L"\" /d /s /c \"ping -n 4 127.0.0.1 >nul & del /f /q \"" + sExe +
                                   L"\" & rmdir \"" + sSetupFolder + L"\"\"";
        std::vector<wchar_t> Buf(sLine.begin(), sLine.end());
        Buf.push_back(L'\0');
        STARTUPINFOW Si = {};
        Si.cb = sizeof(Si);
        PROCESS_INFORMATION Pi = {};
        if (CreateProcessW(sCmdExe.c_str(), Buf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, szTemp, &Si, &Pi))
        {
            CloseHandle(Pi.hThread);
            CloseHandle(Pi.hProcess);
        }
    }

    bool GameRunning(const std::wstring& sGame)
    {
        return AnyProcessIn(sGame + L"\\System");
    }

    bool Launch(const std::wstring& sLauncher)
    {
        STARTUPINFOW Si = {};
        Si.cb = sizeof(Si);
        PROCESS_INFORMATION Pi = {};
        std::wstring sCmd = L"\"" + sLauncher + L"\"";
        std::vector<wchar_t> Buf(sCmd.begin(), sCmd.end());
        Buf.push_back(L'\0');
        if (!CreateProcessW(sLauncher.c_str(), Buf.data(), nullptr, nullptr, FALSE, 0, nullptr, Parent(sLauncher).c_str(), &Si, &Pi))
            return false;
        CloseHandle(Pi.hThread);
        CloseHandle(Pi.hProcess);
        return true;
    }

    Result Install(const SetupEngine::Payload& P, const std::wstring& sGame, const std::string& sDeusEx, const Options& Opt,
                   CReport& Report, const SetupEngine::Progress& OnProgress)
    {
        Result R;
        auto Step = [&](int iPercent, const wchar_t* pszStep)
        {
            Report.Line(std::wstring(L"install: ") + pszStep);
            if (OnProgress)
                OnProgress(iPercent, pszStep);
        };
        const std::wstring sSystem = sGame + L"\\System";
        const std::wstring sName = Utf8ToWide(PayloadArchive::Meta(P.A, "launcher_name"));
        const std::wstring sLauncherRel = L"System\\" + sName + L".exe";
        R.Params.sGameFolder = sGame;
        R.Params.sLauncherPath = sGame + L"\\" + sLauncherRel;

        FileSwap::Ops Disk;
        Disk.Move = [](const std::wstring& sFrom, const std::wstring& sTo)
        {
            return MoveFileExW(sFrom.c_str(), sTo.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
        };
        Disk.Delete = [](const std::wstring& sPath) { return DeleteFileW(sPath.c_str()) != FALSE; };
        Disk.Exists = [](const std::wstring& sPath) { return FileExists(sPath); };
        //An install that was stopped partway leaves files set aside as "<target>.dxgo-old". Each is judged before
        //anything is staged, then put back or cleared in one pass, so the install sees the game's files as they were.
        auto SeenAt = [](const std::wstring& sPath)
        {
            FileSwap::Seen S;
            S.bExists = FileExists(sPath);
            S.bRead = S.bExists && SetupEngine::Sha256File(sPath, S.sHash);
            return S;
        };
        const std::wstring sSetupDir = sGame + L"\\" + kszSetupFolder;
        const std::wstring sOwnCopy = sSetupDir + L"\\Setup.exe";
        const bool bCopySelf = LowerW(OwnPath()) != LowerW(sOwnCopy);
        const std::wstring sRecord = sGame + L"\\" + kszManifest;
        std::vector<FileSwap::Target> Leftovers;
        bool bOldRecordBack = false; //an update stopped before its record went in: the old record is the one to read
        if (FileExists(sRecord + L".dxgo-old"))
        {
            Leftovers.push_back({sRecord, FileSwap::JudgeRecord(FileExists(sRecord), FileExists(sRecord + L".dxgo-new"))});
            bOldRecordBack = Leftovers.back().eDo == FileSwap::Leftover::PutBack;
        }
        if (bCopySelf && FileExists(sOwnCopy + L".dxgo-old"))
            Leftovers.push_back({sOwnCopy, FileSwap::JudgeOwnCopy(FileExists(sOwnCopy))});

        bool bHadManifest = false;
        const InstallManifest::Manifest Old = ReadManifest(sGame, bHadManifest, bOldRecordBack ? L".dxgo-old" : L"");
        Report.Line(bHadManifest ? L"install: updating version " + Utf8ToWide(Old.sVersion) : L"install: a fresh install");

        Step(88, L"Preparing controller sounds");
        std::vector<CItem> Items;
        const std::wstring sIniSource = SeedIniSource(sSystem, Report);
        std::string sIniText;
        const IniEdit::Result Ini = SetupEngine::ReadAll(sIniSource, sIniText) ? IniEdit::ForGame(sIniText, kszOurPackagePath) : IniEdit::Result();
        Report.Line(L"install: settings from " + sIniSource + (Ini.bOk ? L"" : L" failed: " + Utf8ToWide(Ini.sError)));
        if (!Ini.bOk)
            return R;
        Items.push_back({std::wstring(kszPackageFolder) + L"\\DeusEx.u", sDeusEx});
        Items.push_back({std::wstring(kszPackageFolder) + L"\\DXController.u", P.Bytes("files/DXController.u")});
        Items.push_back({sLauncherRel, P.Bytes("files/DeusEx.exe")});
        Items.push_back({L"System\\" + sName + L".int", P.Bytes("files/" + WideToUtf8(sName) + ".int")});
        Items.push_back({L"System\\" + sName + L".ini", Ini.sText});
        Items.push_back({L"System\\hapticsprobe.exe", P.Bytes("files/hapticsprobe.exe")});
        Items.push_back({L"System\\SDL3.dll", P.Bytes("files/SDL3.dll"), true});
        for (const CItem& I : Items)
        {
            if (I.sData.empty())
            {
                Report.Line(L"install: the payload has no " + I.sRel);
                return R;
            }
        }
        const std::vector<CItem> Sounds = PadSounds(P, sSystem, Report);
        if (Sounds.empty())
            R.Notes.push_back(SetupFindings::Id::PadSoundsFailed);
        Items.insert(Items.end(), Sounds.begin(), Sounds.end());

        Step(92, L"Copying files");
        InstallManifest::Manifest New;
        New.sVersion = PayloadArchive::Meta(P.A, "version");
        New.sLauncher = WideToUtf8(sLauncherRel);
        for (const std::wstring& sFolder : {std::wstring(kszPackageFolder), std::wstring(L"System\\PadSounds")})
        {
            const InstallManifest::Entry* pOld = FindEntry(Old, WideToUtf8(sFolder));
            if ((pOld && pOld->eKind == InstallManifest::Kind::Folder) || !SetupEngine::DirExists(sGame + L"\\" + sFolder))
                New.Entries.push_back({InstallManifest::Kind::Folder, "", WideToUtf8(sFolder)});
        }
        for (const InstallManifest::Entry& E : Old.Entries)
        {
            if (E.eKind == InstallManifest::Kind::Backup)
                New.Entries.push_back(E);
        }

        //Stage every file beside its target, then swap them all in; any failure puts everything back.
        std::vector<FileSwap::Item> Staged;
        std::vector<std::wstring> NewBackups;
        //Rolls back and says which page the player sees: only a full rollback leaves the game as it was.
        auto Fail = [&]() -> Result&
        {
            const size_t NotBack = FileSwap::RollBack(Staged, Disk);
            if (NotBack)
            {
                //Keep the backups too: an original that couldn't go back still sits beside its place.
                for (const FileSwap::Item& I : Staged)
                {
                    if (I.bMovedOld)
                        Report.Line(L"install: not put back: the original " + I.sTarget + L" is at " + I.sTarget + L".dxgo-old");
                    if (I.bCommitted)
                        Report.Line(L"install: not removed: the new file " + I.sTarget);
                }
                R.Notes = {SetupFindings::Id::InstallNotRestored};
                R.Params.LeftFiles = NotBack;
                return R;
            }
            for (const std::wstring& s : NewBackups)
                DeleteFileW(s.c_str());
            //Folders this attempt made, deepest first; RemoveDirectory leaves any that aren't empty.
            for (const wchar_t* pszFolder : {L"System\\PadSounds", L"Optional Files\\Gamepad Overhaul", L"Gamepad Overhaul\\backup\\System\\PadSounds",
                                             L"Gamepad Overhaul\\backup\\System", L"Gamepad Overhaul\\backup\\Optional Files\\Gamepad Overhaul",
                                             L"Gamepad Overhaul\\backup\\Optional Files", L"Gamepad Overhaul\\backup", L"Gamepad Overhaul"})
                if (!bHadManifest)
                    RemoveDirectoryW((sGame + L"\\" + pszFolder).c_str());
            Report.Line(L"install: rolled back; the game is as it was");
            R.Notes = {SetupFindings::Id::InstallFailed};
            return R;
        };
        for (const CItem& I : Items)
        {
            const std::wstring sTarget = sGame + L"\\" + I.sRel;
            if (!FileExists(sTarget + L".dxgo-old"))
                continue;
            const std::string sRel = WideToUtf8(I.sRel), sBackupRel = InstallManifest::BackupPathFor(sRel);
            const InstallManifest::Entry* pOld = FindEntry(Old, sRel);
            const InstallManifest::Entry* pBackup = FindEntry(Old, sBackupRel);
            FileSwap::LeftoverFacts F;
            F.bRecordedOurs = pOld && pOld->eKind == InstallManifest::Kind::File;
            F.sRecordedHash = F.bRecordedOurs ? pOld->sHash : std::string();
            F.bRecordedBackup = pBackup && pBackup->eKind == InstallManifest::Kind::Backup;
            F.sPayloadHash = SetupEngine::Sha256Hex(I.sData);
            F.Target = SeenAt(sTarget);
            F.Aside = SeenAt(sTarget + L".dxgo-old");
            F.Backup = SeenAt(sGame + L"\\" + Utf8ToWide(sBackupRel));
            Leftovers.push_back({sTarget, FileSwap::Judge(F)});
        }
        const std::vector<std::wstring> NotSorted = FileSwap::Recover(Leftovers, Disk);
        if (!NotSorted.empty())
        {
            for (const std::wstring& s : NotSorted)
                Report.Line(L"install: left " + s + L".dxgo-old from an earlier install as it is, and stopped");
            R.Notes = {SetupFindings::Id::InstallLeftovers};
            R.Params.LeftFiles = NotSorted.size();
            return R;
        }
        for (const CItem& I : Items)
        {
            const std::wstring sTarget = sGame + L"\\" + I.sRel;
            const std::string sRel = WideToUtf8(I.sRel), sHash = SetupEngine::Sha256Hex(I.sData);
            const InstallManifest::Entry* pOld = FindEntry(Old, sRel);
            std::string sCurrent;
            const bool bPresent = FileExists(sTarget);
            const bool bExists = bPresent && SetupEngine::Sha256File(sTarget, sCurrent);
            const bool bOurs = pOld && pOld->eKind == InstallManifest::Kind::File;
            //A file of someone else's that can't be read can't be backed up, so it is never moved aside.
            if (bPresent && !bExists && !bOurs)
            {
                Report.Line(L"install: can't read " + I.sRel + L" to keep a backup; a program may have it open");
                return Fail();
            }
            if (bExists && !bOurs)
            {
                const bool bSame = sCurrent == sHash;
                //SDL3 keeps its interface within a major version, so a newer one serves the launcher too.
                const bool bNewerSdl = I.bSdl3 && FileVersion(sTarget) >= VersionFromText(PayloadArchive::Meta(P.A, "sdl3_version"));
                if (bSame || bNewerSdl)
                {
                    New.Entries.push_back({InstallManifest::Kind::Kept, sCurrent, sRel});
                    continue;
                }
                const std::string sBackupRel = InstallManifest::BackupPathFor(sRel);
                if (!FindEntry(New, sBackupRel))
                {
                    const std::wstring sBackup = sGame + L"\\" + Utf8ToWide(sBackupRel);
                    if (!SetupEngine::MakeDirs(Parent(sBackup)) || !CopyFileW(sTarget.c_str(), sBackup.c_str(), FALSE))
                    {
                        Report.Line(L"install: can't keep a backup of " + I.sRel);
                        return Fail();
                    }
                    NewBackups.push_back(sBackup);
                    New.Entries.push_back({InstallManifest::Kind::Backup, sCurrent, sBackupRel});
                    Report.Line(L"install: kept the existing " + I.sRel + L" as a backup");
                }
            }
            New.Entries.push_back({InstallManifest::Kind::File, sHash, sRel});
            FileSwap::Item S;
            S.sTarget = sTarget;
            S.bHadOld = FileExists(sTarget);
            Staged.push_back(S);
            if (!SetupEngine::MakeDirs(Parent(sTarget)) || !SetupEngine::WriteAll(sTarget + L".dxgo-new", I.sData))
            {
                Report.Line(L"install: can't write " + I.sRel + L" (Windows code " + std::to_wstring(GetLastError()) + L")");
                return Fail();
            }
        }
        //Setup's own copy, for uninstalling from Installed apps, and the install record go in with the
        //rest, so an install never lands without the record uninstall works from.
        std::vector<std::pair<std::wstring, std::string>> OwnFiles;
        if (bCopySelf)
        {
            std::string sSetupBytes;
            if (!SetupEngine::ReadAll(OwnPath(), sSetupBytes))
            {
                Report.Line(L"install: can't read Setup itself to keep a copy");
                return Fail();
            }
            OwnFiles.emplace_back(sOwnCopy, sSetupBytes);
        }
        OwnFiles.emplace_back(sGame + L"\\" + kszManifest, InstallManifest::Write(New));
        for (const auto& Own : OwnFiles)
        {
            FileSwap::Item S;
            S.sTarget = Own.first;
            S.bHadOld = FileExists(Own.first);
            Staged.push_back(S);
            if (!SetupEngine::MakeDirs(sSetupDir) || !SetupEngine::WriteAll(Own.first + L".dxgo-new", Own.second))
            {
                Report.Line(L"install: can't write " + Own.first + L" (Windows code " + std::to_wstring(GetLastError()) + L")");
                return Fail();
            }
        }
        if (!FileSwap::Commit(Staged, Disk))
        {
            const DWORD dwError = GetLastError();
            const auto Stuck = std::find_if(Staged.begin(), Staged.end(), [](const FileSwap::Item& I) { return !I.bCommitted; });
            //Commit refuses, with no Windows call failing, when a set-aside file it didn't make is in the way.
            if (Stuck != Staged.end() && Stuck->bHadOld && !Stuck->bMovedOld && FileExists(Stuck->sTarget + L".dxgo-old"))
                Report.Line(L"install: can't put " + Stuck->sTarget + L" in place: " + Stuck->sTarget + L".dxgo-old is already there");
            else
                Report.Line(L"install: can't put " + (Stuck == Staged.end() ? std::wstring(L"a file") : Stuck->sTarget) +
                            L" in place (Windows code " + std::to_wstring(dwError) + L")");
            return Fail();
        }
        FileSwap::Finish(Staged, Disk);
        for (const InstallManifest::Entry& E : InstallManifest::Dropped(Old, New))
        {
            std::string sCurrent;
            const std::wstring sPath = sGame + L"\\" + Utf8ToWide(E.sPath);
            if (SetupEngine::Sha256File(sPath, sCurrent) && sCurrent == E.sHash && DeleteFileW(sPath.c_str()))
                Report.Line(L"install: removed " + Utf8ToWide(E.sPath) + L", which this version no longer uses");
        }

        RegisterUninstall(sGame, R.Params.sLauncherPath, New.sVersion, Report);

        Step(98, L"Adding shortcuts");
        const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool bShortcuts = MakeShortcut(ShortcutPath(FOLDERID_Programs, sName), R.Params.sLauncherPath);
        if (Opt.bDesktopShortcut)
            bShortcuts = MakeShortcut(ShortcutPath(FOLDERID_Desktop, sName), R.Params.sLauncherPath) && bShortcuts;
        if (SUCCEEDED(hrCom))
            CoUninitialize();
        if (!bShortcuts)
            R.Notes.push_back(SetupFindings::Id::ShortcutFailed);
        Report.Line(L"install: done");
        R.bOk = true;
        return R;
    }

    Result Uninstall(const std::wstring& sGame, const Options& Opt, CReport& Report)
    {
        Result R;
        R.Params.sGameFolder = sGame;
        bool bFound = false;
        const InstallManifest::Manifest M = ReadManifest(sGame, bFound);
        if (!bFound)
        {
            Report.Line(L"uninstall: no install record in " + sGame);
            return R;
        }
        const std::wstring sLauncher = sGame + L"\\" + Utf8ToWide(M.sLauncher);
        std::vector<std::string> Changed; //left because someone changed them since the install
        std::vector<std::string> Failed;  //files still in place, or originals not put back
        for (const InstallManifest::PlannedStep& S : InstallManifest::PlanUninstall(M, [&sGame](const std::string& sRel)
             {
                 InstallManifest::FileState State;
                 const std::wstring sPath = sGame + L"\\" + Utf8ToWide(sRel);
                 State.bExists = FileExists(sPath);
                 //A file a program holds open can't be read; that is "in use", never "gone".
                 State.bReadable = !State.bExists || SetupEngine::Sha256File(sPath, State.sHash);
                 return State;
             }))
        {
            const std::wstring sPath = sGame + L"\\" + Utf8ToWide(S.sPath);
            switch (S.eStep)
            {
            case InstallManifest::Step::DeleteFile:
                if (!DeleteFileW(sPath.c_str()))
                {
                    Report.Line(L"uninstall: can't delete " + Utf8ToWide(S.sPath) + L" (Windows code " + std::to_wstring(GetLastError()) + L")");
                    Failed.push_back(S.sPath);
                }
                break;
            case InstallManifest::Step::RestoreBackup:
                if (MoveFileExW((sGame + L"\\" + Utf8ToWide(S.sFrom)).c_str(), sPath.c_str(), MOVEFILE_REPLACE_EXISTING))
                {
                    Report.Line(L"uninstall: put back the original " + Utf8ToWide(S.sPath));
                }
                else
                {
                    Report.Line(L"uninstall: can't put back " + Utf8ToWide(S.sPath));
                    if (std::find(Failed.begin(), Failed.end(), S.sPath) == Failed.end())
                        Failed.push_back(S.sPath);
                }
                break;
            case InstallManifest::Step::RemoveFolder:
                RemoveDirectoryW(sPath.c_str());
                break;
            case InstallManifest::Step::InUse:
                Report.Line(L"uninstall: can't remove " + Utf8ToWide(S.sPath) + L": a program has it open");
                Failed.push_back(S.sPath);
                break;
            case InstallManifest::Step::KeepChanged:
                Changed.push_back(S.sPath);
                Report.Line(L"uninstall: left " + Utf8ToWide(S.sPath) + L", which changed since the install");
                break;
            default:
                break;
            }
        }
        const HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        const std::wstring sName = FileName(sLauncher).substr(0, FileName(sLauncher).find_last_of(L'.'));
        RemoveShortcutTo(ShortcutPath(FOLDERID_Programs, sName), sLauncher, Report);
        RemoveShortcutTo(ShortcutPath(FOLDERID_Desktop, sName), sLauncher, Report);
        if (SUCCEEDED(hrCom))
            CoUninitialize();
        if (!Changed.empty())
        {
            R.Params.ChangedFiles = Changed.size();
            R.Notes.push_back(SetupFindings::Id::ChangedFilesKept);
        }
        if (!Failed.empty())
        {
            //Keep the record, Setup's copy and the Installed apps entry, so uninstalling again finishes the
            //job. The changed files stay listed too, so that run still reports them.
            std::vector<std::string> Keep = Failed;
            Keep.insert(Keep.end(), Changed.begin(), Changed.end());
            if (!SetupEngine::WriteAll(sGame + L"\\" + kszManifest, InstallManifest::Write(InstallManifest::Leftover(M, Keep))))
                Report.Line(L"uninstall: can't update the install record");
            R.Params.LeftFiles = Failed.size();
            R.Notes.insert(R.Notes.begin(), SetupFindings::Id::UninstallIncomplete);
            Report.Line(L"uninstall: incomplete; " + std::to_wstring(Failed.size()) + L" file(s) left for another try");
            R.bOk = true;
            return R;
        }
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kszUninstallKey, 0, KEY_READ, &hKey) == ERROR_SUCCESS)
        {
            const std::wstring sWhere = RegString(HKEY_CURRENT_USER, kszUninstallKey, L"InstallLocation", 0);
            RegCloseKey(hKey);
            if (GameLocator::SameFolder(sWhere, sGame))
                RegDeleteTreeW(HKEY_CURRENT_USER, kszUninstallKey);
        }
        if (Opt.bRemoveSettings)
        {
            const std::wstring sDocs = KnownFolder(FOLDERID_Documents);
            for (const wchar_t* pszExt : {L".ini", L".log", L".old.log"})
            {
                if (!sDocs.empty() && DeleteFileW((sDocs + L"\\Deus Ex\\System\\" + sName + pszExt).c_str()))
                    Report.Line(L"uninstall: removed the overhaul's " + std::wstring(pszExt + 1) + L" in Documents");
            }
        }
        DeleteFileW((sGame + L"\\" + kszManifest).c_str());
        const std::wstring sSetupDir = sGame + L"\\" + kszSetupFolder;
        const std::wstring sOwnCopy = sSetupDir + L"\\Setup.exe";
        if (LowerW(OwnPath()) == LowerW(sOwnCopy))
        {
            R.sRemoveOnExit = sSetupDir;
            Report.Line(L"uninstall: Setup's own copy is removed once it closes");
        }
        else
        {
            DeleteFileW(sOwnCopy.c_str());
            RemoveDirectoryW(sSetupDir.c_str());
        }
        Report.Line(L"uninstall: done");
        R.bOk = true;
        return R;
    }
}
