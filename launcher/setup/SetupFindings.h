#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Everything Setup tells the player about a problem, in one table, and the
// rules for when it stops, warns or only notes. Three rules hold for every
// message, and a test walks the table to enforce them:
//   1. It says what happened, whether the game was changed, and the one best
//      next step, in plain words.
//   2. A stop or a warning offers at least one action that does something.
//   3. Only a problem that makes the install impossible stops it.
namespace SetupFindings
{
    enum class Id
    {
        //Checked before installing.
        GameNotFound,
        NoCommunityUpdate,
        NoTranscended,
        TranscendedReplaced, //an earlier hand install replaced Transcended's file, and no original is left
        GameRunning,
        CantWrite,
        LowDiskSpace,
        NoVcRuntime,
        TranscendedDiffers,
        FrameworkDiffers,
        //Reported after trying.
        BuildFailedVersion, //the patches don't fit this Transcended
        BuildFailedOther,   //the tested Transcended, but the build still failed
        InstallFailed,      //copying the files failed; everything was rolled back
        InstallNotRestored, //copying failed, and some of it couldn't be undone
        InstallLeftovers,   //an earlier install left files set aside that Setup couldn't sort out; nothing installed
        UninstallIncomplete, //some files couldn't be removed; the record stays for another try
        BuildUnmatched,
        PadSoundsFailed,
        ShortcutFailed,
        ChangedFilesKept,   //uninstall left files someone changed since
        Count
    };

    enum class Tier
    {
        Stop, //the install can't go ahead
        Warn, //it can, and Install stays the default
        Note, //shown on the Done page
    };

    enum class Action
    {
        Install,
        TryAgain,
        CheckAgain,
        ChooseFolder,
        OpenCommunityUpdatePage,
        ContinueWithPermission,
        GetVcRuntime,
        SeeSupportedVersions,
        ReportProblem,
        OpenGameFolder,
        Cancel,
    };

    //Values some messages fill in.
    struct Params
    {
        std::wstring sGameFolder;
        std::wstring sDrive;
        uint64_t NeededMb = 0;
        uint64_t FreeMb = 0;
        std::wstring sLauncherPath;
        size_t ChangedFiles = 0; //files left because someone changed them since the install
        size_t LeftFiles = 0;    //changes an install couldn't undo, or files an uninstall couldn't remove
    };

    struct Message
    {
        Id eId = Id::GameNotFound;
        Tier eTier = Tier::Stop;
        std::wstring sTitle;
        std::wstring sBody;
        std::wstring sGameState;     //whether the game was changed, in a sentence
        std::vector<Action> Actions; //first is the default
    };

    struct Facts
    {
        bool bGameFound = false;
        bool bHasCommunityUpdate = false;
        bool bHasTranscended = false;
        bool bTranscendedOriginalFound = false; //a file with the tested hash is in Transcended's folder
        bool bTranscendedIsOverhaul = false;    //the file there is an earlier hand-installed merge
        bool bFrameworkMatches = true;          //RF.u, OpenAugTree.u and the stock IpDrv.u have the tested hashes
        bool bGameRunning = false;
        bool bCanWrite = true;
        uint64_t FreeMb = 0;
        uint64_t NeededMb = 0;
        bool bVcRuntimeOk = true;
    };

    Message Describe(Id eId, const Params& P);

    //The findings for a set of facts, stops first. When one stop makes the
    //rest meaningless (no game, no Community Update), it is the only one.
    std::vector<Id> Evaluate(const Facts& F);

    Tier TierOf(Id eId);
    const wchar_t* ActionLabel(Action eAction);
}
