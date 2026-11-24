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
                if (!O.Move(I.sTarget, OldOf(I.sTarget)))
                    return false;
                I.bMovedOld = true; //recorded at once, so a failure below still puts it back
            }
            if (!O.Move(NewOf(I.sTarget), I.sTarget))
                return false;
            I.bCommitted = true;
        }
        return true;
    }

    bool RollBack(std::vector<Item>& Items, const Ops& O)
    {
        bool bAllBack = true;
        for (auto It = Items.rbegin(); It != Items.rend(); ++It)
        {
            if (It->bCommitted)
                O.Delete(It->sTarget);
            if (It->bMovedOld)
            {
                if (O.Move(OldOf(It->sTarget), It->sTarget))
                    It->bMovedOld = false;
                else
                    bAllBack = false;
            }
            O.Delete(NewOf(It->sTarget));
            It->bCommitted = false;
        }
        return bAllBack;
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
