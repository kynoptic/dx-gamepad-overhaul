#include "InstallManifest.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace
{
    const char* const kszHeader = "DXGO-INSTALL 1";
    const char* const kszVersionKey = "version=";
    const char* const kszBackupFolder = "Gamepad Overhaul\\backup";
    const char* const kszLauncherKey = "launcher=";

    std::string LowerAscii(std::string s)
    {
        for (char& c : s)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        return s;
    }

    bool IsHash(const std::string& s)
    {
        return s.size() == 64 && std::all_of(s.begin(), s.end(), [](char c) { return std::isxdigit(static_cast<unsigned char>(c)) != 0; });
    }

    const char* KindWord(InstallManifest::Kind eKind)
    {
        switch (eKind)
        {
        case InstallManifest::Kind::Kept:
            return "kept";
        case InstallManifest::Kind::Folder:
            return "folder";
        case InstallManifest::Kind::Backup:
            return "backup";
        default:
            return "file";
        }
    }

    std::vector<std::string> Lines(const std::string& sText)
    {
        std::vector<std::string> Out;
        size_t Start = 0;
        while (Start < sText.size())
        {
            size_t End = sText.find('\n', Start);
            if (End == std::string::npos)
                End = sText.size();
            std::string sLine = sText.substr(Start, End - Start);
            if (!sLine.empty() && sLine.back() == '\r')
                sLine.pop_back();
            Out.push_back(sLine);
            Start = End + 1;
        }
        return Out;
    }
}

namespace InstallManifest
{
    bool IsContainedPath(const std::string& sPath)
    {
        if (sPath.empty() || sPath[0] == '\\' || sPath[0] == '/' || sPath.find(':') != std::string::npos)
            return false;
        size_t Start = 0;
        for (;;)
        {
            const size_t End = sPath.find_first_of("\\/", Start);
            const std::string sPart = sPath.substr(Start, End == std::string::npos ? std::string::npos : End - Start);
            if (sPart.empty() || sPart == "." || sPart == "..")
                return false;
            if (End == std::string::npos)
                return true;
            Start = End + 1;
        }
    }

    std::string Write(const Manifest& M)
    {
        std::string sOut = std::string(kszHeader) + "\r\n" + kszVersionKey + M.sVersion + "\r\n";
        if (!M.sLauncher.empty())
            sOut += std::string(kszLauncherKey) + M.sLauncher + "\r\n";
        for (const Entry& E : M.Entries)
            sOut += (E.sHash.empty() ? std::string("-") : E.sHash) + " " + KindWord(E.eKind) + " " + E.sPath + "\r\n";
        return sOut;
    }

    bool Read(const std::string& sText, Manifest& Out, std::string& sError)
    {
        Out = Manifest();
        const std::vector<std::string> All = Lines(sText);
        if (All.size() < 2 || All[0] != kszHeader || All[1].compare(0, 8, kszVersionKey) != 0)
        {
            sError = "not an install manifest";
            return false;
        }
        Out.sVersion = All[1].substr(8);
        for (size_t i = 2; i < All.size(); ++i)
        {
            const std::string& sLine = All[i];
            if (sLine.empty())
                continue;
            if (sLine.compare(0, std::strlen(kszLauncherKey), kszLauncherKey) == 0)
            {
                Out.sLauncher = sLine.substr(std::strlen(kszLauncherKey));
                if (!IsContainedPath(Out.sLauncher))
                {
                    sError = "the launcher's path leaves the game folder";
                    return false;
                }
                continue;
            }
            const size_t Space1 = sLine.find(' ');
            const size_t Space2 = Space1 == std::string::npos ? std::string::npos : sLine.find(' ', Space1 + 1);
            if (Space2 == std::string::npos)
            {
                sError = "line " + std::to_string(i + 1) + " is unreadable";
                return false;
            }
            Entry E;
            const std::string sHash = sLine.substr(0, Space1);
            const std::string sKind = sLine.substr(Space1 + 1, Space2 - Space1 - 1);
            E.sPath = sLine.substr(Space2 + 1);
            if (sKind == "file")
                E.eKind = Kind::File;
            else if (sKind == "kept")
                E.eKind = Kind::Kept;
            else if (sKind == "folder")
                E.eKind = Kind::Folder;
            else if (sKind == "backup")
                E.eKind = Kind::Backup;
            else
            {
                sError = "line " + std::to_string(i + 1) + " has an unknown kind";
                return false;
            }
            if (E.eKind == Kind::Folder ? sHash != "-" : !IsHash(sHash))
            {
                sError = "line " + std::to_string(i + 1) + " has a bad hash";
                return false;
            }
            if (E.eKind != Kind::Folder)
                E.sHash = sHash;
            if (!IsContainedPath(E.sPath))
            {
                sError = "line " + std::to_string(i + 1) + " names a path outside the game folder";
                return false;
            }
            const std::string sBackupPrefix = LowerAscii(std::string(kszBackupFolder) + "\\");
            if (E.eKind == Kind::Backup && LowerAscii(E.sPath).compare(0, sBackupPrefix.size(), sBackupPrefix) != 0)
            {
                sError = "line " + std::to_string(i + 1) + " names a backup outside Setup's backup folder";
                return false;
            }
            Out.Entries.push_back(E);
        }
        return true;
    }

    Action Decide(const Entry& E, const FileState& Now)
    {
        if (E.eKind == Kind::Kept)
            return Action::KeepNotOurs;
        if (!Now.bExists)
            return Action::AlreadyGone;
        if (!Now.bReadable)
            return Action::InUse;
        return LowerAscii(Now.sHash) == LowerAscii(E.sHash) ? Action::Delete : Action::KeepChanged;
    }

    std::string BackupPathFor(const std::string& sPath)
    {
        return std::string(kszBackupFolder) + "\\" + sPath;
    }

    std::vector<PlannedStep> PlanUninstall(const Manifest& M, const std::function<FileState(const std::string&)>& StateOf)
    {
        std::vector<PlannedStep> Steps, Restores;
        std::vector<std::string> Folders;
        auto BackupOf = [&M](const std::string& sTarget) -> const Entry*
        {
            const std::string sWanted = LowerAscii(BackupPathFor(sTarget));
            for (const Entry& E : M.Entries)
                if (E.eKind == Kind::Backup && LowerAscii(E.sPath) == sWanted)
                    return &E;
            return nullptr;
        };
        for (const Entry& E : M.Entries)
        {
            if (E.eKind == Kind::Folder)
            {
                Folders.push_back(E.sPath);
                continue;
            }
            if (E.eKind == Kind::Backup)
            {
                //The folders holding a backup, up to Setup's own folder, which the caller removes.
                for (size_t Slash = E.sPath.find_last_of('\\'); Slash != std::string::npos && Slash > 0;
                     Slash = E.sPath.find_last_of('\\', Slash - 1))
                {
                    const std::string sFolder = E.sPath.substr(0, Slash);
                    if (LowerAscii(sFolder).size() < std::string(kszBackupFolder).size())
                        break;
                    if (std::none_of(Folders.begin(), Folders.end(), [&sFolder](const std::string& s) { return LowerAscii(s) == LowerAscii(sFolder); }))
                        Folders.push_back(sFolder);
                }
                continue;
            }
            const Action eAction = Decide(E, StateOf(E.sPath));
            const Step eStep = eAction == Action::Delete        ? Step::DeleteFile
                               : eAction == Action::KeepChanged ? Step::KeepChanged
                               : eAction == Action::KeepNotOurs ? Step::KeepNotOurs
                               : eAction == Action::InUse       ? Step::InUse
                                                                : Step::AlreadyGone;
            Steps.push_back({eStep, E.sPath, ""});
            //An original goes back only where its replacement is being removed or is gone already.
            const Entry* pBackup = E.eKind == Kind::File ? BackupOf(E.sPath) : nullptr;
            if (pBackup && (eStep == Step::DeleteFile || eStep == Step::AlreadyGone) && StateOf(pBackup->sPath).bExists)
                Restores.push_back({Step::RestoreBackup, E.sPath, pBackup->sPath});
        }
        Steps.insert(Steps.end(), Restores.begin(), Restores.end());
        auto Depth = [](const std::string& s) { return std::count(s.begin(), s.end(), '\\'); };
        std::stable_sort(Folders.begin(), Folders.end(), [&Depth](const std::string& a, const std::string& b) { return Depth(a) > Depth(b); });
        for (const std::string& sFolder : Folders)
            Steps.push_back({Step::RemoveFolder, sFolder, ""});
        return Steps;
    }

    Manifest Leftover(const Manifest& M, const std::vector<std::string>& FailedPaths)
    {
        auto Failed = [&FailedPaths](const std::string& sPath)
        {
            return std::any_of(FailedPaths.begin(), FailedPaths.end(),
                               [&sPath](const std::string& s) { return LowerAscii(s) == LowerAscii(sPath); });
        };
        Manifest Left;
        Left.sVersion = M.sVersion;
        Left.sLauncher = M.sLauncher;
        const std::string sBackupPrefix = BackupPathFor("");
        for (const Entry& E : M.Entries)
        {
            const bool bKeep = E.eKind == Kind::Folder || (E.eKind == Kind::File && Failed(E.sPath)) ||
                               (E.eKind == Kind::Backup && Failed(E.sPath.substr(sBackupPrefix.size())));
            if (bKeep)
                Left.Entries.push_back(E);
        }
        return Left;
    }

    std::vector<Entry> Dropped(const Manifest& Old, const Manifest& New)
    {
        std::vector<Entry> Out;
        for (const Entry& E : Old.Entries)
        {
            if (E.eKind != Kind::File)
                continue;
            const bool bStill = std::any_of(New.Entries.begin(), New.Entries.end(), [&E](const Entry& N)
            {
                return N.eKind == Kind::File && LowerAscii(N.sPath) == LowerAscii(E.sPath);
            });
            if (!bStill)
                Out.push_back(E);
        }
        return Out;
    }
}
