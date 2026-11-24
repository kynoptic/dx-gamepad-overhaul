#include "PayloadArchive.h"

#include "InstallManifest.h"

#include <cstdlib>

namespace PayloadArchive
{
    bool Parse(const std::string& sData, Archive& Out, std::string& sError)
    {
        Out = Archive();
        size_t Pos = 0;
        auto NextLine = [&sData, &Pos](std::string& sLine) -> bool
        {
            const size_t End = sData.find('\n', Pos);
            if (End == std::string::npos)
                return false;
            sLine = sData.substr(Pos, End - Pos);
            Pos = End + 1;
            return true;
        };
        std::string sLine;
        if (!NextLine(sLine) || sLine != "DXGO-PAYLOAD 1")
        {
            sError = "not a payload archive of a known version";
            return false;
        }
        size_t DataSize = 0;
        for (;;)
        {
            if (!NextLine(sLine))
            {
                sError = "the archive header has no end";
                return false;
            }
            if (sLine == "end")
                break;
            if (sLine.compare(0, 5, "meta ") == 0)
            {
                const size_t Space = sLine.find(' ', 5);
                if (Space == std::string::npos || Space == 5)
                {
                    sError = "an unreadable meta line: " + sLine;
                    return false;
                }
                Out.Meta.emplace_back(sLine.substr(5, Space - 5), sLine.substr(Space + 1));
                continue;
            }
            if (sLine.compare(0, 5, "file ") == 0)
            {
                const size_t Space = sLine.find(' ', 5);
                const std::string sSize = Space == std::string::npos ? std::string() : sLine.substr(5, Space - 5);
                if (sSize.empty() || sSize.find_first_not_of("0123456789") != std::string::npos || sSize.size() > 12)
                {
                    sError = "an unreadable file line: " + sLine;
                    return false;
                }
                File F;
                F.Size = static_cast<size_t>(std::strtoull(sSize.c_str(), nullptr, 10));
                F.sName = sLine.substr(Space + 1);
                if (!InstallManifest::IsContainedPath(F.sName))
                {
                    sError = "a file name that leaves its folder: " + F.sName;
                    return false;
                }
                F.Offset = DataSize; //made absolute once the header's length is known
                DataSize += F.Size;
                Out.Files.push_back(F);
                continue;
            }
            sError = "an unreadable header line: " + sLine;
            return false;
        }
        if (sData.size() - Pos != DataSize)
        {
            sError = "the archive holds " + std::to_string(sData.size() - Pos) + " bytes of file data, the header lists " +
                     std::to_string(DataSize);
            return false;
        }
        for (File& F : Out.Files)
            F.Offset += Pos;
        return true;
    }

    std::string Meta(const Archive& A, const std::string& sKey)
    {
        for (const auto& KV : A.Meta)
        {
            if (KV.first == sKey)
                return KV.second;
        }
        return std::string();
    }

    std::vector<std::string> MetaAll(const Archive& A, const std::string& sKey)
    {
        std::vector<std::string> Out;
        for (const auto& KV : A.Meta)
        {
            if (KV.first == sKey)
                Out.push_back(KV.second);
        }
        return Out;
    }

    std::vector<File> FilesIn(const Archive& A, const std::string& sFolder)
    {
        std::vector<File> Out;
        const std::string sPrefix = sFolder + "/";
        for (const File& F : A.Files)
        {
            if (F.sName.compare(0, sPrefix.size(), sPrefix) == 0)
                Out.push_back(F);
        }
        return Out;
    }

    const File* Find(const Archive& A, const std::string& sName)
    {
        for (const File& F : A.Files)
        {
            if (F.sName == sName)
                return &F;
        }
        return nullptr;
    }
}
