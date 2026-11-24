#pragma once

#include <string>
#include <vector>

// Pure text operations Setup uses to assemble DeusEx's sources from the
// player's Transcended export: the strict patch applier and the two edits
// merge/build.py makes. Text is latin-1, one byte per character, held in
// std::string. ApplyPatch is a port of apply_patch in merge/uc_patches.py and
// must accept exactly what that function accepts; the release script checks
// the two builds agree byte for byte.
namespace UcSource
{
    struct Result
    {
        bool bOk = false;
        std::string sText;  //the new text when bOk
        std::string sError; //what failed, naming the class, when !bOk
    };

    //sName is the class file name the patch must be for ("DeusExPlayer.uc");
    //sBase and sPatch use LF line endings. Every context and removed line
    //must match sBase at the line its hunk names: no fuzz, no offset search.
    Result ApplyPatch(const std::string& sName, const std::string& sBase, const std::string& sPatch);

    //Inserts "\r\n#exec OBJ LOAD FILE=<pkg>\r\n" after the class declaration
    //of a CRLF source, as merge/build.py's add_obj_load does.
    Result AddObjLoad(const std::string& sCrlfSource, const std::string& sPackage);

    std::string NormalizeLf(const std::string& sText);
    std::string ToCrlf(const std::string& sText); //LF or CRLF in, CRLF out

    //The exported class file a patch file is for ("deusexplayer.uc.patch" ->
    //"DeusExPlayer.uc"), matched case-insensitively; empty when none is.
    std::string PatchTarget(const std::vector<std::string>& ExportedNames, const std::string& sPatchFileName);
}
