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
        std::function<bool(const std::wstring& sPath)> Exists;
    };

    //What to do with a "<target>.dxgo-old" an earlier swap left. Setup deletes one, or lets the install
    //replace it, only when it is provably Setup's own or a copy of a file kept elsewhere.
    enum class Leftover
    {
        PutBack, //move it back over the target
        Delete,
        Keep,    //it may be the only copy of a player's file: leave it, and stop the install
    };

    //A file as Setup found it.
    struct Seen
    {
        bool bExists = false;
        bool bRead = false; //its hash could be read
        std::string sHash;
    };

    //What Setup knows about one of its targets that has a ".dxgo-old" beside it.
    struct LeftoverFacts
    {
        bool bRecordedOurs = false;   //the install record lists the target as a file Setup wrote
        std::string sRecordedHash;    //with this hash
        bool bRecordedBackup = false; //the record keeps a backup of the file that was there before Setup
        std::string sPayloadHash;     //what this install would write to the target; empty when unknown
        Seen Target, Aside, Backup;   //the target, its ".dxgo-old", and Setup's backup of the target
    };

    Leftover Judge(const LeftoverFacts& F);

    //For the install record's own ".dxgo-old". The record goes in last, so one in place means its swap
    //finished; a missing one with its ".dxgo-new" still there means the swap stopped between its two moves.
    Leftover JudgeRecord(bool bRecordThere, bool bNewRecordThere);

    //For Setup's own copy, which is always Setup's.
    Leftover JudgeOwnCopy(bool bCopyThere);

    struct Target
    {
        std::wstring sPath;
        Leftover eDo = Leftover::Keep;
    };

    //Run before staging, to undo what an interrupted swap left. Changes nothing when any target says Keep, and
    //returns those; otherwise acts on each and returns the targets whose ".dxgo-old" is still there.
    std::vector<std::wstring> Recover(const std::vector<Target>& Targets, const Ops& O);

    struct Item
    {
        std::wstring sTarget;
        bool bHadOld = false;   //a file was at sTarget before the swap
        bool bMovedOld = false; //that file now sits at sTarget + ".dxgo-old"
        bool bCommitted = false;
    };

    //Stops at the first failed move, or at a "<target>.dxgo-old" already there, which it never replaces;
    //true when every item is in place.
    bool Commit(std::vector<Item>& Items, const Ops& O);

    //How many changes couldn't be undone: an original that couldn't go back (it still sits at its
    //target + ".dxgo-old", and its item keeps bMovedOld), or a new file that couldn't be removed
    //again (its item keeps bCommitted).
    size_t RollBack(std::vector<Item>& Items, const Ops& O);

    void Finish(const std::vector<Item>& Items, const Ops& O);
}
