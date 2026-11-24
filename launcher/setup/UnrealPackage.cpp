#include "UnrealPackage.h"

namespace
{
    const uint32_t kPackageTag = 0x9E2A83C1;
    const size_t kGuidOffset = 36;
    const size_t kGuidSize = 16;
    const uint16_t kFirstGuidVersion = 68;

    class CReader
    {
    public:
        CReader(const std::string& sData, size_t Pos) : m_sData(sData), m_Pos(Pos) {}

        bool U8(uint8_t& uOut)
        {
            if (m_Pos + 1 > m_sData.size())
                return false;
            uOut = static_cast<uint8_t>(m_sData[m_Pos++]);
            return true;
        }

        bool U16(uint16_t& uOut)
        {
            uint8_t a = 0, b = 0;
            if (!U8(a) || !U8(b))
                return false;
            uOut = static_cast<uint16_t>(a | (b << 8));
            return true;
        }

        bool U32(uint32_t& uOut)
        {
            uint16_t a = 0, b = 0;
            if (!U16(a) || !U16(b))
                return false;
            uOut = static_cast<uint32_t>(a) | (static_cast<uint32_t>(b) << 16);
            return true;
        }

        bool I32(int32_t& iOut)
        {
            uint32_t u = 0;
            if (!U32(u))
                return false;
            iOut = static_cast<int32_t>(u);
            return true;
        }

        bool Compact(int32_t& iOut)
        {
            return UnrealPackage::ReadCompact(m_sData, m_Pos, iOut);
        }

        bool Bytes(size_t Count, std::string& sOut)
        {
            if (Count > m_sData.size() - m_Pos)
                return false;
            sOut = m_sData.substr(m_Pos, Count);
            m_Pos += Count;
            return true;
        }

        bool UntilNul(std::string& sOut)
        {
            const size_t End = m_sData.find('\0', m_Pos);
            if (End == std::string::npos)
                return false;
            sOut = m_sData.substr(m_Pos, End + 1 - m_Pos);
            m_Pos = End + 1;
            return true;
        }

        size_t& Pos() { return m_Pos; }

    private:
        const std::string& m_sData;
        size_t m_Pos;
    };

    bool NameAt(const UnrealPackage::Package& Pkg, int32_t iIndex, std::string& sOut)
    {
        if (iIndex < 0 || static_cast<size_t>(iIndex) >= Pkg.Names.size())
            return false;
        sOut = Pkg.Names[static_cast<size_t>(iIndex)];
        return true;
    }

    UnrealPackage::Package Failed(const char* pszWhy)
    {
        UnrealPackage::Package Pkg;
        Pkg.sError = pszWhy;
        return Pkg;
    }

    //"Group.Name" of an export: its outer exports' names, outermost first.
    std::string ObjectPath(const std::vector<UnrealPackage::Export>& Exports, size_t Index)
    {
        std::string sPath = Exports[Index].sName;
        int32_t iOuter = Exports[Index].iOuter;
        //Bounded by the export count, so a cyclic outer chain in a damaged file can't loop forever.
        for (size_t Steps = 0; iOuter > 0 && static_cast<size_t>(iOuter) <= Exports.size() && Steps < Exports.size(); ++Steps)
        {
            const UnrealPackage::Export& Outer = Exports[static_cast<size_t>(iOuter) - 1];
            sPath = Outer.sName + "." + sPath;
            iOuter = Outer.iOuter;
        }
        return sPath;
    }
}

namespace UnrealPackage
{
    bool ReadCompact(const std::string& sData, size_t& Pos, int32_t& iOut)
    {
        if (Pos >= sData.size())
            return false;
        uint8_t uByte = static_cast<uint8_t>(sData[Pos++]);
        const bool bNegative = (uByte & 0x80) != 0;
        uint32_t uValue = uByte & 0x3F;
        bool bMore = (uByte & 0x40) != 0;
        for (int iShift = 6; bMore; iShift += 7)
        {
            if (Pos >= sData.size() || iShift > 27)
                return false;
            uByte = static_cast<uint8_t>(sData[Pos++]);
            uValue |= static_cast<uint32_t>(uByte & 0x7F) << iShift;
            bMore = (uByte & 0x80) != 0;
        }
        iOut = bNegative ? -static_cast<int32_t>(uValue) : static_cast<int32_t>(uValue);
        return true;
    }

    Package Parse(const std::string& sData)
    {
        Package Pkg;
        CReader R(sData, 0);
        uint32_t uTag = 0, uFlags = 0, uNameCount = 0, uNameOffset = 0, uExportCount = 0, uExportOffset = 0,
                 uImportCount = 0, uImportOffset = 0;
        uint16_t uLicensee = 0;
        if (!R.U32(uTag) || uTag != kPackageTag)
            return Failed("not an Unreal package");
        if (!R.U16(Pkg.uVersion) || !R.U16(uLicensee) || !R.U32(uFlags) || !R.U32(uNameCount) || !R.U32(uNameOffset) ||
            !R.U32(uExportCount) || !R.U32(uExportOffset) || !R.U32(uImportCount) || !R.U32(uImportOffset))
            return Failed("the package header is cut short");
        //Each table entry takes at least one byte, so a count past the file's size is damage.
        if (uNameCount > sData.size() || uExportCount > sData.size() || uImportCount > sData.size())
            return Failed("a table count is larger than the file");

        R.Pos() = uNameOffset;
        for (uint32_t i = 0; i < uNameCount; ++i)
        {
            std::string sRaw;
            uint32_t uNameFlags = 0;
            if (Pkg.uVersion >= 64)
            {
                int32_t iLength = 0;
                if (!R.Compact(iLength) || iLength < 0 || !R.Bytes(static_cast<size_t>(iLength), sRaw))
                    return Failed("the name table is cut short");
            }
            else if (!R.UntilNul(sRaw))
            {
                return Failed("the name table is cut short");
            }
            while (!sRaw.empty() && sRaw.back() == '\0')
                sRaw.pop_back();
            if (!R.U32(uNameFlags))
                return Failed("the name table is cut short");
            Pkg.Names.push_back(sRaw);
        }

        R.Pos() = uImportOffset;
        for (uint32_t i = 0; i < uImportCount; ++i)
        {
            Import Imp;
            int32_t iClassPackage = 0, iClassName = 0, iName = 0;
            if (!R.Compact(iClassPackage) || !R.Compact(iClassName) || !R.I32(Imp.iOuter) || !R.Compact(iName) ||
                !NameAt(Pkg, iClassPackage, Imp.sClassPackage) || !NameAt(Pkg, iClassName, Imp.sClassName) ||
                !NameAt(Pkg, iName, Imp.sName))
                return Failed("the import table is damaged");
            Pkg.Imports.push_back(Imp);
        }

        R.Pos() = uExportOffset;
        for (uint32_t i = 0; i < uExportCount; ++i)
        {
            Export Exp;
            int32_t iSuper = 0, iName = 0;
            uint32_t uObjectFlags = 0;
            if (!R.Compact(Exp.iClass) || !R.Compact(iSuper) || !R.I32(Exp.iOuter) || !R.Compact(iName) ||
                !NameAt(Pkg, iName, Exp.sName) || !R.U32(uObjectFlags) || !R.Compact(Exp.iSize))
                return Failed("the export table is damaged");
            if (Exp.iSize > 0 && !R.Compact(Exp.iOffset))
                return Failed("the export table is damaged");
            if (Exp.iSize < 0 || Exp.iOffset < 0 ||
                static_cast<size_t>(Exp.iOffset) + static_cast<size_t>(Exp.iSize) > sData.size())
                return Failed("an export's data lies outside the file");
            Pkg.Exports.push_back(Exp);
        }
        Pkg.bOk = true;
        return Pkg;
    }

    std::string ClassName(const Package& Pkg, int32_t iRef)
    {
        if (iRef < 0 && static_cast<size_t>(-static_cast<int64_t>(iRef)) <= Pkg.Imports.size())
            return Pkg.Imports[static_cast<size_t>(-static_cast<int64_t>(iRef)) - 1].sName;
        if (iRef > 0 && static_cast<size_t>(iRef) <= Pkg.Exports.size())
            return Pkg.Exports[static_cast<size_t>(iRef) - 1].sName;
        return iRef == 0 ? "Class" : "";
    }

    size_t CountClasses(const Package& Pkg)
    {
        size_t Count = 0;
        for (const Export& Exp : Pkg.Exports)
        {
            if (ClassName(Pkg, Exp.iClass) == "Class")
                ++Count;
        }
        return Count;
    }

    std::vector<Sound> Sounds(const Package& Pkg, const std::string& sData)
    {
        std::vector<Sound> Found;
        for (size_t i = 0; i < Pkg.Exports.size(); ++i)
        {
            const Export& Exp = Pkg.Exports[i];
            if (Exp.iSize <= 0 || ClassName(Pkg, Exp.iClass) != "Sound")
                continue;
            //The Sound object's own properties come first; the wave starts at its RIFF tag.
            const size_t Begin = static_cast<size_t>(Exp.iOffset);
            const size_t End = Begin + static_cast<size_t>(Exp.iSize);
            const size_t Start = sData.find("RIFF", Begin);
            if (Start == std::string::npos || Start + 8 > End)
                continue;
            CReader R(sData, Start + 4);
            uint32_t uRiffSize = 0;
            R.U32(uRiffSize);
            //A RIFF header's size field leaves out its own eight bytes.
            const size_t WaveLength = static_cast<size_t>(uRiffSize) + 8;
            Sound Snd;
            Snd.sPath = ObjectPath(Pkg.Exports, i);
            Snd.Offset = Start;
            Snd.Size = WaveLength < End - Start ? WaveLength : End - Start;
            Found.push_back(Snd);
        }
        return Found;
    }

    bool ReadGuid(const std::string& sData, std::string& sGuid)
    {
        CReader R(sData, 4);
        uint16_t uVersion = 0;
        if (!R.U16(uVersion) || uVersion < kFirstGuidVersion || sData.size() < kGuidOffset + kGuidSize)
            return false;
        sGuid = sData.substr(kGuidOffset, kGuidSize);
        return true;
    }

    bool StampGuid(std::string& sData, const std::string& sGuid)
    {
        std::string sOld;
        if (sGuid.size() != kGuidSize || !ReadGuid(sData, sOld))
            return false;
        sData.replace(kGuidOffset, kGuidSize, sGuid);
        return true;
    }

    bool GlobMatch(const std::string& sPattern, const std::string& sName)
    {
        //Iterative wildcard match: remember the last '*' and retry from one character further on.
        size_t p = 0, n = 0, Star = std::string::npos, Resume = 0;
        while (n < sName.size())
        {
            if (p < sPattern.size() && sPattern[p] == '*')
            {
                Star = p++;
                Resume = n;
            }
            else if (p < sPattern.size() && sPattern[p] == sName[n])
            {
                ++p;
                ++n;
            }
            else if (Star != std::string::npos)
            {
                p = Star + 1;
                n = ++Resume;
            }
            else
            {
                return false;
            }
        }
        while (p < sPattern.size() && sPattern[p] == '*')
            ++p;
        return p == sPattern.size();
    }
}
