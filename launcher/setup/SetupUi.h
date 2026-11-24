#pragma once

#include <string>
#include <vector>

#pragma warning(push, 0)
#include <windows.h>
#pragma warning(pop)

// The installer's pages, drawn with Windows' own task dialogs.
namespace SetupUi
{
    //Args are the command line's arguments after the program name, with
    //any /payload pair already removed. Returns the process exit code.
    int Run(HINSTANCE hInstance, const std::vector<std::wstring>& Args, const std::wstring& sPayloadFile);
}
