#include "doctest.h"
#include "ReportScrub.h"

#include <string>
#include <vector>

namespace
{
    const std::wstring kLong = L"D:\\Profiles\\Player Name";
    const std::wstring kShort = L"D:\\Profiles\\PLAYER~1";
}

TEST_CASE("ReportScrub hides the profile folder in its long form")
{
    CHECK(ReportScrub::Scrub(L"work folder D:\\Profiles\\Player Name\\AppData\\Local\\Temp\\DXGO-1", {kLong, kShort}) ==
          L"work folder %USERPROFILE%\\AppData\\Local\\Temp\\DXGO-1");
}

TEST_CASE("ReportScrub hides the profile folder in its short form")
{
    CHECK(ReportScrub::Scrub(L"work folder D:\\Profiles\\PLAYER~1\\AppData\\Local\\Temp\\DXGO-1", {kLong, kShort}) ==
          L"work folder %USERPROFILE%\\AppData\\Local\\Temp\\DXGO-1");
}

TEST_CASE("ReportScrub hides both forms in one line, whatever their case")
{
    CHECK(ReportScrub::Scrub(L"from d:\\profiles\\player name\\x to D:\\PROFILES\\player~1\\y", {kLong, kShort}) ==
          L"from %USERPROFILE%\\x to %USERPROFILE%\\y");
}

TEST_CASE("ReportScrub leaves a line without the profile folder as it is")
{
    CHECK(ReportScrub::Scrub(L"build: 1187 classes, expected 1187", {kLong, kShort}) == L"build: 1187 classes, expected 1187");
    CHECK(ReportScrub::Scrub(L"D:\\Games\\Deus Ex", {kLong, kShort}) == L"D:\\Games\\Deus Ex");
}

TEST_CASE("ReportScrub skips empty forms and replaces the longer of two overlapping ones whole")
{
    CHECK(ReportScrub::Scrub(L"D:\\Profiles\\Player Name\\x", {L"", L"D:\\Profiles\\Player", kLong}) == L"%USERPROFILE%\\x");
    CHECK(ReportScrub::Scrub(L"nothing here", {}) == L"nothing here");
}
