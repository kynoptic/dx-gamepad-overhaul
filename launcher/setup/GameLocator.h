#pragma once

#include <string>
#include <vector>

// Pure parts of finding Deus Ex: reading Steam's library and app manifest
// files, and choosing among the folders the registry and Steam point at.
// Checking a folder's contents happens in the engine; this only orders what
// it found. Steam's files are UTF-8, so their paths come back as UTF-8.
namespace GameLocator
{
    struct Candidate
    {
        std::wstring sPath;
        bool bHasGame = false;            //System\DeusEx.exe
        bool bHasCommunityUpdate = false; //System\UCC.exe, System\HTK.dll and the stock 1112fm files
        bool bHasTranscended = false;     //Optional Files\Transcended\DeusEx.u
        bool bHasOverhaul = false;        //the overhaul's install manifest
    };

    //Library folders listed in steamapps\libraryfolders.vdf, in file order.
    std::vector<std::string> LibraryPaths(const std::string& sLibraryFoldersVdf);

    //The "installdir" of an appmanifest_<id>.acf, or empty.
    std::string AcfInstallDir(const std::string& sAcf);

    //Drops folders without the game, merges spellings of one folder, and
    //orders the rest readiest first, keeping the order found among equals.
    std::vector<Candidate> Rank(const std::vector<Candidate>& Found);

    //For a folder or file the player picked: it, then its parents up to two
    //levels, so the game folder, System or System\DeusEx.exe all work.
    std::vector<std::wstring> PickedCandidates(const std::wstring& sPicked);

    std::wstring NormalizeFolder(const std::wstring& sPath);
    bool SameFolder(const std::wstring& a, const std::wstring& b);
}
