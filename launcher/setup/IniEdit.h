#pragma once

#include <string>
#include <vector>

// The two ini edits Setup makes. Text is the file's bytes.
namespace IniEdit
{
    struct Result
    {
        bool bOk = false;
        std::string sText;
        std::string sError;
    };

    //The overhaul's own ini, seeded from the player's Community Update ini:
    //Paths=<sOurPath> becomes the first package path in [Core.System], so the
    //overhaul's DeusEx.u shadows Transcended's, and [DeusExe] SubtitleFix is
    //False, since the launcher's subtitle hook hides Revision Framework's
    //windows. Running it on its own output changes nothing. Keeps the
    //input's line endings: CRLF when it has any, else LF.
    Result ForGame(const std::string& sIni, const std::string& sOurPath);

    //The compile's DeusEx.ini, as merge/build.py writes it: every Paths line,
    //commented or not, is replaced by Paths at the first one, and
    //TranscendedModels is compiled ahead of DeusEx. Always CRLF.
    Result ForBuild(const std::string& sIni, const std::vector<std::string>& Paths);

    //The package of [Engine.Engine] GameRenderDevice ("PathTracerDrv" for
    //PathTracerDrv.PathTracerRenderDevice), or empty. An ini copied from
    //another install can name a renderer this game doesn't have.
    std::string RenderDevicePackage(const std::string& sIni);
}
