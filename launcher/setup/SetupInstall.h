#pragma once

#include "GameLocator.h"
#include "SetupEngine.h"
#include "SetupFindings.h"

#include <string>
#include <vector>

// Finding the game, checking it, and installing or removing the overhaul.
// Everything written is listed in "<game>\Gamepad Overhaul\install-manifest.txt";
// uninstall works from that list alone.
namespace SetupInstall
{
    //Every folder the registry, Steam, GOG and Setup's own location point at, readiest first.
    std::vector<GameLocator::Candidate> FindGames();
    GameLocator::Candidate Probe(const std::wstring& sFolder);

    struct Check
    {
        SetupFindings::Facts Facts;
        SetupFindings::Params Params;
        SetupEngine::TranscendedSource Source;
    };
    Check Gather(const SetupEngine::Payload& P, const std::wstring& sGame);

    //The installed version, or empty when the overhaul isn't installed there.
    std::string InstalledVersion(const std::wstring& sGame);

    struct Options
    {
        bool bDesktopShortcut = true;
        bool bRemoveSettings = false; //uninstall: also the overhaul's ini and log in Documents
    };

    struct Result
    {
        bool bOk = false;
        std::vector<SetupFindings::Id> Notes; //for the Done page
        SetupFindings::Params Params;
        std::wstring sRemoveOnExit; //uninstall: Setup's own folder, which RemoveAfterExit deletes once Setup closes
    };

    //Starts a hidden helper that deletes Setup's own copy and folder once this
    //process has exited; a running program can't delete itself. Call it last.
    void RemoveAfterExit(const std::wstring& sSetupFolder);

    Result Install(const SetupEngine::Payload& P, const std::wstring& sGame, const std::string& sDeusEx,
                   const Options& Opt, SetupEngine::CReport& Report, const SetupEngine::Progress& OnProgress);

    //When Setup is itself the copy inside the game folder, that copy and its
    //folder are left for RemoveAfterExit, named in the result.
    Result Uninstall(const std::wstring& sGame, const Options& Opt, SetupEngine::CReport& Report);

    std::wstring LauncherPath(const std::wstring& sGame, const SetupEngine::Payload& P);
    //Any program running from the game's System folder.
    bool GameRunning(const std::wstring& sGame);
    bool Launch(const std::wstring& sLauncher);

    //"%LOCALAPPDATA%\DeusExGamepadOverhaul\setup-report.txt"
    std::wstring ReportPath();
}
