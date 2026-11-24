#include "doctest.h"
#include "InstallManifest.h"

#include <string>
#include <vector>

namespace
{
    const std::string kHashA(64, 'A');
    const std::string kHashB(64, 'B');

    InstallManifest::Manifest Sample()
    {
        InstallManifest::Manifest M;
        M.sVersion = "0.9.0";
        M.sLauncher = "System\\Deus Ex Gamepad Overhaul.exe";
        M.Entries.push_back({InstallManifest::Kind::File, kHashA, "System\\Deus Ex Gamepad Overhaul.exe"});
        M.Entries.push_back({InstallManifest::Kind::Kept, kHashB, "System\\SDL3.dll"});
        M.Entries.push_back({InstallManifest::Kind::Folder, "", "Optional Files\\Gamepad Overhaul"});
        M.Entries.push_back({InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\PadSounds\\A.wav"});
        return M;
    }
}

TEST_CASE("InstallManifest reads back what it writes")
{
    InstallManifest::Manifest Read;
    std::string sError;
    REQUIRE(InstallManifest::Read(InstallManifest::Write(Sample()), Read, sError));
    CHECK(Read.sVersion == "0.9.0");
    CHECK(Read.sLauncher == "System\\Deus Ex Gamepad Overhaul.exe");
    REQUIRE(Read.Entries.size() == 4);
    CHECK(Read.Entries[0].sPath == "System\\Deus Ex Gamepad Overhaul.exe");
    CHECK(Read.Entries[1].eKind == InstallManifest::Kind::Kept);
    CHECK(Read.Entries[2].eKind == InstallManifest::Kind::Folder);
    CHECK(Read.Entries[3].eKind == InstallManifest::Kind::Backup);
    CHECK(Read.Entries[3].sHash == kHashB);
}

TEST_CASE("InstallManifest refuses any path that could reach outside the game folder")
{
    for (const char* pszPath : {"..\\Windows\\x.dll", "System\\..\\..\\x", "C:\\Windows\\x.dll", "\\x", "/x",
                                "\\\\server\\share\\x", "System\\x:stream", ""})
    {
        InstallManifest::Manifest M;
        M.sVersion = "1";
        M.Entries.push_back({InstallManifest::Kind::File, kHashA, pszPath});
        InstallManifest::Manifest Read;
        std::string sError;
        INFO(pszPath);
        CHECK_FALSE(InstallManifest::Read(InstallManifest::Write(M), Read, sError));
    }
}

TEST_CASE("InstallManifest refuses a launcher path outside the game folder")
{
    InstallManifest::Manifest Read;
    std::string sError;
    CHECK_FALSE(InstallManifest::Read("DXGO-INSTALL 1\r\nversion=1\r\nlauncher=..\\evil.exe\r\n", Read, sError));
}

TEST_CASE("InstallManifest refuses a backup kept anywhere but Setup's backup folder")
{
    InstallManifest::Manifest M;
    M.sVersion = "1";
    M.Entries.push_back({InstallManifest::Kind::Backup, kHashA, "System\\DeusEx.u"});
    InstallManifest::Manifest Read;
    std::string sError;
    CHECK_FALSE(InstallManifest::Read(InstallManifest::Write(M), Read, sError));
}

TEST_CASE("InstallManifest refuses a file that is not one of its manifests")
{
    InstallManifest::Manifest Read;
    std::string sError;
    CHECK_FALSE(InstallManifest::Read("", Read, sError));
    CHECK_FALSE(InstallManifest::Read("hello\r\n", Read, sError));
    CHECK_FALSE(InstallManifest::Read("DXGO-INSTALL 1\r\nversion=1\r\nnot a line\r\n", Read, sError));
    CHECK_FALSE(InstallManifest::Read("DXGO-INSTALL 1\r\nversion=1\r\nZZ file System\\x\r\n", Read, sError));
}

TEST_CASE("InstallManifest deletes only an installed file nobody changed")
{
    const InstallManifest::Entry Ours = {InstallManifest::Kind::File, kHashA, "System\\x"};
    CHECK(InstallManifest::Decide(Ours, {true, kHashA}) == InstallManifest::Action::Delete);
    CHECK(InstallManifest::Decide(Ours, {true, std::string(64, 'a')}) == InstallManifest::Action::Delete);
    CHECK(InstallManifest::Decide(Ours, {true, kHashB}) == InstallManifest::Action::KeepChanged);
    CHECK(InstallManifest::Decide(Ours, {false, ""}) == InstallManifest::Action::AlreadyGone);
}

TEST_CASE("InstallManifest treats a file it can't read as in use, never as gone")
{
    const InstallManifest::Entry Ours = {InstallManifest::Kind::File, kHashA, "System\\x"};
    InstallManifest::FileState Locked;
    Locked.bExists = true;
    Locked.bReadable = false;
    CHECK(InstallManifest::Decide(Ours, Locked) == InstallManifest::Action::InUse);

    InstallManifest::Manifest M;
    M.Entries = {{InstallManifest::Kind::File, kHashA, "System\\SDL3.dll"},
                 {InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\SDL3.dll"}};
    const std::vector<InstallManifest::PlannedStep> Steps = InstallManifest::PlanUninstall(M, [](const std::string& sPath)
    {
        InstallManifest::FileState S;
        S.bExists = true;
        S.bReadable = sPath != "System\\SDL3.dll";
        S.sHash = kHashB;
        return S;
    });
    REQUIRE_FALSE(Steps.empty());
    CHECK(Steps[0].eStep == InstallManifest::Step::InUse);
    for (const InstallManifest::PlannedStep& S : Steps)
        CHECK(S.eStep != InstallManifest::Step::RestoreBackup); //its replacement is still there
}

TEST_CASE("InstallManifest never deletes a file that was there before the install")
{
    const InstallManifest::Entry Kept = {InstallManifest::Kind::Kept, kHashB, "System\\SDL3.dll"};
    CHECK(InstallManifest::Decide(Kept, {true, kHashB}) == InstallManifest::Action::KeepNotOurs);
}

TEST_CASE("InstallManifest lists the files an update no longer installs")
{
    InstallManifest::Manifest Old = Sample();
    Old.Entries.push_back({InstallManifest::Kind::File, kHashA, "System\\Old Name.int"});
    InstallManifest::Manifest New = Sample();
    New.Entries[0].sHash = kHashB; //same file, new contents: not dropped
    const std::vector<InstallManifest::Entry> Dropped = InstallManifest::Dropped(Old, New);
    REQUIRE(Dropped.size() == 1);
    CHECK(Dropped[0].sPath == "System\\Old Name.int");
}

namespace
{
    struct CFiles
    {
        std::vector<std::pair<std::string, std::string>> Present; //path, hash

        InstallManifest::FileState operator()(const std::string& sPath) const
        {
            for (const auto& P : Present)
                if (P.first == sPath)
                    return {true, P.second};
            return {false, ""};
        }
    };

    std::vector<std::string> Describe(const std::vector<InstallManifest::PlannedStep>& Steps)
    {
        std::vector<std::string> Out;
        for (const InstallManifest::PlannedStep& S : Steps)
        {
            const char* pszStep = S.eStep == InstallManifest::Step::DeleteFile        ? "delete "
                                  : S.eStep == InstallManifest::Step::RestoreBackup   ? "restore "
                                  : S.eStep == InstallManifest::Step::RemoveFolder    ? "rmdir "
                                  : S.eStep == InstallManifest::Step::KeepChanged     ? "keep-changed "
                                  : S.eStep == InstallManifest::Step::KeepNotOurs     ? "keep-not-ours "
                                                                                      : "gone ";
            Out.push_back(pszStep + S.sPath + (S.sFrom.empty() ? "" : " <- " + S.sFrom));
        }
        return Out;
    }
}

TEST_CASE("InstallManifest keeps a backup of a file it replaced under its own folder")
{
    CHECK(InstallManifest::BackupPathFor("System\\SDL3.dll") == "Gamepad Overhaul\\backup\\System\\SDL3.dll");
}

TEST_CASE("InstallManifest plans an uninstall: files, then restored backups, then folders deepest first")
{
    InstallManifest::Manifest M;
    M.Entries = {
        {InstallManifest::Kind::Folder, "", "Optional Files\\Gamepad Overhaul"},
        {InstallManifest::Kind::Folder, "", "System\\PadSounds"},
        {InstallManifest::Kind::Folder, "", "System\\PadSounds\\Deep"},
        {InstallManifest::Kind::File, kHashA, "Optional Files\\Gamepad Overhaul\\DeusEx.u"},
        {InstallManifest::Kind::File, kHashA, "System\\SDL3.dll"},
        {InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\SDL3.dll"},
        {InstallManifest::Kind::Kept, kHashB, "System\\hapticsprobe.exe"},
    };
    CFiles Files;
    Files.Present = {{"Optional Files\\Gamepad Overhaul\\DeusEx.u", kHashA}, {"System\\SDL3.dll", kHashA},
                     {"Gamepad Overhaul\\backup\\System\\SDL3.dll", kHashB}, {"System\\hapticsprobe.exe", kHashB}};
    const std::vector<std::string> Steps = Describe(InstallManifest::PlanUninstall(M, Files));
    const std::vector<std::string> Expected = {
        "delete Optional Files\\Gamepad Overhaul\\DeusEx.u",
        "delete System\\SDL3.dll",
        "keep-not-ours System\\hapticsprobe.exe",
        "restore System\\SDL3.dll <- Gamepad Overhaul\\backup\\System\\SDL3.dll",
        "rmdir System\\PadSounds\\Deep",
        "rmdir Gamepad Overhaul\\backup\\System",
        "rmdir Optional Files\\Gamepad Overhaul",
        "rmdir System\\PadSounds",
        "rmdir Gamepad Overhaul\\backup",
    };
    CHECK(Steps == Expected);
}

TEST_CASE("InstallManifest leaves a changed file and its backup alone")
{
    InstallManifest::Manifest M;
    M.Entries = {
        {InstallManifest::Kind::File, kHashA, "System\\SDL3.dll"},
        {InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\SDL3.dll"},
    };
    CFiles Files;
    Files.Present = {{"System\\SDL3.dll", std::string(64, 'C')}, {"Gamepad Overhaul\\backup\\System\\SDL3.dll", kHashB}};
    const std::vector<std::string> Steps = Describe(InstallManifest::PlanUninstall(M, Files));
    CHECK(Steps == std::vector<std::string>{"keep-changed System\\SDL3.dll", "rmdir Gamepad Overhaul\\backup\\System",
                                            "rmdir Gamepad Overhaul\\backup"});
}

TEST_CASE("InstallManifest restores a backup even when its replacement was already deleted")
{
    InstallManifest::Manifest M;
    M.Entries = {
        {InstallManifest::Kind::File, kHashA, "System\\SDL3.dll"},
        {InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\SDL3.dll"},
    };
    CFiles Files;
    Files.Present = {{"Gamepad Overhaul\\backup\\System\\SDL3.dll", kHashB}};
    const std::vector<std::string> Steps = Describe(InstallManifest::PlanUninstall(M, Files));
    REQUIRE(Steps.size() >= 2);
    CHECK(Steps[0] == "gone System\\SDL3.dll");
    CHECK(Steps[1] == "restore System\\SDL3.dll <- Gamepad Overhaul\\backup\\System\\SDL3.dll");
}

TEST_CASE("InstallManifest keeps only what an interrupted uninstall still has to do")
{
    InstallManifest::Manifest M;
    M.sVersion = "1.0";
    M.sLauncher = "System\\L.exe";
    M.Entries = {
        {InstallManifest::Kind::Folder, "", "Optional Files\\Gamepad Overhaul"},
        {InstallManifest::Kind::File, kHashA, "Optional Files\\Gamepad Overhaul\\DeusEx.u"},
        {InstallManifest::Kind::File, kHashA, "System\\L.exe"},
        {InstallManifest::Kind::File, kHashA, "System\\SDL3.dll"},
        {InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\SDL3.dll"},
        {InstallManifest::Kind::Kept, kHashB, "System\\hapticsprobe.exe"},
    };
    //The launcher was in use, and SDL3.dll's original couldn't be moved back.
    const InstallManifest::Manifest Left = InstallManifest::Leftover(M, {"system\\l.exe", "System\\SDL3.dll"});
    CHECK(Left.sVersion == "1.0");
    CHECK(Left.sLauncher == "System\\L.exe");
    REQUIRE(Left.Entries.size() == 4);
    CHECK(Left.Entries[0].eKind == InstallManifest::Kind::Folder);
    CHECK(Left.Entries[1].sPath == "System\\L.exe");
    CHECK(Left.Entries[2].sPath == "System\\SDL3.dll");
    CHECK(Left.Entries[3].eKind == InstallManifest::Kind::Backup);
}

TEST_CASE("InstallManifest keeps a changed file and its backup listed, so the next run reports it")
{
    InstallManifest::Manifest M;
    M.Entries = {
        {InstallManifest::Kind::File, kHashA, "System\\L.exe"},
        {InstallManifest::Kind::File, kHashA, "System\\SDL3.dll"},
        {InstallManifest::Kind::Backup, kHashB, "Gamepad Overhaul\\backup\\System\\SDL3.dll"},
    };
    //L.exe was in use; SDL3.dll was changed since the install and is left, with its backup.
    const InstallManifest::Manifest Left = InstallManifest::Leftover(M, {"System\\L.exe", "System\\SDL3.dll"});
    REQUIRE(Left.Entries.size() == 3);
    CHECK(Left.Entries[1].sPath == "System\\SDL3.dll");
    CHECK(Left.Entries[2].eKind == InstallManifest::Kind::Backup);
}

TEST_CASE("InstallManifest leaves nothing to do after a complete uninstall")
{
    CHECK(InstallManifest::Leftover(Sample(), {}).Entries.size() == 1); //only the folder, removed if empty
}

TEST_CASE("InstallManifest matches paths without regard to case, as Windows does")
{
    InstallManifest::Manifest Old;
    Old.Entries.push_back({InstallManifest::Kind::File, kHashA, "System\\PadSounds\\A.wav"});
    InstallManifest::Manifest New;
    New.Entries.push_back({InstallManifest::Kind::File, kHashA, "system\\padsounds\\a.WAV"});
    CHECK(InstallManifest::Dropped(Old, New).empty());
}
