#pragma once

#include <string>
#include <vector>

// Keeps Setup's report free of the player's account name. Players attach the
// report to a public problem report, and every path under their profile
// folder carries that name, in its long form or its 8.3 short form.
namespace ReportScrub
{
    //Replaces each of Forms (the profile folder's spellings) with %USERPROFILE%,
    //ignoring case; empty forms are skipped, and the longest is replaced first.
    std::wstring Scrub(const std::wstring& sLine, std::vector<std::wstring> Forms);
}
