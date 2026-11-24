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

    void Finish(const std::vector<Item>& Items, const Ops& O)
    {
        for (const Item& I : Items)
        {
            if (I.bMovedOld)
                O.Delete(OldOf(I.sTarget));
        }
    }
}
