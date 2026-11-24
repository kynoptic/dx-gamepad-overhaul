// Build shim: Visual Studio Build Tools without the MFC component has no
// afxres.h. res.rc needs only what winres.h provides.
#pragma once
#include <winres.h>
