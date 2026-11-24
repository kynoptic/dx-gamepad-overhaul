#include "doctest.h"
#include "PayloadArchive.h"

#include <string>

namespace
{
    std::string Sample()
    {
        return "DXGO-PAYLOAD 1\n"
               "meta version 0.9.0\n"
               "meta pad_sound DeusExSounds.Weapons.*\n"
               "meta pad_sound DeusExSounds.Generic.DryFire\n"
               "file 5 patches/A.uc.patch\n"
               "file 0 classes/Empty.uc\n"
               "file 3 files/Deus Ex Gamepad Overhaul.int\n"
               "end\n"
               "hello"
               "abc";
    }
}

TEST_CASE("PayloadArchive reads its metadata and finds each file's bytes")
{
    const std::string sData = Sample();
    PayloadArchive::Archive A;
    std::string sError;
    REQUIRE(PayloadArchive::Parse(sData, A, sError));
    CHECK(PayloadArchive::Meta(A, "version") == "0.9.0");
    CHECK(PayloadArchive::MetaAll(A, "pad_sound").size() == 2);
    CHECK(PayloadArchive::MetaAll(A, "pad_sound")[1] == "DeusExSounds.Generic.DryFire");
    CHECK(PayloadArchive::Meta(A, "missing").empty());
    REQUIRE(A.Files.size() == 3);
    CHECK(sData.substr(A.Files[0].Offset, A.Files[0].Size) == "hello");
    CHECK(A.Files[1].Size == 0);
    CHECK(A.Files[2].sName == "files/Deus Ex Gamepad Overhaul.int");
    CHECK(sData.substr(A.Files[2].Offset, A.Files[2].Size) == "abc");
}

TEST_CASE("PayloadArchive lists the files under one folder")
{
    PayloadArchive::Archive A;
    std::string sError;
    REQUIRE(PayloadArchive::Parse(Sample(), A, sError));
    CHECK(PayloadArchive::FilesIn(A, "patches").size() == 1);
    CHECK(PayloadArchive::FilesIn(A, "files").size() == 1);
    CHECK(PayloadArchive::FilesIn(A, "file").empty());
    const PayloadArchive::File* pFile = PayloadArchive::Find(A, "files/Deus Ex Gamepad Overhaul.int");
    REQUIRE(pFile != nullptr);
    CHECK(pFile->Size == 3);
    CHECK(PayloadArchive::Find(A, "files/none") == nullptr);
}

TEST_CASE("PayloadArchive refuses an archive whose files run past its end")
{
    PayloadArchive::Archive A;
    std::string sError;
    const std::string sData = Sample();
    CHECK_FALSE(PayloadArchive::Parse(sData.substr(0, sData.size() - 1), A, sError));
    CHECK_FALSE(sError.empty());
}

TEST_CASE("PayloadArchive refuses extra bytes after the last file")
{
    PayloadArchive::Archive A;
    std::string sError;
    CHECK_FALSE(PayloadArchive::Parse(Sample() + "x", A, sError));
}

TEST_CASE("PayloadArchive refuses names that leave their folder and unreadable headers")
{
    PayloadArchive::Archive A;
    std::string sError;
    CHECK_FALSE(PayloadArchive::Parse("DXGO-PAYLOAD 1\nfile 1 ../x\nend\nx", A, sError));
    CHECK_FALSE(PayloadArchive::Parse("DXGO-PAYLOAD 1\nfile 1 C:/x\nend\nx", A, sError));
    CHECK_FALSE(PayloadArchive::Parse("DXGO-PAYLOAD 1\nfile x y\nend\n", A, sError));
    CHECK_FALSE(PayloadArchive::Parse("DXGO-PAYLOAD 1\nwhat\nend\n", A, sError));
    CHECK_FALSE(PayloadArchive::Parse("DXGO-PAYLOAD 1\nmeta version 1\n", A, sError));
    CHECK_FALSE(PayloadArchive::Parse("DXGO-PAYLOAD 2\nend\n", A, sError));
    CHECK_FALSE(PayloadArchive::Parse("", A, sError));
}
