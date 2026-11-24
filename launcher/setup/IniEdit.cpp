#include "IniEdit.h"

#include <cctype>
#include <cstddef>

namespace
{
    std::vector<std::string> SplitLf(const std::string& sText)
    {
        std::vector<std::string> Lines;
        size_t Start = 0;
        for (;;)
        {
            const size_t End = sText.find('\n', Start);
            if (End == std::string::npos)
            {
                Lines.push_back(sText.substr(Start));
                return Lines;
            }
            Lines.push_back(sText.substr(Start, End - Start));
            Start = End + 1;
        }
    }

    std::string StripCr(const std::string& sText)
    {
        std::string sOut;
        sOut.reserve(sText.size());
        for (size_t i = 0; i < sText.size(); ++i)
        {
            if (!(sText[i] == '\r' && i + 1 < sText.size() && sText[i + 1] == '\n'))
                sOut += sText[i];
        }
        return sOut;
    }

    std::string Join(const std::vector<std::string>& Lines, bool bCrlf)
    {
        std::string sOut;
        for (size_t i = 0; i < Lines.size(); ++i)
        {
            if (i)
                sOut += bCrlf ? "\r\n" : "\n";
            sOut += Lines[i];
        }
        return sOut;
    }

    std::string Lower(std::string s)
    {
        for (char& c : s)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    bool IsSection(const std::string& sLine)
    {
        return !sLine.empty() && sLine[0] == '[';
    }

    bool HasKey(const std::string& sLine, const std::string& sKey)
    {
        return Lower(sLine.substr(0, sKey.size() + 1)) == Lower(sKey) + "=";
    }

    //Index of the "[Name]" line, or Lines.size().
    size_t FindSection(const std::vector<std::string>& Lines, const std::string& sName)
    {
        const std::string sHeader = Lower("[" + sName + "]");
        for (size_t i = 0; i < Lines.size(); ++i)
        {
            if (Lower(Lines[i]) == sHeader)
                return i;
        }
        return Lines.size();
    }

    //One past the section's last line: the next header, or the end of the file.
    size_t SectionEnd(const std::vector<std::string>& Lines, size_t Header)
    {
        size_t i = Header + 1;
        while (i < Lines.size() && !IsSection(Lines[i]))
            ++i;
        return i;
    }
}

namespace IniEdit
{
    Result ForGame(const std::string& sIni, const std::string& sOurPath)
    {
        Result Res;
        const bool bCrlf = sIni.find("\r\n") != std::string::npos;
        std::vector<std::string> Lines = SplitLf(StripCr(sIni));
        const std::string sOurs = "Paths=" + sOurPath;

        const size_t System = FindSection(Lines, "Core.System");
        if (System == Lines.size())
        {
            Res.sError = "the ini has no [Core.System] section";
            return Res;
        }
        for (size_t i = SectionEnd(Lines, System); i-- > System + 1;)
        {
            if (Lower(Lines[i]) == Lower(sOurs))
                Lines.erase(Lines.begin() + static_cast<std::ptrdiff_t>(i));
        }
        size_t FirstPath = System + 1;
        const size_t End = SectionEnd(Lines, System);
        while (FirstPath < End && !HasKey(Lines[FirstPath], "Paths"))
            ++FirstPath;
        if (FirstPath == End)
        {
            Res.sError = "the ini's [Core.System] section lists no package paths";
            return Res;
        }
        Lines.insert(Lines.begin() + static_cast<std::ptrdiff_t>(FirstPath), sOurs);

        const size_t DeusExe = FindSection(Lines, "DeusExe");
        if (DeusExe == Lines.size())
        {
            if (!Lines.empty() && !Lines.back().empty())
                Lines.push_back("");
            Lines.push_back("[DeusExe]");
            Lines.push_back("SubtitleFix=False");
            Lines.push_back("");
        }
        else
        {
            const size_t DeusExeEnd = SectionEnd(Lines, DeusExe);
            size_t Key = DeusExe + 1;
            while (Key < DeusExeEnd && !HasKey(Lines[Key], "SubtitleFix"))
                ++Key;
            if (Key < DeusExeEnd)
                Lines[Key] = "SubtitleFix=False";
            else
                Lines.insert(Lines.begin() + static_cast<std::ptrdiff_t>(DeusExe + 1), "SubtitleFix=False");
        }
        Res.bOk = true;
        Res.sText = Join(Lines, bCrlf);
        return Res;
    }

    std::string RenderDevicePackage(const std::string& sIni)
    {
        const std::vector<std::string> Lines = SplitLf(StripCr(sIni));
        const size_t Engine = FindSection(Lines, "Engine.Engine");
        if (Engine == Lines.size())
            return std::string();
        for (size_t i = Engine + 1; i < SectionEnd(Lines, Engine); ++i)
        {
            if (HasKey(Lines[i], "GameRenderDevice"))
            {
                const std::string sValue = Lines[i].substr(Lines[i].find('=') + 1);
                return sValue.substr(0, sValue.find('.'));
            }
        }
        return std::string();
    }

    Result ForBuild(const std::string& sIni, const std::vector<std::string>& Paths)
    {
        Result Res;
        std::vector<std::string> Out;
        bool bWritten = false;
        for (const std::string& sLine : SplitLf(StripCr(sIni)))
        {
            if (sLine.compare(0, 6, "Paths=") == 0 || sLine.compare(0, 7, ";Paths=") == 0)
            {
                if (!bWritten)
                {
                    for (const std::string& sPath : Paths)
                        Out.push_back("Paths=" + sPath);
                    bWritten = true;
                }
                continue;
            }
            Out.push_back(sLine);
        }
        //Joined with LF first so the insertion matches merge/build.py's text replace exactly.
        std::string sText = Join(Out, false);
        const std::string sAnchor = "EditPackages=DeusEx\n";
        const size_t At = sText.find(sAnchor);
        if (At == std::string::npos)
        {
            Res.sError = "DeusEx.ini has no EditPackages=DeusEx line";
            return Res;
        }
        sText.insert(At, "EditPackages=TranscendedModels\n");
        Res.bOk = true;
        Res.sText = Join(SplitLf(sText), true); //UCC wants CRLF, as merge/build.py writes it
        return Res;
    }
}
