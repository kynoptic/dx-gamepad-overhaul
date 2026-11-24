#include "doctest.h"
#include "SetupFindings.h"

#include <algorithm>
#include <cwctype>
#include <string>
#include <vector>

using SetupFindings::Action;
using SetupFindings::Id;
using SetupFindings::Tier;

namespace
{
    SetupFindings::Params SampleParams()
    {
        SetupFindings::Params P;
        P.sGameFolder = L"D:\\Games\\Deus Ex";
        P.sDrive = L"D:";
        P.NeededMb = 400;
        P.FreeMb = 120;
        P.sLauncherPath = L"D:\\Games\\Deus Ex\\System\\Deus Ex Gamepad Overhaul.exe";
        P.ChangedFiles = 2;
        P.LeftFiles = 3;
        return P;
    }

    std::wstring Lower(std::wstring s)
    {
        for (wchar_t& c : s)
            c = static_cast<wchar_t>(std::towlower(c));
        return s;
    }

    bool Has(const std::vector<Id>& Ids, Id eId)
    {
        return std::find(Ids.begin(), Ids.end(), eId) != Ids.end();
    }

    SetupFindings::Facts Ready()
    {
        SetupFindings::Facts F;
        F.bGameFound = true;
        F.bHasCommunityUpdate = true;
        F.bHasTranscended = true;
        F.bTranscendedOriginalFound = true;
        F.FreeMb = 5000;
        F.NeededMb = 400;
        return F;
    }
}

TEST_CASE("Every Setup message says what happened, whether the game changed, and what to do next")
{
    for (int i = 0; i < static_cast<int>(Id::Count); ++i)
    {
        const SetupFindings::Message M = SetupFindings::Describe(static_cast<Id>(i), SampleParams());
        INFO("message " << i);
        CHECK(static_cast<int>(M.eId) == i);
        CHECK(M.eTier == SetupFindings::TierOf(M.eId));
        CHECK_FALSE(M.sTitle.empty());
        CHECK_FALSE(M.sBody.empty());
        CHECK_FALSE(M.sGameState.empty());
        CHECK(M.sBody.size() <= 320);
        if (M.eTier != Tier::Note)
            CHECK_FALSE(M.Actions.empty());
    }
}

TEST_CASE("A stop never offers Install, and a warning always defaults to it")
{
    for (int i = 0; i < static_cast<int>(Id::Count); ++i)
    {
        const SetupFindings::Message M = SetupFindings::Describe(static_cast<Id>(i), SampleParams());
        INFO("message " << i);
        const bool bOffersInstall = std::find(M.Actions.begin(), M.Actions.end(), Action::Install) != M.Actions.end();
        if (M.eTier == Tier::Stop)
            CHECK_FALSE(bOffersInstall);
        if (M.eTier == Tier::Warn)
        {
            REQUIRE_FALSE(M.Actions.empty());
            CHECK(M.Actions.front() == Action::Install);
            CHECK(Lower(M.sGameState).find(L"uninstall") != std::wstring::npos);
        }
    }
}

TEST_CASE("Setup messages use no technical words a player would have to look up")
{
    const wchar_t* const Jargon[] = {L"hash", L"sha", L"ucc", L"htk", L".u ", L".dll", L"exit code", L"0x",
                                     L"error", L"exception", L"package", L"checksum", L"{", L"}"};
    for (int i = 0; i < static_cast<int>(Id::Count); ++i)
    {
        const SetupFindings::Message M = SetupFindings::Describe(static_cast<Id>(i), SampleParams());
        const std::wstring sText = Lower(M.sTitle + L" " + M.sBody + L" " + M.sGameState);
        for (const wchar_t* pszWord : Jargon)
        {
            INFO("message " << i);
            CHECK(sText.find(pszWord) == std::wstring::npos);
        }
    }
}

TEST_CASE("Setup messages fill in the values they name")
{
    const SetupFindings::Params P = SampleParams();
    const SetupFindings::Message Space = SetupFindings::Describe(Id::LowDiskSpace, P);
    CHECK(Space.sBody.find(L"400 MB") != std::wstring::npos);
    CHECK(Space.sBody.find(L"120 MB") != std::wstring::npos);
    CHECK(Space.sBody.find(L"D:") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::ShortcutFailed, P).sBody.find(P.sLauncherPath) != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::CantWrite, P).sBody.find(P.sGameFolder) != std::wstring::npos);
    //Changed files and files left are counted apart, so one page can report both.
    CHECK(SetupFindings::Describe(Id::ChangedFilesKept, P).sBody.find(L"2 files") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::InstallNotRestored, P).sBody.find(L"3 files") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::UninstallIncomplete, P).sBody.find(L"3 files") != std::wstring::npos);
}

TEST_CASE("Setup says a file in the singular when there is one")
{
    SetupFindings::Params P = SampleParams();
    P.LeftFiles = 1;
    P.ChangedFiles = 1;
    CHECK(SetupFindings::Describe(Id::InstallNotRestored, P).sBody.find(L"1 file couldn't be put back as it was") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::UninstallIncomplete, P).sBody.find(L"1 file was in use") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::ChangedFilesKept, P).sBody.find(L"1 file was changed") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::InstallLeftovers, P).sBody.find(L"1 file with \".dxgo-old\" added to its name") != std::wstring::npos);
}

TEST_CASE("Setup says an earlier install's set-aside files stopped it, that nothing was installed, and what to do")
{
    const SetupFindings::Message M = SetupFindings::Describe(Id::InstallLeftovers, SampleParams());
    CHECK(M.eTier == Tier::Stop);
    CHECK(M.sBody.find(L"3 files with \".dxgo-old\" added to their names") != std::wstring::npos);
    CHECK(M.sBody.find(L"installed nothing") != std::wstring::npos);
    CHECK(M.sBody.find(L"Move them out of the game folder, keeping them") != std::wstring::npos);
    CHECK(M.sGameState.find(L"Nothing was installed") != std::wstring::npos);
    REQUIRE_FALSE(M.Actions.empty());
    CHECK(M.Actions.front() == Action::OpenGameFolder);
}

TEST_CASE("Only a clean rollback tells the player the game is as it was")
{
    CHECK(SetupFindings::Describe(Id::InstallFailed, SampleParams()).sGameState.find(L"exactly as it was") != std::wstring::npos);
    CHECK(SetupFindings::Describe(Id::InstallNotRestored, SampleParams()).sGameState.find(L"as it was") == std::wstring::npos);
}

TEST_CASE("Every action has a button label")
{
    for (const Action eAction : {Action::Install, Action::TryAgain, Action::CheckAgain, Action::ChooseFolder,
                                 Action::OpenCommunityUpdatePage, Action::ContinueWithPermission, Action::GetVcRuntime,
                                 Action::SeeSupportedVersions, Action::ReportProblem, Action::OpenGameFolder, Action::Cancel})
    {
        const wchar_t* pszLabel = SetupFindings::ActionLabel(eAction);
        REQUIRE(pszLabel != nullptr);
        CHECK(std::wstring(pszLabel).size() > 1);
    }
}

TEST_CASE("Setup finds nothing to say about a ready install")
{
    CHECK(SetupFindings::Evaluate(Ready()).empty());
}

TEST_CASE("Setup reports only the first missing piece when the rest depends on it")
{
    SetupFindings::Facts NoGame;
    const std::vector<Id> A = SetupFindings::Evaluate(NoGame);
    REQUIRE(A.size() == 1);
    CHECK(A[0] == Id::GameNotFound);

    SetupFindings::Facts NoCu = Ready();
    NoCu.bHasCommunityUpdate = false;
    NoCu.bHasTranscended = false;
    NoCu.bGameRunning = true;
    const std::vector<Id> B = SetupFindings::Evaluate(NoCu);
    REQUIRE(B.size() == 1);
    CHECK(B[0] == Id::NoCommunityUpdate);

    SetupFindings::Facts NoTr = Ready();
    NoTr.bHasTranscended = false;
    const std::vector<Id> C = SetupFindings::Evaluate(NoTr);
    REQUIRE(C.size() == 1);
    CHECK(C[0] == Id::NoTranscended);
}

TEST_CASE("Setup warns about a different Transcended rather than stopping")
{
    SetupFindings::Facts F = Ready();
    F.bTranscendedOriginalFound = false;
    const std::vector<Id> Ids = SetupFindings::Evaluate(F);
    REQUIRE(Ids.size() == 1);
    CHECK(Ids[0] == Id::TranscendedDiffers);
    CHECK(SetupFindings::TierOf(Ids[0]) == Tier::Warn);
}

TEST_CASE("Setup stops when a hand install replaced Transcended's file and no original is left")
{
    SetupFindings::Facts F = Ready();
    F.bTranscendedOriginalFound = false;
    F.bTranscendedIsOverhaul = true;
    const std::vector<Id> Ids = SetupFindings::Evaluate(F);
    CHECK(Has(Ids, Id::TranscendedReplaced));
    CHECK_FALSE(Has(Ids, Id::TranscendedDiffers));

    F.bTranscendedOriginalFound = true; //the original was kept beside it: build from that, quietly
    CHECK(SetupFindings::Evaluate(F).empty());
}

TEST_CASE("Setup lists every stop that applies together, stops before warnings")
{
    SetupFindings::Facts F = Ready();
    F.bGameRunning = true;
    F.bCanWrite = false;
    F.FreeMb = 10;
    F.bVcRuntimeOk = false;
    F.bFrameworkMatches = false;
    const std::vector<Id> Ids = SetupFindings::Evaluate(F);
    REQUIRE(Ids.size() == 5);
    for (size_t i = 0; i < 3; ++i)
        CHECK(SetupFindings::TierOf(Ids[i]) == Tier::Stop);
    CHECK(Has(Ids, Id::GameRunning));
    CHECK(Has(Ids, Id::CantWrite));
    CHECK(Has(Ids, Id::LowDiskSpace));
    CHECK(Has(Ids, Id::NoVcRuntime));
    CHECK(Has(Ids, Id::FrameworkDiffers));
}
