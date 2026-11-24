#include "doctest.h"
#include "UnrealPackage.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

// A synthetic package builder, ported from tools/test_extract_game_sounds.py
// so both readers are tested against the same layout.
namespace
{
    std::string Compact(int32_t iValue)
    {
        const bool bNegative = iValue < 0;
        uint32_t u = static_cast<uint32_t>(bNegative ? -static_cast<int64_t>(iValue) : iValue);
        std::string s(1, static_cast<char>((bNegative ? 0x80 : 0) | (u & 0x3F) | (u >= 0x40 ? 0x40 : 0)));
        u >>= 6;
        while (u)
        {
            s += static_cast<char>((u & 0x7F) | (u >= 0x80 ? 0x80 : 0));
            u >>= 7;
        }
        return s;
    }

    std::string U32(uint32_t u)
    {
        return std::string{static_cast<char>(u & 0xFF), static_cast<char>((u >> 8) & 0xFF),
                           static_cast<char>((u >> 16) & 0xFF), static_cast<char>((u >> 24) & 0xFF)};
    }

    std::string U16(uint16_t u)
    {
        return std::string{static_cast<char>(u & 0xFF), static_cast<char>(u >> 8)};
    }

    std::string Riff(const std::string& sFrames = std::string("\x01\x00\xff\x7f", 4))
    {
        const std::string sFmt = "fmt " + U32(16) + U16(1) + U16(1) + U32(22050) + U32(44100) + U16(2) + U16(16);
        const std::string sData = "data" + U32(static_cast<uint32_t>(sFrames.size())) + sFrames;
        const std::string sBody = "WAVE" + sFmt + sData;
        return "RIFF" + U32(static_cast<uint32_t>(sBody.size())) + sBody;
    }

    struct ExportSpec
    {
        int32_t iClass;
        int32_t iOuter;
        std::string sName;
        std::string sBody; //empty: no serialized data
    };

    // A version-68 package with a GUID: Group 'Weapons', Sound 'Weapons.Bang',
    // a Texture 'Pic' whose bytes hold a whole wave, and two classes.
    std::string Package(const std::string& sSound, uint16_t uVersion = 68)
    {
        const std::vector<std::string> Names = {"None", "Core", "Engine", "Package", "Sound", "Texture",
                                                "Weapons", "Bang", "Pic", "Class", "PadHaptics", "PadSound"};
        std::map<std::string, int32_t> Ix;
        for (size_t i = 0; i < Names.size(); ++i)
            Ix[Names[i]] = static_cast<int32_t>(i);
        std::string sNameTable;
        for (const std::string& sName : Names)
            sNameTable += Compact(static_cast<int32_t>(sName.size() + 1)) + sName + '\0' + U32(0);
        struct ImportSpec { const char* pszClassPackage; const char* pszClassName; const char* pszName; };
        const ImportSpec Imports[] = {{"Core", "Package", "Package"}, {"Core", "Class", "Sound"}, {"Core", "Class", "Texture"}};
        std::string sImportTable;
        for (const ImportSpec& Imp : Imports)
            sImportTable += Compact(Ix[Imp.pszClassPackage]) + Compact(Ix[Imp.pszClassName]) + U32(0) + Compact(Ix[Imp.pszName]);
        //The sound's data: an empty property list, a file-type name, a skip offset, a size, then the wave.
        const std::string sSoundBody = Compact(Ix["None"]) + Compact(Ix["None"]) + U32(0) +
                                       Compact(static_cast<int32_t>(sSound.size())) + sSound;
        const std::vector<ExportSpec> Exports = {
            {-1, 0, "Weapons", ""}, {-2, 1, "Bang", sSoundBody}, {-3, 0, "Pic", Riff()},
            {0, 0, "PadHaptics", "classdata"}, {0, 0, "PadSound", "classdata"}};
        const size_t HeaderSize = 36 + 16 + 4 + 8; //fixed fields, GUID, one generation
        std::string sData;
        std::vector<std::pair<int32_t, int32_t>> Placed; //size, offset
        for (const ExportSpec& Exp : Exports)
        {
            Placed.emplace_back(static_cast<int32_t>(Exp.sBody.size()), static_cast<int32_t>(HeaderSize + sData.size()));
            sData += Exp.sBody;
        }
        const uint32_t NameOffset = static_cast<uint32_t>(HeaderSize + sData.size());
        const uint32_t ImportOffset = NameOffset + static_cast<uint32_t>(sNameTable.size());
        const uint32_t ExportOffset = ImportOffset + static_cast<uint32_t>(sImportTable.size());
        std::string sExportTable;
        for (size_t i = 0; i < Exports.size(); ++i)
        {
            sExportTable += Compact(Exports[i].iClass) + Compact(0) + U32(static_cast<uint32_t>(Exports[i].iOuter)) +
                            Compact(Ix[Exports[i].sName]) + U32(0) + Compact(Placed[i].first) +
                            (Placed[i].first ? Compact(Placed[i].second) : std::string());
        }
        std::string sGuid;
        for (int i = 0; i < 16; ++i)
            sGuid += static_cast<char>(0xA0 + i);
        const std::string sHeader = U32(0x9E2A83C1) + U16(uVersion) + U16(0) + U32(0) +
                                    U32(static_cast<uint32_t>(Names.size())) + U32(NameOffset) +
                                    U32(static_cast<uint32_t>(Exports.size())) + U32(ExportOffset) +
                                    U32(static_cast<uint32_t>(sizeof(Imports) / sizeof(Imports[0]))) + U32(ImportOffset) +
                                    sGuid + U32(1) + U32(static_cast<uint32_t>(Exports.size())) +
                                    U32(static_cast<uint32_t>(Names.size()));
        return sHeader + sData + sNameTable + sImportTable + sExportTable;
    }
}

TEST_CASE("UnrealPackage reads compact indexes across byte boundaries")
{
    for (const int32_t iValue : {0, 1, 63, 64, 127, 128, 8191, 8192, 1 << 20, -1, -64, -100000})
    {
        int32_t iOut = 12345;
        size_t Pos = 0;
        CHECK(UnrealPackage::ReadCompact(Compact(iValue), Pos, iOut));
        CHECK(iOut == iValue);
        CHECK(Pos == Compact(iValue).size());
    }
}

TEST_CASE("UnrealPackage reads the tables of a version-68 package")
{
    const UnrealPackage::Package Pkg = UnrealPackage::Parse(Package(Riff()));
    INFO(Pkg.sError);
    REQUIRE(Pkg.bOk);
    CHECK(Pkg.uVersion == 68);
    CHECK(Pkg.Names.size() == 12);
    CHECK(Pkg.Imports.size() == 3);
    REQUIRE(Pkg.Exports.size() == 5);
    CHECK(Pkg.Exports[1].sName == "Bang");
    CHECK(UnrealPackage::ClassName(Pkg, Pkg.Exports[1].iClass) == "Sound");
    CHECK(UnrealPackage::ClassName(Pkg, Pkg.Exports[0].iClass) == "Package");
}

TEST_CASE("UnrealPackage counts class exports the way merge/build.py does")
{
    const UnrealPackage::Package Pkg = UnrealPackage::Parse(Package(Riff()));
    REQUIRE(Pkg.bOk);
    CHECK(UnrealPackage::CountClasses(Pkg) == 2);
}

TEST_CASE("UnrealPackage names a sound by its group and returns its wave whole")
{
    const std::string sWave = Riff();
    const std::string sData = Package(sWave);
    const UnrealPackage::Package Pkg = UnrealPackage::Parse(sData);
    REQUIRE(Pkg.bOk);
    const std::vector<UnrealPackage::Sound> Sounds = UnrealPackage::Sounds(Pkg, sData);
    REQUIRE(Sounds.size() == 1);
    CHECK(Sounds[0].sPath == "Weapons.Bang");
    CHECK(sData.substr(Sounds[0].Offset, Sounds[0].Size) == sWave);
}

TEST_CASE("UnrealPackage cuts a sound whose RIFF size runs past its export at the export's end")
{
    std::string sWave = Riff();
    sWave[4] = '\x7F'; //a size field far larger than the data
    const std::string sData = Package(sWave);
    const UnrealPackage::Package Pkg = UnrealPackage::Parse(sData);
    REQUIRE(Pkg.bOk);
    const std::vector<UnrealPackage::Sound> Sounds = UnrealPackage::Sounds(Pkg, sData);
    REQUIRE(Sounds.size() == 1);
    CHECK(sData.substr(Sounds[0].Offset, Sounds[0].Size) == sWave);
}

TEST_CASE("UnrealPackage skips a sound with no wave of its own even when a later export holds one")
{
    //The sound's data is not a RIFF wave (Deus Ex stores one sound as MP3);
    //the texture right after it holds a whole wave.
    const std::string sData = Package("ID3 not a wave");
    const UnrealPackage::Package Pkg = UnrealPackage::Parse(sData);
    REQUIRE(Pkg.bOk);
    CHECK(UnrealPackage::Sounds(Pkg, sData).empty());
}

TEST_CASE("UnrealPackage rejects a file that is not a package, and a truncated one")
{
    CHECK_FALSE(UnrealPackage::Parse(std::string(64, '\0')).bOk);
    const std::string sData = Package(Riff());
    CHECK_FALSE(UnrealPackage::Parse(sData.substr(0, sData.size() - 5)).bOk);
    CHECK_FALSE(UnrealPackage::Parse(sData.substr(0, 20)).bOk);
}

TEST_CASE("UnrealPackage stamps a package GUID into the header and reads it back")
{
    std::string sData = Package(Riff());
    std::string sGuid;
    REQUIRE(UnrealPackage::ReadGuid(sData, sGuid));
    CHECK(sGuid.size() == 16);
    CHECK(static_cast<unsigned char>(sGuid[0]) == 0xA0);
    const std::string sNew(16, '\x5A');
    const std::string sBefore = sData;
    REQUIRE(UnrealPackage::StampGuid(sData, sNew));
    REQUIRE(UnrealPackage::ReadGuid(sData, sGuid));
    CHECK(sGuid == sNew);
    CHECK(sData.substr(0, 36) == sBefore.substr(0, 36));
    CHECK(sData.substr(52) == sBefore.substr(52));
}

TEST_CASE("UnrealPackage refuses to stamp a GUID into a package older than version 68")
{
    std::string sData = Package(Riff(), 61);
    const std::string sBefore = sData;
    CHECK_FALSE(UnrealPackage::StampGuid(sData, std::string(16, '\x5A')));
    CHECK(sData == sBefore);
    CHECK_FALSE(UnrealPackage::StampGuid(sData, "short"));
}

TEST_CASE("UnrealPackage matches pad-sound patterns as fnmatchcase does")
{
    CHECK(UnrealPackage::GlobMatch("DeusExSounds.Weapons.*", "DeusExSounds.Weapons.PistolReload"));
    CHECK(UnrealPackage::GlobMatch("DeusExSounds.Generic.DryFire", "DeusExSounds.Generic.DryFire"));
    CHECK_FALSE(UnrealPackage::GlobMatch("DeusExSounds.Generic.DryFire", "DeusExSounds.Generic.DryFire2"));
    CHECK_FALSE(UnrealPackage::GlobMatch("DeusExSounds.Weapons.*", "deusexsounds.weapons.PistolReload"));
    CHECK_FALSE(UnrealPackage::GlobMatch("DeusExSounds.Weapons.*", "DeusExSounds.Generic.Beep4"));
    CHECK(UnrealPackage::GlobMatch("*Fire", "DeusExSounds.Generic.DryFire"));
    CHECK(UnrealPackage::GlobMatch("a*b*c", "aXXbYYc"));
    CHECK_FALSE(UnrealPackage::GlobMatch("a*b*c", "aXXbYY"));
}
