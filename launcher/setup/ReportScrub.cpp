#include "ReportScrub.h"

#include <algorithm>
#include <cwctype>

namespace
{
    const std::wstring kszMarker = L"%USERPROFILE%";

    std::wstring Lower(std::wstring s)
    {
        for (wchar_t& c : s)
            c = static_cast<wchar_t>(std::towlower(c));
        return s;
    }
}

namespace ReportScrub
{
    std::wstring Scrub(const std::wstring& sLine, std::vector<std::wstring> Forms)
    {
        //Longest first, so a spelling that contains another is replaced whole.
        std::sort(Forms.begin(), Forms.end(), [](const std::wstring& a, const std::wstring& b) { return a.size() > b.size(); });
        std::wstring s = sLine;
        for (const std::wstring& sForm : Forms)
        {
            if (sForm.empty())
                continue;
            const std::wstring sNeedle = Lower(sForm);
            for (size_t At = Lower(s).find(sNeedle); At != std::wstring::npos; At = Lower(s).find(sNeedle, At + kszMarker.size()))
                s.replace(At, sForm.size(), kszMarker);
        }
        return s;
    }
}
