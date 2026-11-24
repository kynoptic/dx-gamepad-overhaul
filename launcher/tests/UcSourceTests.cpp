#include "doctest.h"
#include "UcSource.h"

#include <string>
#include <vector>

// The patch texts below are merge/uc_patches.py's make_patch output for the
// same edits merge/test_uc_patches.py makes, so the C++ applier is tested
// against the format the repository's patches are written in.
namespace
{
    std::string Join(const std::vector<std::string>& Lines)
    {
        std::string s;
        for (const std::string& Line : Lines)
            s += Line + "\n";
        return s;
    }

    std::vector<std::string> Base40()
    {
        std::vector<std::string> Lines;
        for (int i = 1; i <= 40; ++i)
            Lines.push_back("line " + std::to_string(i));
        return Lines;
    }

    std::string WithoutFinalNewline(const std::string& s)
    {
        return s.substr(0, s.size() - 1);
    }

    const std::string kChangeMiddlePatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -17,7 +17,7 @@\n"
        " line 17\n"
        " line 18\n"
        " line 19\n"
        "-line 20\n"
        "+changed\n"
        " line 21\n"
        " line 22\n"
        " line 23\n";

    const std::string kInsertStartDeleteEndPatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -1,3 +1,4 @@\n"
        "+first\n"
        " line 1\n"
        " line 2\n"
        " line 3\n"
        "@@ -35,6 +36,3 @@\n"
        " line 35\n"
        " line 36\n"
        " line 37\n"
        "-line 38\n"
        "-line 39\n"
        "-line 40\n";

    const std::string kSeveralHunksPatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -1,6 +1,6 @@\n"
        " line 1\n"
        " line 2\n"
        "-line 3\n"
        "+a\n"
        " line 4\n"
        " line 5\n"
        " line 6\n"
        "@@ -18,7 +18,7 @@\n"
        " line 18\n"
        " line 19\n"
        " line 20\n"
        "-line 21\n"
        "+b\n"
        " line 22\n"
        " line 23\n"
        " line 24\n"
        "@@ -33,6 +33,7 @@\n"
        " line 33\n"
        " line 34\n"
        " line 35\n"
        "+c\n"
        " line 36\n"
        " line 37\n"
        " line 38\n";

    const std::string kDropFinalNewlinePatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -37,4 +37,4 @@\n"
        " line 37\n"
        " line 38\n"
        " line 39\n"
        "-line 40\n"
        "+line 40\n"
        "\\ No newline at end of file\n";

    const std::string kAddFinalNewlinePatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -37,4 +37,4 @@\n"
        " line 37\n"
        " line 38\n"
        " line 39\n"
        "-line 40\n"
        "\\ No newline at end of file\n"
        "+line 40\n";

    const std::string kNoFinalNewlineBothSidesPatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -37,4 +37,4 @@\n"
        " line 37\n"
        " line 38\n"
        " line 39\n"
        "-line 40\n"
        "\\ No newline at end of file\n"
        "+last\n"
        "\\ No newline at end of file\n";

    const std::string kEmptyBasePatch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -0,0 +1 @@\n"
        "+class New extends Object;\n";

    const std::string kLatin1Patch = "--- a/X.uc\n"
        "+++ b/X.uc\n"
        "@@ -1,3 +1,3 @@\n"
        " a\n"
        " caf\xE9\n"
        "-b\n"
        "+\xA9 2000\n";

    void CheckApplies(const std::string& sBase, const std::string& sPatch, const std::string& sExpected)
    {
        const UcSource::Result Res = UcSource::ApplyPatch("X.uc", sBase, sPatch);
        INFO(Res.sError);
        REQUIRE(Res.bOk);
        CHECK(Res.sText == sExpected);
    }
}

TEST_CASE("UcSource applies a hunk that changes a line in the middle")
{
    std::vector<std::string> New = Base40();
    New[19] = "changed";
    CheckApplies(Join(Base40()), kChangeMiddlePatch, Join(New));
}

TEST_CASE("UcSource applies an insert at the start and a delete at the end")
{
    std::vector<std::string> New = Base40();
    New.insert(New.begin(), "first");
    New.resize(New.size() - 3);
    CheckApplies(Join(Base40()), kInsertStartDeleteEndPatch, Join(New));
}

TEST_CASE("UcSource applies several hunks in order")
{
    std::vector<std::string> New = Base40();
    New[2] = "a";
    New[20] = "b";
    New.insert(New.begin() + 35, "c");
    CheckApplies(Join(Base40()), kSeveralHunksPatch, Join(New));
}

TEST_CASE("UcSource honours a missing final newline on either side")
{
    const std::string sBase = Join(Base40());
    CheckApplies(sBase, kDropFinalNewlinePatch, WithoutFinalNewline(sBase));
    CheckApplies(WithoutFinalNewline(sBase), kAddFinalNewlinePatch, sBase);
    std::vector<std::string> Last = Base40();
    Last[39] = "last";
    CheckApplies(WithoutFinalNewline(sBase), kNoFinalNewlineBothSidesPatch, WithoutFinalNewline(Join(Last)));
}

TEST_CASE("UcSource applies a patch to an empty base")
{
    CheckApplies("", kEmptyBasePatch, "class New extends Object;\n");
}

TEST_CASE("UcSource keeps latin-1 bytes unchanged")
{
    CheckApplies("a\ncaf\xE9\nb\n", kLatin1Patch, "a\ncaf\xE9\n\xA9 2000\n");
}

TEST_CASE("UcSource returns the base unchanged for an empty patch")
{
    CheckApplies(Join(Base40()), "", Join(Base40()));
}

TEST_CASE("UcSource refuses a hunk whose context moved, naming the class and the hunk")
{
    std::vector<std::string> Moved = Base40();
    Moved[18] = "upstream edit";
    const UcSource::Result Res = UcSource::ApplyPatch("X.uc", Join(Moved), kChangeMiddlePatch);
    CHECK_FALSE(Res.bOk);
    CHECK(Res.sError.find("X.uc") != std::string::npos);
    CHECK(Res.sError.find("hunk 1") != std::string::npos);
}

TEST_CASE("UcSource refuses a patch written for another class")
{
    const UcSource::Result Res = UcSource::ApplyPatch("Y.uc", Join(Base40()), kChangeMiddlePatch);
    CHECK_FALSE(Res.bOk);
    CHECK(Res.sError.find("Y.uc") != std::string::npos);
}

TEST_CASE("UcSource refuses a truncated hunk")
{
    // The Python test drops the patch's last three lines.
    const std::string sTruncated = kChangeMiddlePatch.substr(0, kChangeMiddlePatch.rfind(" line 21\n"));
    const UcSource::Result Res = UcSource::ApplyPatch("X.uc", Join(Base40()), sTruncated);
    CHECK_FALSE(Res.bOk);
}

TEST_CASE("UcSource refuses a hunk that reaches past the end of the base")
{
    std::vector<std::string> Short = Base40();
    Short.resize(20);
    const UcSource::Result Res = UcSource::ApplyPatch("X.uc", Join(Short), kChangeMiddlePatch);
    CHECK_FALSE(Res.bOk);
}

TEST_CASE("UcSource refuses hunks that overlap")
{
    const std::string sTwice = kChangeMiddlePatch + kChangeMiddlePatch.substr(kChangeMiddlePatch.find("@@"));
    const UcSource::Result Res = UcSource::ApplyPatch("X.uc", Join(Base40()), sTwice);
    CHECK_FALSE(Res.bOk);
    CHECK(Res.sError.find("hunk 2") != std::string::npos);
}

TEST_CASE("UcSource refuses a line that is not part of a hunk")
{
    const std::string sBad = "--- a/X.uc\n+++ b/X.uc\n@@ -1,1 +1,1 @@\n?line 1\n";
    CHECK_FALSE(UcSource::ApplyPatch("X.uc", Join(Base40()), sBad).bOk);
}

TEST_CASE("UcSource converts between LF and CRLF without doubling carriage returns")
{
    CHECK(UcSource::NormalizeLf("a\r\nb\nc\r\n") == "a\nb\nc\n");
    CHECK(UcSource::ToCrlf("a\nb\r\nc") == "a\r\nb\r\nc");
}

TEST_CASE("UcSource adds #exec OBJ LOAD after a one-line class declaration")
{
    const UcSource::Result Res = UcSource::AddObjLoad(
        "//=====\r\n// Header\r\nclass DeusExScopeView extends Window;\r\n\r\nvar int A;\r\n", "TranscendedUI");
    REQUIRE(Res.bOk);
    CHECK(Res.sText ==
        "//=====\r\n// Header\r\nclass DeusExScopeView extends Window;\r\n"
        "\r\n#exec OBJ LOAD FILE=TranscendedUI\r\n"
        "\r\nvar int A;\r\n");
}

TEST_CASE("UcSource adds #exec OBJ LOAD after a declaration that spans lines, whatever its case")
{
    const UcSource::Result Res = UcSource::AddObjLoad(
        "CLASS PersonaScrollAreaWindow Expands Engine.Window\r\n\tconfig(user);\r\nvar int A;\r\n", "TranscendedUI");
    REQUIRE(Res.bOk);
    CHECK(Res.sText ==
        "CLASS PersonaScrollAreaWindow Expands Engine.Window\r\n\tconfig(user);\r\n"
        "\r\n#exec OBJ LOAD FILE=TranscendedUI\r\n"
        "var int A;\r\n");
}

TEST_CASE("UcSource ignores the word class inside a comment before the declaration")
{
    const UcSource::Result Res = UcSource::AddObjLoad(
        "// class notes; see below\r\nclass A extends B;\r\n", "P");
    REQUIRE(Res.bOk);
    CHECK(Res.sText == "// class notes; see below\r\nclass A extends B;\r\n\r\n#exec OBJ LOAD FILE=P\r\n");
}

TEST_CASE("UcSource reports a source with no class declaration")
{
    CHECK_FALSE(UcSource::AddObjLoad("var int A;\r\n", "P").bOk);
}

TEST_CASE("UcSource matches a patch file to its exported class whatever the case")
{
    const std::vector<std::string> Exported = {"DeusExPlayer.uc", "HUDObjectBelt.uc"};
    CHECK(UcSource::PatchTarget(Exported, "deusexplayer.uc.patch") == "DeusExPlayer.uc");
    CHECK(UcSource::PatchTarget(Exported, "HUDObjectBelt.uc.patch") == "HUDObjectBelt.uc");
    CHECK(UcSource::PatchTarget(Exported, "Gone.uc.patch").empty());
    CHECK(UcSource::PatchTarget(Exported, "README.txt").empty());
}
