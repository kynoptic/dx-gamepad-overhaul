#include "FileSwap.h"

namespace
{
    std::wstring NewOf(const std::wstring& s) { return s + L".dxgo-new"; }
    std::wstring OldOf(const std::wstring& s) { return s + L".dxgo-old"; }
}

namespace FileSwap
{
    bool Commit(std::vector<Item>& Items, const Ops& O)
    {
        for (Item& I : Items)
        {
            if (I.bHadOld)
            {
                //One already there is an original an earlier swap set aside: never move over it.
                if (O.Exists(OldOf(I.sTarget)) || !O.Move(I.sTarget, OldOf(I.sTarget)))
                    return false;
                I.bMovedOld = true; //recorded at once, so a failure below still puts it back
            }
            if (!O.Move(NewOf(I.sTarget), I.sTarget))
                return false;
            I.bCommitted = true;
        }
        return true;
    }

    size_t RollBack(std::vector<Item>& Items, const Ops& O)
    {
        size_t NotBack = 0;
        for (auto It = Items.rbegin(); It != Items.rend(); ++It)
        {
            //A new file that won't go is a change left behind, and stays marked committed so the
            //caller can name it; a replacement that won't go is still replaced when its original
            //moves back over it below.
            if (It->bCommitted)
            {
                if (O.Delete(It->sTarget) || It->bMovedOld)
                    It->bCommitted = false;
                else
                    ++NotBack;
            }
            if (It->bMovedOld)
            {
                if (O.Move(OldOf(It->sTarget), It->sTarget))
                    It->bMovedOld = false;
                else
                    ++NotBack;
            }
            O.Delete(NewOf(It->sTarget));
        }
        return NotBack;
    }

    Leftover Judge(const LeftoverFacts& F)
    {
        auto Same = [](const Seen& A, const Seen& B) { return A.bExists && A.bRead && B.bExists && B.bRead && A.sHash == B.sHash; };
        //Putting back replaces the file at the target, so that file must be absent, identical, or proven Setup's:
        //the record names it with its hash, or it is exactly what this install would write there.
        const bool bTargetSetups = F.Target.bExists && F.Target.bRead &&
                                   ((F.bRecordedOurs && F.Target.sHash == F.sRecordedHash) ||
                                    (!F.sPayloadHash.empty() && F.Target.sHash == F.sPayloadHash));
        const bool bTargetFree = !F.Target.bExists || Same(F.Aside, F.Target) || bTargetSetups;
        if (F.bRecordedOurs)
        {
            if (F.Target.bExists && !F.Target.bRead)
                return Leftover::Keep;
            //The record names the file in place, so its swap finished: this is what Finish was to delete.
            if (F.Target.bExists && F.Target.sHash == F.sRecordedHash)
                return Leftover::Delete;
            //Stopped partway, or the file was changed since. The update replaces whatever goes back, so it goes
            //back only when it is Setup's: no original was ever there, or it matches the record or the backup.
            const bool bSetups = !F.bRecordedBackup || (F.Aside.bRead && F.Aside.sHash == F.sRecordedHash) || Same(F.Aside, F.Backup);
            return bSetups && bTargetFree ? Leftover::PutBack : Leftover::Keep;
        }
        if (Same(F.Aside, F.Target))
            return Leftover::Delete;
        //The original Setup set aside, with its backup intact, over nothing or Setup's half-installed file.
        if (Same(F.Aside, F.Backup) && bTargetFree)
            return Leftover::PutBack;
        return Leftover::Keep;
    }

    Leftover JudgeRecord(bool bRecordThere, bool bNewRecordThere)
    {
        if (bRecordThere)
            return Leftover::Delete;
        return bNewRecordThere ? Leftover::PutBack : Leftover::Keep;
    }

    Leftover JudgeOwnCopy(bool bCopyThere)
    {
        return bCopyThere ? Leftover::Delete : Leftover::PutBack;
    }

    std::vector<std::wstring> Recover(const std::vector<Target>& Targets, const Ops& O)
    {
        std::vector<std::wstring> Stuck;
        for (const Target& T : Targets)
        {
            if (T.eDo == Leftover::Keep && O.Exists(OldOf(T.sPath)))
                Stuck.push_back(T.sPath);
        }
        if (!Stuck.empty())
            return Stuck;
        for (const Target& T : Targets)
        {
            const std::wstring sOld = OldOf(T.sPath);
            if (!O.Exists(sOld))
                continue;
            if (!(T.eDo == Leftover::PutBack ? O.Move(sOld, T.sPath) : O.Delete(sOld)))
                Stuck.push_back(T.sPath);
        }
        return Stuck;
    }

    void Finish(const std::vector<Item>& Items, const Ops& O)
    {
        for (const Item& I : Items)
        {
            if (I.bMovedOld)
                O.Delete(OldOf(I.sTarget));
        }
    }
}
