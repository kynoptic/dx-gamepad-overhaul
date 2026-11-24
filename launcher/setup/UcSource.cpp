#include "UcSource.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdlib>

namespace
{
    const char* const kszNoEol = "\\ No newline at end of file\n";

    //Splits after each '\n', keeping it; a last line without one is kept too.
    std::vector<std::string> SplitKeepEnds(const std::string& sText)
    {
        std::vector<std::string> Lines;
        size_t Start = 0;
        while (Start < sText.size())
        {
            const size_t End = sText.find('\n', Start);
            const size_t Next = End == std::string::npos ? sText.size() : End + 1;
            Lines.push_back(sText.substr(Start, Next - Start));
            Start = Next;
        }
        return Lines;
    }

    //Parses "@@ -a[,b] +c[,d] @@" into old start, old length and new length.
    bool ParseHunkHeader(const std::string& sLine, int& iOldStart, int& iOldLen, int& iNewLen)
    {
        if (sLine.compare(0, 4, "@@ -") != 0)
            return false;
        const char* p = sLine.c_str() + 4;
        auto ReadInt = [&p](int& iOut) -> bool
        {
            if (!std::isdigit(static_cast<unsigned char>(*p)))
                return false;
            char* pEnd = nullptr;
            iOut = static_cast<int>(std::strtol(p, &pEnd, 10));
            p = pEnd;
            return true;
        };
        int iNewStart = 0;
        if (!ReadInt(iOldStart))
            return false;
        iOldLen = 1;
        if (*p == ',' && (++p, !ReadInt(iOldLen)))
            return false;
        if (p[0] != ' ' || p[1] != '+')
            return false;
        p += 2;
        if (!ReadInt(iNewStart))
            return false;
        iNewLen = 1;
        if (*p == ',' && (++p, !ReadInt(iNewLen)))
            return false;
        return p[0] == ' ' && p[1] == '@' && p[2] == '@';
    }

    std::string Lower(std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    bool IsWordChar(const char c)
    {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
    }

    bool IsSpace(const char c)
    {
        return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
    }

    //Matches add_obj_load's pattern, ^class\s+\w+\s+(?:extends|expands)\s+[\w.]+[^;]*;\r\n
    //(case-insensitive), at Pos. Returns the offset just past the match, or npos.
    size_t MatchDeclaration(const std::string& s, size_t Pos)
    {
        auto Keyword = [&s, &Pos](const char* pszWord) -> bool
        {
            const std::string sWord(pszWord);
            if (Lower(s.substr(Pos, sWord.size())) != sWord)
                return false;
            Pos += sWord.size();
            return true;
        };
        auto Run = [&s, &Pos](bool (*Pred)(char)) -> bool
        {
            const size_t Start = Pos;
            while (Pos < s.size() && Pred(s[Pos]))
                ++Pos;
            return Pos > Start;
        };
        if (!Keyword("class") || !Run(IsSpace) || !Run(IsWordChar) || !Run(IsSpace))
            return std::string::npos;
        if (!Keyword("extends") && !Keyword("expands"))
            return std::string::npos;
        if (!Run(IsSpace) || !Run([](const char c) { return IsWordChar(c) || c == '.'; }))
            return std::string::npos;
        const size_t Semicolon = s.find(';', Pos);
        if (Semicolon == std::string::npos || s.compare(Semicolon + 1, 2, "\r\n") != 0)
            return std::string::npos;
        return Semicolon + 3;
    }
}

namespace UcSource
{
    Result ApplyPatch(const std::string& sName, const std::string& sBase, const std::string& sPatch)
    {
        Result Res;
        if (sPatch.empty())
        {
            Res.bOk = true;
            Res.sText = sBase;
            return Res;
        }
        auto Fail = [&Res, &sName](const std::string& sWhy) -> Result&
        {
            Res.sError = sName + ": " + sWhy;
            return Res;
        };
        const std::vector<std::string> PatchLines = SplitKeepEnds(sPatch);
        if (PatchLines.size() < 2 || PatchLines[0] != "--- a/" + sName + "\n" || PatchLines[1] != "+++ b/" + sName + "\n")
            return Fail("the patch is not for this class");
        const std::vector<std::string> BaseLines = SplitKeepEnds(sBase);

        std::string sOut;
        size_t BasePos = 0; //first base line no hunk has consumed yet
        size_t Cursor = 2;
        int iHunk = 0;
        while (Cursor < PatchLines.size())
        {
            int iOldStart = 0, iOldLen = 0, iNewLen = 0;
            if (!ParseHunkHeader(PatchLines[Cursor], iOldStart, iOldLen, iNewLen))
                return Fail("expected a hunk header at patch line " + std::to_string(Cursor + 1));
            ++iHunk;
            const std::string sHunk = "hunk " + std::to_string(iHunk);
            ++Cursor;
            //The hunk's two sides, and which of them the line just read went
            //to, so a no-newline marker strips the newline from the right ones.
            std::vector<std::string> Old, New;
            bool bLastOld = false, bLastNew = false, bAny = false;
            while (Cursor < PatchLines.size() && PatchLines[Cursor].compare(0, 2, "@@") != 0)
            {
                const std::string& sLine = PatchLines[Cursor];
                const std::string sBody = sLine.substr(1);
                if (sLine == kszNoEol)
                {
                    if (!bAny)
                        return Fail(sHunk + " starts with a no-newline marker");
                    if (bLastOld)
                        Old.back().pop_back();
                    if (bLastNew)
                        New.back().pop_back();
                }
                else if (sLine[0] == ' ')
                {
                    Old.push_back(sBody);
                    New.push_back(sBody);
                    bLastOld = bLastNew = bAny = true;
                }
                else if (sLine[0] == '-')
                {
                    Old.push_back(sBody);
                    bLastOld = bAny = true;
                    bLastNew = false;
                }
                else if (sLine[0] == '+')
                {
                    New.push_back(sBody);
                    bLastNew = bAny = true;
                    bLastOld = false;
                }
                else
                {
                    return Fail(sHunk + " has an unreadable line " + std::to_string(Cursor + 1));
                }
                ++Cursor;
            }
            if (static_cast<int>(Old.size()) != iOldLen || static_cast<int>(New.size()) != iNewLen)
                return Fail(sHunk + " is truncated or miscounted");
            //A hunk that removes nothing names the line after which it inserts.
            const size_t Start = static_cast<size_t>(iOldLen == 0 ? iOldStart : iOldStart - 1);
            if (iOldStart < 0 || (iOldLen > 0 && iOldStart == 0) || Start < BasePos)
                return Fail(sHunk + " overlaps the hunk before it");
            if (Start + Old.size() > BaseLines.size() ||
                !std::equal(Old.begin(), Old.end(), BaseLines.begin() + static_cast<std::ptrdiff_t>(Start)))
                return Fail(sHunk + " does not match the export at line " + std::to_string(Start + 1) +
                            "; the base has changed, so redo this patch");
            for (size_t i = BasePos; i < Start; ++i)
                sOut += BaseLines[i];
            for (const std::string& sLine : New)
                sOut += sLine;
            BasePos = Start + Old.size();
        }
        for (size_t i = BasePos; i < BaseLines.size(); ++i)
            sOut += BaseLines[i];
        Res.bOk = true;
        Res.sText = sOut;
        return Res;
    }

    Result AddObjLoad(const std::string& sCrlfSource, const std::string& sPackage)
    {
        Result Res;
        for (size_t LineStart = 0; LineStart < sCrlfSource.size();)
        {
            const size_t End = MatchDeclaration(sCrlfSource, LineStart);
            if (End != std::string::npos)
            {
                Res.bOk = true;
                Res.sText = sCrlfSource.substr(0, End) + "\r\n#exec OBJ LOAD FILE=" + sPackage + "\r\n" +
                            sCrlfSource.substr(End);
                return Res;
            }
            const size_t Newline = sCrlfSource.find('\n', LineStart);
            if (Newline == std::string::npos)
                break;
            LineStart = Newline + 1;
        }
        Res.sError = "no class declaration to anchor #exec OBJ LOAD on";
        return Res;
    }

    std::string NormalizeLf(const std::string& sText)
    {
        std::string sOut;
        sOut.reserve(sText.size());
        for (size_t i = 0; i < sText.size(); ++i)
        {
            if (sText[i] == '\r' && i + 1 < sText.size() && sText[i + 1] == '\n')
                continue;
            sOut += sText[i];
        }
        return sOut;
    }

    std::string ToCrlf(const std::string& sText)
    {
        const std::string sLf = NormalizeLf(sText);
        std::string sOut;
        sOut.reserve(sLf.size() + sLf.size() / 16);
        for (const char c : sLf)
        {
            if (c == '\n')
                sOut += '\r';
            sOut += c;
        }
        return sOut;
    }

    std::string PatchTarget(const std::vector<std::string>& ExportedNames, const std::string& sPatchFileName)
    {
        const std::string sSuffix = ".patch";
        if (sPatchFileName.size() <= sSuffix.size() ||
            Lower(sPatchFileName.substr(sPatchFileName.size() - sSuffix.size())) != sSuffix)
            return std::string();
        const std::string sWanted = Lower(sPatchFileName.substr(0, sPatchFileName.size() - sSuffix.size()));
        for (const std::string& sName : ExportedNames)
        {
            if (Lower(sName) == sWanted)
                return sName;
        }
        return std::string();
    }
}
