#include "doctest.h"
#include "IniEdit.h"

#include <string>
#include <vector>

namespace
{
    const std::string kGameIni =
        "[URL]\r\n"
        "Protocol=deusex\r\n"
        "\r\n"
        "[Core.System]\r\n"
        "PurgeCacheDays=30\r\n"
        "SavePath=..\\Save\r\n"
        "Paths=..\\Optional Files\\Transcended\\*.u\r\n"
        "Paths=..\\System\\*.u\r\n"
        "Paths=..\\Maps\\*.dx\r\n"
        "\r\n"
        "[DeusExe]\r\n"
        "RawInput=True\r\n"
        "SubtitleFix=True\r\n"
        "\r\n"
        "[Editor.EditorEngine]\r\n"
        "EditPackages=Core\r\n"
        "EditPackages=DeusEx\r\n"
        "EditPackages=RF\r\n";

    const std::string kOurs = "..\\Optional Files\\Gamepad Overhaul\\*.u";
}

TEST_CASE("IniEdit puts the overhaul's folder first on the game's package paths")
{
    const IniEdit::Result Res = IniEdit::ForGame(kGameIni, kOurs);
    INFO(Res.sError);
    REQUIRE(Res.bOk);
    CHECK(Res.sText.find("SavePath=..\\Save\r\n"
                         "Paths=..\\Optional Files\\Gamepad Overhaul\\*.u\r\n"
                         "Paths=..\\Optional Files\\Transcended\\*.u\r\n") != std::string::npos);
}

TEST_CASE("IniEdit turns the subtitle fix off and leaves every other line as it was")
{
    const IniEdit::Result Res = IniEdit::ForGame(kGameIni, kOurs);
    REQUIRE(Res.bOk);
    std::string sExpected = kGameIni;
    sExpected.replace(sExpected.find("SubtitleFix=True"), 16, "SubtitleFix=False");
    sExpected.insert(sExpected.find("Paths=..\\Optional Files\\Transcended"), "Paths=" + kOurs + "\r\n");
    CHECK(Res.sText == sExpected);
}

TEST_CASE("IniEdit gives the same result when run twice, as a repair does")
{
    const IniEdit::Result Once = IniEdit::ForGame(kGameIni, kOurs);
    REQUIRE(Once.bOk);
    const IniEdit::Result Twice = IniEdit::ForGame(Once.sText, kOurs);
    REQUIRE(Twice.bOk);
    CHECK(Twice.sText == Once.sText);
}

TEST_CASE("IniEdit moves an existing copy of the overhaul's path to the front")
{
    std::string sIni = kGameIni;
    sIni.insert(sIni.find("Paths=..\\Maps"), "PATHS=" + kOurs + "\r\n");
    const IniEdit::Result Res = IniEdit::ForGame(sIni, kOurs);
    REQUIRE(Res.bOk);
    CHECK(Res.sText.find("Paths=" + kOurs + "\r\nPaths=..\\Optional Files\\Transcended") != std::string::npos);
    CHECK(Res.sText.find("PATHS=") == std::string::npos);
}

TEST_CASE("IniEdit adds the subtitle setting when its key or its section is missing")
{
    std::string sNoKey = kGameIni;
    sNoKey.erase(sNoKey.find("SubtitleFix=True\r\n"), 18);
    const IniEdit::Result NoKey = IniEdit::ForGame(sNoKey, kOurs);
    REQUIRE(NoKey.bOk);
    CHECK(NoKey.sText.find("[DeusExe]\r\nSubtitleFix=False\r\nRawInput=True\r\n") != std::string::npos);

    std::string sNoSection = kGameIni;
    sNoSection.erase(sNoSection.find("[DeusExe]"), sNoSection.find("[Editor") - sNoSection.find("[DeusExe]"));
    const IniEdit::Result NoSection = IniEdit::ForGame(sNoSection, kOurs);
    REQUIRE(NoSection.bOk);
    CHECK(NoSection.sText.find("[DeusExe]\r\nSubtitleFix=False\r\n") != std::string::npos);
}

TEST_CASE("IniEdit keeps LF line endings in an ini that uses them")
{
    std::string sLf;
    for (const char c : kGameIni)
        if (c != '\r')
            sLf += c;
    const IniEdit::Result Res = IniEdit::ForGame(sLf, kOurs);
    REQUIRE(Res.bOk);
    CHECK(Res.sText.find('\r') == std::string::npos);
    CHECK(Res.sText.find("Paths=" + kOurs + "\nPaths=..\\Optional Files\\Transcended") != std::string::npos);
}

TEST_CASE("IniEdit refuses a file with no package paths, so a wrong file is never seeded")
{
    CHECK_FALSE(IniEdit::ForGame("[URL]\r\nProtocol=deusex\r\n", kOurs).bOk);
    CHECK_FALSE(IniEdit::ForGame("", kOurs).bOk);
}

TEST_CASE("IniEdit names the package of the renderer an ini asks for")
{
    const std::string sIni = "[Engine.Engine]\r\nGameRenderDevice=PathTracerDrv.PathTracerRenderDevice\r\n"
                             "WindowedRenderDevice=SoftDrv.SoftwareRenderDevice\r\n[Core.System]\r\nPaths=..\\System\\*.u\r\n";
    CHECK(IniEdit::RenderDevicePackage(sIni) == "PathTracerDrv");
    CHECK(IniEdit::RenderDevicePackage("[Engine.Engine]\nGameRenderDevice=D3D9Drv.D3D9RenderDevice\n") == "D3D9Drv");
    CHECK(IniEdit::RenderDevicePackage("[Other]\nGameRenderDevice=D3D9Drv.D3D9RenderDevice\n").empty());
    CHECK(IniEdit::RenderDevicePackage(kGameIni).empty());
}

TEST_CASE("IniEdit writes the build's paths in place of every Paths line, as merge/build.py does")
{
    const std::vector<std::string> Paths = {"..\\System\\*.u", "..\\deps\\*.u"};
    std::string sIni = kGameIni;
    sIni.insert(sIni.find("Paths=..\\Maps"), ";Paths=..\\Commented\\*.u\r\n");
    const IniEdit::Result Res = IniEdit::ForBuild(sIni, Paths);
    INFO(Res.sError);
    REQUIRE(Res.bOk);
    CHECK(Res.sText.find("SavePath=..\\Save\r\nPaths=..\\System\\*.u\r\nPaths=..\\deps\\*.u\r\n\r\n[DeusExe]") !=
          std::string::npos);
    CHECK(Res.sText.find("Transcended\\*.u") == std::string::npos);
    CHECK(Res.sText.find("Commented") == std::string::npos);
}

TEST_CASE("IniEdit compiles TranscendedModels ahead of DeusEx")
{
    const IniEdit::Result Res = IniEdit::ForBuild(kGameIni, {"..\\System\\*.u"});
    REQUIRE(Res.bOk);
    CHECK(Res.sText.find("EditPackages=Core\r\nEditPackages=TranscendedModels\r\nEditPackages=DeusEx\r\nEditPackages=RF\r\n") !=
          std::string::npos);
}

TEST_CASE("IniEdit refuses a build ini without an EditPackages=DeusEx line")
{
    std::string sIni = kGameIni;
    sIni.erase(sIni.find("EditPackages=DeusEx\r\n"), 21);
    CHECK_FALSE(IniEdit::ForBuild(sIni, {"..\\System\\*.u"}).bOk);
}
