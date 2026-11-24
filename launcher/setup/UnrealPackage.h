#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Reads the tables of an Unreal Engine 1 package (.u, .uax) held in memory as
// bytes, for the three things Setup needs: counting a build's classes,
// stamping the release's package GUID into it, and finding the sounds the
// pad's speaker plays. Ports read_package and sounds_in in
// tools/extract_game_sounds.py and count_classes in merge/build.py. Every
// read is bounds-checked: the input is a file on the player's disk.
namespace UnrealPackage
{
    struct Import
    {
        std::string sClassPackage;
        std::string sClassName;
        int32_t iOuter = 0;
        std::string sName;
    };

    struct Export
    {
        int32_t iClass = 0; //object reference: negative an import, positive an export, 0 a Class
        int32_t iOuter = 0; //the enclosing export, 0 at the package root
        std::string sName;
        int32_t iSize = 0;
        int32_t iOffset = 0;
    };

    struct Package
    {
        bool bOk = false;
        std::string sError;
        uint16_t uVersion = 0;
        std::vector<std::string> Names;
        std::vector<Import> Imports;
        std::vector<Export> Exports;
    };

    struct Sound
    {
        std::string sPath; //"Group.Name", as the game's scripts name it after the package
        size_t Offset = 0; //where its RIFF wave starts in the package bytes
        size_t Size = 0;
    };

    Package Parse(const std::string& sData);

    //The name of the class an object reference points at; "Class" for 0.
    std::string ClassName(const Package& Pkg, int32_t iRef);
    size_t CountClasses(const Package& Pkg);

    //Every Sound export whose data holds a RIFF wave.
    std::vector<Sound> Sounds(const Package& Pkg, const std::string& sData);

    //The 16-byte package GUID in a version-68-or-later header (bytes 36 to 51).
    bool ReadGuid(const std::string& sData, std::string& sGuid);
    bool StampGuid(std::string& sData, const std::string& sGuid);

    //Unreal's compact index at Pos; advances Pos. False when it runs off the end.
    bool ReadCompact(const std::string& sData, size_t& Pos, int32_t& iOut);

    //fnmatchcase with '*' as the only wildcard, which is all PAD_SOUNDS uses.
    bool GlobMatch(const std::string& sPattern, const std::string& sName);
}
