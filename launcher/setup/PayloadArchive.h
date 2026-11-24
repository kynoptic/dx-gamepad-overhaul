#pragma once

#include <string>
#include <vector>

// The archive Setup carries in its resources: what merge/release.py writes
// (release_payload there is the writer). A text header, then each file's
// bytes in header order:
//
//   DXGO-PAYLOAD 1
//   meta <key> <value to end of line>      (repeatable)
//   file <size> <folder/name>              (one per file, in data order)
//   end
//   <bytes>
//
// Parse refuses an archive whose header and data don't add up exactly, and
// any name that could leave its folder.
namespace PayloadArchive
{
    struct File
    {
        std::string sName; //"patches/DeusExPlayer.uc.patch", forward slashes
        size_t Offset = 0; //into the archive's bytes
        size_t Size = 0;
    };

    struct Archive
    {
        std::vector<std::pair<std::string, std::string>> Meta;
        std::vector<File> Files;
    };

    bool Parse(const std::string& sData, Archive& Out, std::string& sError);

    std::string Meta(const Archive& A, const std::string& sKey); //the first value, or empty
    std::vector<std::string> MetaAll(const Archive& A, const std::string& sKey);
    std::vector<File> FilesIn(const Archive& A, const std::string& sFolder);
    const File* Find(const Archive& A, const std::string& sName);
}
