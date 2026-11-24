#include "GameLocator.h"

#include <algorithm>
#include <cctype>
#include <cwctype>

namespace
{
    //A node of Valve's KeyValues text: a key with a string value or with children.
    struct CNode
    {
        std::string sKey;
        std::string sValue;
        bool bObject = false;
        std::vector<CNode> Children;
    };

    class CVdfParser
    {
    public:
        explicit CVdfParser(const std::string& sText) : m_s(sText) {}

        //Parses key/value pairs until the end of text (top level) or a closing brace.
        bool ParseBody(std::vector<CNode>& Out, bool bTopLevel, int iDepth)
        {
            if (iDepth > 32)
                return false;
            for (;;)
            {
                SkipSpace();
                if (m_Pos >= m_s.size())
                    return bTopLevel;
                if (m_s[m_Pos] == '}')
                {
                    ++m_Pos;
                    return !bTopLevel;
                }
                CNode Node;
                if (!Token(Node.sKey))
                    return false;
                SkipSpace();
                if (m_Pos >= m_s.size())
                    return false;
                if (m_s[m_Pos] == '{')
                {
                    ++m_Pos;
                    Node.bObject = true;
                    if (!ParseBody(Node.Children, false, iDepth + 1))
                        return false;
                }
                else if (!Token(Node.sValue))
                {
                    return false;
                }
                Out.push_back(Node);
            }
        }

    private:
        void SkipSpace()
        {
            for (;;)
            {
                while (m_Pos < m_s.size() && std::isspace(static_cast<unsigned char>(m_s[m_Pos])))
                    ++m_Pos;
                if (m_s.compare(m_Pos, 2, "//") != 0)
                    return;
                const size_t End = m_s.find('\n', m_Pos);
                m_Pos = End == std::string::npos ? m_s.size() : End + 1;
            }
        }

        bool Token(std::string& sOut)
        {
            sOut.clear();
            if (m_Pos >= m_s.size() || m_s[m_Pos] == '{' || m_s[m_Pos] == '}')
                return false;
            if (m_s[m_Pos] != '"')
            {
                while (m_Pos < m_s.size() && !std::isspace(static_cast<unsigned char>(m_s[m_Pos])) &&
                       m_s[m_Pos] != '{' && m_s[m_Pos] != '}' && m_s[m_Pos] != '"')
                    sOut += m_s[m_Pos++];
                return true;
            }
            ++m_Pos;
            while (m_Pos < m_s.size() && m_s[m_Pos] != '"')
            {
                char c = m_s[m_Pos++];
                if (c == '\\' && m_Pos < m_s.size())
                {
                    const char e = m_s[m_Pos++];
                    c = e == 'n' ? '\n' : e == 't' ? '\t' : e;
                }
                sOut += c;
            }
            if (m_Pos >= m_s.size())
                return false; //unterminated string
            ++m_Pos;
            return true;
        }

        const std::string& m_s;
        size_t m_Pos = 0;
    };

    bool Parse(const std::string& sText, std::vector<CNode>& Out)
    {
        CVdfParser Parser(sText);
        return Parser.ParseBody(Out, true, 0);
    }

    std::string LowerAscii(std::string s)
    {
        for (char& c : s)
            if (c >= 'A' && c <= 'Z')
                c = static_cast<char>(c - 'A' + 'a');
        return s;
    }

    bool IsDigits(const std::string& s)
    {
        return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
    }

    int Score(const GameLocator::Candidate& C)
    {
        return (C.bHasCommunityUpdate ? 4 : 0) + (C.bHasTranscended ? 2 : 0) + (C.bHasOverhaul ? 1 : 0);
    }

    std::wstring Parent(const std::wstring& sPath)
    {
        const size_t Slash = sPath.find_last_of(L'\\');
        return Slash == std::wstring::npos ? std::wstring() : sPath.substr(0, Slash);
    }
}

namespace GameLocator
{
    std::vector<std::string> LibraryPaths(const std::string& sLibraryFoldersVdf)
    {
        std::vector<CNode> Top;
        std::vector<std::string> Paths;
        if (!Parse(sLibraryFoldersVdf, Top))
            return Paths;
        for (const CNode& Root : Top)
        {
            if (LowerAscii(Root.sKey) != "libraryfolders" || !Root.bObject)
                continue;
            for (const CNode& Entry : Root.Children)
            {
                if (!IsDigits(Entry.sKey))
                    continue;
                if (!Entry.bObject)
                {
                    Paths.push_back(Entry.sValue); //the older format: "1" "E:\\Games\\Steam"
                    continue;
                }
                for (const CNode& Field : Entry.Children)
                {
                    if (LowerAscii(Field.sKey) == "path" && !Field.bObject && !Field.sValue.empty())
                        Paths.push_back(Field.sValue);
                }
            }
        }
        return Paths;
    }

    std::string AcfInstallDir(const std::string& sAcf)
    {
        std::vector<CNode> Top;
        if (!Parse(sAcf, Top))
            return std::string();
        for (const CNode& Root : Top)
        {
            if (LowerAscii(Root.sKey) != "appstate" || !Root.bObject)
                continue;
            for (const CNode& Field : Root.Children)
            {
                if (LowerAscii(Field.sKey) == "installdir" && !Field.bObject)
                    return Field.sValue;
            }
        }
        return std::string();
    }

    std::vector<Candidate> Rank(const std::vector<Candidate>& Found)
    {
        std::vector<Candidate> Out;
        for (const Candidate& C : Found)
        {
            if (!C.bHasGame)
                continue;
            const auto Same = std::find_if(Out.begin(), Out.end(),
                                           [&C](const Candidate& O) { return SameFolder(O.sPath, C.sPath); });
            if (Same != Out.end())
                continue;
            Candidate N = C;
            N.sPath = NormalizeFolder(C.sPath);
            Out.push_back(N);
        }
        std::stable_sort(Out.begin(), Out.end(), [](const Candidate& a, const Candidate& b) { return Score(a) > Score(b); });
        return Out;
    }

    std::vector<std::wstring> PickedCandidates(const std::wstring& sPicked)
    {
        std::vector<std::wstring> Out;
        std::wstring sPath = NormalizeFolder(sPicked);
        for (int i = 0; i < 3 && !sPath.empty(); ++i)
        {
            Out.push_back(sPath);
            sPath = Parent(sPath);
            if (sPath.size() < 2 || sPath == L"\\") //stop at a drive or share root's parent
                break;
        }
        return Out;
    }

    std::wstring NormalizeFolder(const std::wstring& sPath)
    {
        std::wstring sOut;
        for (size_t i = 0; i < sPath.size(); ++i)
        {
            const wchar_t c = sPath[i] == L'/' ? L'\\' : sPath[i];
            //Collapse repeated separators, except the leading pair of a UNC path.
            if (c == L'\\' && !sOut.empty() && sOut.back() == L'\\' && sOut.size() > 1)
                continue;
            sOut += c;
        }
        while (sOut.size() > 2 && sOut.back() == L'\\')
            sOut.pop_back();
        if (sOut.size() == 3 && sOut[1] == L':' && sOut[2] == L'\\')
            sOut.pop_back();
        return sOut;
    }

    bool SameFolder(const std::wstring& a, const std::wstring& b)
    {
        const std::wstring na = NormalizeFolder(a), nb = NormalizeFolder(b);
        return na.size() == nb.size() &&
               std::equal(na.begin(), na.end(), nb.begin(),
                          [](wchar_t x, wchar_t y) { return std::towlower(x) == std::towlower(y); });
    }
}
