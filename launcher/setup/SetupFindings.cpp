#include "SetupFindings.h"

namespace
{
    using SetupFindings::Action;
    using SetupFindings::Id;
    using SetupFindings::Tier;

    const wchar_t* const kszNothingChanged = L"Nothing on your PC has been changed.";
    const wchar_t* const kszGameUnchanged = L"Nothing in your game was changed.";
    const wchar_t* const kszWarnState = L"Your game stays exactly as it is, and Uninstall removes the overhaul completely.";
    const wchar_t* const kszInstalled = L"The overhaul is installed.";

    //"1 file", "3 files".
    std::wstring Count(size_t Files)
    {
        return std::to_wstring(Files) + (Files == 1 ? L" file" : L" files");
    }

    SetupFindings::Message Make(Id eId, std::wstring sTitle, std::wstring sBody, const wchar_t* pszState,
                                std::vector<Action> Actions)
    {
        SetupFindings::Message M;
        M.eId = eId;
        M.eTier = SetupFindings::TierOf(eId);
        M.sTitle = std::move(sTitle);
        M.sBody = std::move(sBody);
        M.sGameState = pszState;
        M.Actions = std::move(Actions);
        return M;
    }
}

namespace SetupFindings
{
    Tier TierOf(Id eId)
    {
        switch (eId)
        {
        case Id::NoVcRuntime:
        case Id::TranscendedDiffers:
        case Id::FrameworkDiffers:
            return Tier::Warn;
        case Id::BuildUnmatched:
        case Id::PadSoundsFailed:
        case Id::ShortcutFailed:
        case Id::ChangedFilesKept:
        case Id::UninstallIncomplete:
            return Tier::Note;
        default:
            return Tier::Stop;
        }
    }

    Message Describe(Id eId, const Params& P)
    {
        switch (eId)
        {
        case Id::GameNotFound:
            return Make(eId, L"Where is Deus Ex installed?",
                        L"I couldn't find Deus Ex on this PC. Choose the folder it's installed in: the game folder "
                        L"or its System folder both work.",
                        kszNothingChanged, {Action::ChooseFolder, Action::Cancel});
        case Id::NoCommunityUpdate:
            return Make(eId, L"Install the Community Update first",
                        L"The overhaul runs on the Deus Ex Community Update, and it isn't installed in " + P.sGameFolder +
                            L". Install it with its Transcended option ticked, then choose Check again.",
                        kszNothingChanged,
                        {Action::OpenCommunityUpdatePage, Action::CheckAgain, Action::ChooseFolder, Action::Cancel});
        case Id::NoTranscended:
            return Make(eId, L"Add Transcended to the Community Update",
                        L"The Community Update is installed, but without its Transcended option. Run the Community "
                        L"Update's installer again, tick Transcended, then choose Check again.",
                        kszNothingChanged, {Action::OpenCommunityUpdatePage, Action::CheckAgain, Action::Cancel});
        case Id::TranscendedReplaced:
            return Make(eId, L"Transcended needs reinstalling",
                        L"An earlier manual install of the overhaul replaced one of Transcended's files, and I can't "
                        L"find the original. Run the Community Update's installer again with Transcended ticked, then "
                        L"choose Check again.",
                        kszNothingChanged, {Action::OpenCommunityUpdatePage, Action::CheckAgain, Action::Cancel});
        case Id::GameRunning:
            return Make(eId, L"Close Deus Ex first", L"Deus Ex is running. Close it, then choose Check again.",
                        kszNothingChanged, {Action::CheckAgain, Action::Cancel});
        case Id::CantWrite:
            return Make(eId, L"Windows needs your permission",
                        L"Adding files to " + P.sGameFolder +
                            L" needs administrator permission. Choose Continue with permission and Windows will ask "
                            L"you to allow it.",
                        kszNothingChanged, {Action::ContinueWithPermission, Action::Cancel});
        case Id::LowDiskSpace:
            return Make(eId, L"Not enough free space",
                        L"I need about " + std::to_wstring(P.NeededMb) + L" MB free on " + P.sDrive + L" and there's " +
                            std::to_wstring(P.FreeMb) + L" MB. Free up some space, then choose Check again.",
                        kszNothingChanged, {Action::CheckAgain, Action::Cancel});
        case Id::NoVcRuntime:
            return Make(eId, L"A free Microsoft component is missing",
                        L"The overhaul's launcher needs Microsoft's Visual C++ Redistributable (x86). Without it, the "
                        L"game won't start from the overhaul's shortcut. You can get it now or after installing.",
                        kszWarnState, {Action::Install, Action::GetVcRuntime, Action::Cancel});
        case Id::TranscendedDiffers:
            return Make(eId, L"A different version of Transcended",
                        L"Your Transcended isn't the version the overhaul was tested with. I'll try to fit the overhaul "
                        L"to it, and if that works it will most likely run fine.",
                        kszWarnState, {Action::Install, Action::SeeSupportedVersions, Action::Cancel});
        case Id::FrameworkDiffers:
            return Make(eId, L"Some game files are different",
                        L"Some of the Community Update and Transcended files the overhaul builds on aren't the ones it "
                        L"was tested with. The overhaul will most likely run fine.",
                        kszWarnState, {Action::Install, Action::Cancel});
        case Id::BuildFailedVersion:
            return Make(eId, L"The overhaul doesn't fit your Transcended",
                        L"I couldn't fit the overhaul to your version of Transcended. A later version of the overhaul "
                        L"may support it.",
                        kszGameUnchanged, {Action::SeeSupportedVersions, Action::ReportProblem, Action::Cancel});
        case Id::BuildFailedOther:
            return Make(eId, L"The install stopped partway",
                        L"Something on this PC stopped me partway through. Try again, and if it stops again, report "
                        L"the problem: I'll show you what to send.",
                        kszGameUnchanged, {Action::TryAgain, Action::ReportProblem, Action::Cancel});
        case Id::InstallFailed:
            return Make(eId, L"The files couldn't be copied",
                        L"I couldn't copy the overhaul's files into your game folder, so I put everything back as it "
                        L"was. Try again, and if it happens again, report the problem.",
                        L"Your game is exactly as it was.", {Action::TryAgain, Action::ReportProblem, Action::Cancel});
        case Id::InstallNotRestored:
            return Make(eId, L"The install couldn't be fully undone",
                        L"I couldn't copy the overhaul's files, and " + Count(P.LeftFiles) + L" couldn't be put back as " +
                            (P.LeftFiles == 1 ? L"it was" : L"they were") +
                            L". A file of yours that couldn't go back is in the same folder with \".dxgo-old\" added to "
                            L"its name: remove that ending to restore it. The report lists each file.",
                        L"Your game folder keeps those changes until the files are sorted.",
                        {Action::ReportProblem, Action::OpenGameFolder, Action::Cancel});
        case Id::InstallLeftovers:
        {
            const bool bOne = P.LeftFiles == 1;
            return Make(eId, L"An earlier install left files behind",
                        L"An earlier install of the overhaul stopped partway and left " + Count(P.LeftFiles) +
                            L" with \".dxgo-old\" added to " + (bOne ? L"its name" : L"their names") +
                            L". I couldn't safely sort " + (bOne ? L"it" : L"them") + L" out, so I left " +
                            (bOne ? L"it" : L"them") + L" alone and installed nothing. Move " + (bOne ? L"it" : L"them") +
                            L" out of the game folder, keeping " + (bOne ? L"it" : L"them") +
                            L", then try again. The report lists each file.",
                        L"Nothing was installed, and those files are as they were.",
                        {Action::OpenGameFolder, Action::ReportProblem, Action::Cancel});
        }
        case Id::UninstallIncomplete:
            return Make(eId, L"Some files couldn't be removed",
                        Count(P.LeftFiles) + (P.LeftFiles == 1 ? L" was" : L" were") +
                            L" in use, so I left the overhaul in Installed apps to finish later. Close Deus Ex and "
                            L"anything else using the game folder, then uninstall again.",
                        L"The rest of the overhaul is removed.", {Action::OpenGameFolder});
        case Id::BuildUnmatched:
            return Make(eId, L"Installed, with a small difference",
                        L"The overhaul built on your PC doesn't exactly match the tested build. It will most likely "
                        L"work fine; if anything seems wrong, report the problem.",
                        kszInstalled, {Action::ReportProblem});
        case Id::PadSoundsFailed:
            return Make(eId, L"Controller speaker sounds are off",
                        L"I couldn't prepare the sounds for the controller's speaker, so held-item sounds will play "
                        L"from your speakers instead. Everything else works.",
                        kszInstalled, {Action::ReportProblem});
        case Id::ShortcutFailed:
            return Make(eId, L"No desktop shortcut",
                        L"I couldn't put a shortcut on your desktop. Start the game from " + P.sLauncherPath + L".",
                        kszInstalled, {Action::OpenGameFolder});
        case Id::ChangedFilesKept:
            return Make(eId, L"Some files were left in place",
                        Count(P.ChangedFiles) + (P.ChangedFiles == 1 ? L" was" : L" were") +
                            L" changed after the install, by you or another mod, so I left them where they are. The "
                            L"rest of the overhaul is removed.",
                        L"The overhaul is uninstalled.", {Action::OpenGameFolder});
        default:
            break;
        }
        return Make(Id::Count, L"", L"", L"", {});
    }

    std::vector<Id> Evaluate(const Facts& F)
    {
        if (!F.bGameFound)
            return {Id::GameNotFound};
        if (!F.bHasCommunityUpdate)
            return {Id::NoCommunityUpdate};
        if (!F.bHasTranscended)
            return {Id::NoTranscended};
        std::vector<Id> Ids;
        if (F.bTranscendedIsOverhaul && !F.bTranscendedOriginalFound)
            Ids.push_back(Id::TranscendedReplaced);
        if (F.bGameRunning)
            Ids.push_back(Id::GameRunning);
        if (!F.bCanWrite)
            Ids.push_back(Id::CantWrite);
        if (F.FreeMb < F.NeededMb)
            Ids.push_back(Id::LowDiskSpace);
        if (!F.bVcRuntimeOk)
            Ids.push_back(Id::NoVcRuntime);
        if (!F.bTranscendedOriginalFound && !F.bTranscendedIsOverhaul)
            Ids.push_back(Id::TranscendedDiffers);
        if (!F.bFrameworkMatches)
            Ids.push_back(Id::FrameworkDiffers);
        return Ids;
    }

    const wchar_t* ActionLabel(Action eAction)
    {
        switch (eAction)
        {
        case Action::Install: return L"Install";
        case Action::TryAgain: return L"Try again";
        case Action::CheckAgain: return L"Check again";
        case Action::ChooseFolder: return L"Choose folder";
        case Action::OpenCommunityUpdatePage: return L"Get the Community Update";
        case Action::ContinueWithPermission: return L"Continue with permission";
        case Action::GetVcRuntime: return L"Get it from Microsoft";
        case Action::SeeSupportedVersions: return L"See supported versions";
        case Action::ReportProblem: return L"Report a problem";
        case Action::OpenGameFolder: return L"Open the game folder";
        case Action::Cancel: return L"Cancel";
        }
        return L"";
    }
}
