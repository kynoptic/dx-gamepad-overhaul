#pragma once

#include <functional>
#include <string>
#include <vector>

// Swapping a set of staged files into place as one step. Each file is first
// written beside its target as "<target>.dxgo-new"; Commit moves any old file
// aside to "<target>.dxgo-old" and the new one in. When any move fails,
// RollBack puts every original back, including the one whose swap stopped
// halfway, and Finish deletes the set-aside originals once all is in place.
// The file operations are passed in, so the rules are tested without a disk.
namespace FileSwap
{
    struct Ops
    {
        std::function<bool(const std::wstring& sFrom, const std::wstring& sTo)> Move; //replaces sTo if it exists
        std::function<bool(const std::wstring& sPath)> Delete;
    };

    struct Item
    {
        std::wstring sTarget;
        bool bHadOld = false;   //a file was at sTarget before the swap
        bool bMovedOld = false; //that file now sits at sTarget + ".dxgo-old"
        bool bCommitted = false;
    };

    //Stops at the first failed move; true when every item is in place.
    bool Commit(std::vector<Item>& Items, const Ops& O);

    //How many changes couldn't be undone: an original that couldn't go back (it still sits at its
    //target + ".dxgo-old", and its item keeps bMovedOld), or a new file that couldn't be removed
    //again (its item keeps bCommitted).
    size_t RollBack(std::vector<Item>& Items, const Ops& O);

    void Finish(const std::vector<Item>& Items, const Ops& O);
}
