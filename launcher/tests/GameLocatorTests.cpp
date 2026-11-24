#include "doctest.h"
#include "GameLocator.h"

#include <string>
#include <vector>

namespace
{
    const std::string kLibraryFolders =
        "\"libraryfolders\"\n"
        "{\n"
        "\t\"0\"\n"
        "\t{\n"
        "\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n"
        "\t\t\"label\"\t\t\"\"\n"
        "\t\t\"apps\"\n"
        "\t\t{\n"
        "\t\t\t\"228980\"\t\t\"123\"\n"
        "\t\t}\n"
        "\t}\n"
        "\t\"1\"\n"
        "\t{\n"
        "\t\t\"path\"\t\t\"E:\\\\Games\\\\Steam Library\"\n"
        "\t\t\"apps\"\n"
        "\t\t{\n"
        "\t\t\t\"6910\"\t\t\"754793921\"\n"
        "\t\t}\n"
        "\t}\n"
        "}\n";

    GameLocator::Candidate Make(const wchar_t* pszPath, bool bGame, bool bCu, bool bTranscended, bool bOverhaul = false)
    {
        GameLocator::Candidate C;
        C.sPath = pszPath;
        C.bHasGame = bGame;
        C.bHasCommunityUpdate = bCu;
        C.bHasTranscended = bTranscended;
        C.bHasOverhaul = bOverhaul;
        return C;
    }
}

TEST_CASE("GameLocator lists every library in Steam's library file, unescaping its paths")
{
    const std::vector<std::string> Libraries = GameLocator::LibraryPaths(kLibraryFolders);
    REQUIRE(Libraries.size() == 2);
    CHECK(Libraries[0] == "C:\\Program Files (x86)\\Steam");
    CHECK(Libraries[1] == "E:\\Games\\Steam Library");
}

TEST_CASE("GameLocator reads the older library file that lists bare paths")
{
    const std::string sOld =
        "\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1234\"\n\t\"ContentStatsID\"\t\t\"-55\"\n"
        "\t\"1\"\t\t\"E:\\\\Games\\\\Steam\"\n}\n";
    const std::vector<std::string> Libraries = GameLocator::LibraryPaths(sOld);
    REQUIRE(Libraries.size() == 1);
    CHECK(Libraries[0] == "E:\\Games\\Steam");
}

TEST_CASE("GameLocator returns no libraries from a damaged or empty file")
{
    CHECK(GameLocator::LibraryPaths("").empty());
    CHECK(GameLocator::LibraryPaths("\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\" \"C:").empty());
    CHECK(GameLocator::LibraryPaths("garbage { } }").empty());
}

TEST_CASE("GameLocator reads the install folder name from an app manifest")
{
    const std::string sAcf =
        "\"AppState\"\n{\n\t\"appid\"\t\t\"6910\"\n\t\"name\"\t\t\"Deus Ex: Game of the Year Edition\"\n"
        "\t\"installdir\"\t\t\"Deus Ex\"\n}\n";
    CHECK(GameLocator::AcfInstallDir(sAcf) == "Deus Ex");
    CHECK(GameLocator::AcfInstallDir("\"AppState\"\n{\n}\n").empty());
}

TEST_CASE("GameLocator ignores comments in Steam's files")
{
    const std::string sAcf = "// written by Steam\n\"AppState\"\n{\n\t\"installdir\"\t\"Deus Ex\" // the folder\n}\n";
    CHECK(GameLocator::AcfInstallDir(sAcf) == "Deus Ex");
}

TEST_CASE("GameLocator ranks a ready install first and drops folders without the game")
{
    const std::vector<GameLocator::Candidate> Ranked = GameLocator::Rank({
        Make(L"C:\\NoGame", false, false, false),
        Make(L"C:\\Plain", true, false, false),
        Make(L"D:\\Ready", true, true, true),
        Make(L"E:\\CuOnly", true, true, false),
    });
    REQUIRE(Ranked.size() == 3);
    CHECK(Ranked[0].sPath == L"D:\\Ready");
    CHECK(Ranked[1].sPath == L"E:\\CuOnly");
    CHECK(Ranked[2].sPath == L"C:\\Plain");
}

TEST_CASE("GameLocator lists one folder once, however its path is spelled")
{
    const std::vector<GameLocator::Candidate> Ranked = GameLocator::Rank({
        Make(L"c:/program files (x86)/steam/steamapps/common/Deus Ex", true, true, true),
        Make(L"C:\\Program Files (x86)\\Steam\\steamapps\\common\\Deus Ex\\", true, true, true),
    });
    REQUIRE(Ranked.size() == 1);
    CHECK(Ranked[0].sPath == L"c:\\program files (x86)\\steam\\steamapps\\common\\Deus Ex");
}

TEST_CASE("GameLocator keeps the first-found order among equally ready installs")
{
    const std::vector<GameLocator::Candidate> Ranked = GameLocator::Rank({
        Make(L"E:\\FoundFirst", true, true, true),
        Make(L"D:\\FoundSecond", true, true, true),
    });
    REQUIRE(Ranked.size() == 2);
    CHECK(Ranked[0].sPath == L"E:\\FoundFirst");
}

TEST_CASE("GameLocator ranks the install that already has the overhaul first, for an update")
{
    const std::vector<GameLocator::Candidate> Ranked = GameLocator::Rank({
        Make(L"E:\\Fresh", true, true, true),
        Make(L"D:\\Installed", true, true, true, true),
    });
    REQUIRE(Ranked.size() == 2);
    CHECK(Ranked[0].sPath == L"D:\\Installed");
}

TEST_CASE("GameLocator accepts the game folder, its System folder or the exe inside it")
{
    const std::vector<std::wstring> FromSystem = GameLocator::PickedCandidates(L"D:\\Games\\Deus Ex\\System");
    REQUIRE(FromSystem.size() >= 2);
    CHECK(FromSystem[0] == L"D:\\Games\\Deus Ex\\System");
    CHECK(FromSystem[1] == L"D:\\Games\\Deus Ex");

    const std::vector<std::wstring> FromExe = GameLocator::PickedCandidates(L"D:\\Games\\Deus Ex\\System\\DeusEx.exe");
    REQUIRE(FromExe.size() == 3);
    CHECK(FromExe[2] == L"D:\\Games\\Deus Ex");

    const std::vector<std::wstring> FromRoot = GameLocator::PickedCandidates(L"D:\\");
    REQUIRE(FromRoot.size() == 1);
    CHECK(FromRoot[0] == L"D:");
}

TEST_CASE("GameLocator normalises slashes and trailing separators")
{
    CHECK(GameLocator::NormalizeFolder(L"c:/games//Deus Ex/") == L"c:\\games\\Deus Ex");
    CHECK(GameLocator::NormalizeFolder(L"\\\\server\\share\\Deus Ex\\") == L"\\\\server\\share\\Deus Ex");
    CHECK(GameLocator::SameFolder(L"C:\\Games\\DEUS EX", L"c:/games/deus ex/"));
    CHECK_FALSE(GameLocator::SameFolder(L"C:\\Games\\Deus Ex", L"C:\\Games\\Deus Ex 2"));
}
