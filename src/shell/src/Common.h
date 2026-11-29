#pragma once
#include <windows.h>
#include <algorithm>
#include <string>
#include <vector>
using std::min;   // GDI+ headers rely on these when NOMINMAX is defined
using std::max;

namespace mt {

enum class Status { Unseen, Seen, Watching, Dropped };

// CLSIDs (must match package/AppxManifest.xml and scripts/install.ps1)
// Thumbnail provider : {5B0D7F52-3C1A-4E8B-9A64-2F1E8C7D4A10}
// Explorer command   : {A8E4C1B7-6D2F-4F93-8B15-7C3E9D0A2B64}

HMODULE      ModuleHandle();
std::wstring ModuleDir();      // directory containing this DLL (== MovieTagger.exe directory)
std::wstring LocalDataDir();   // %LOCALAPPDATA%\MovieTagger

// Read-only DB lookups. Never throw, never block for long, always return Unseen on any problem.
Status LookupByPath(const std::wstring& path);
Status LookupByIdentity(const std::wstring& fileName, unsigned long long size, long long mtimeUnix);

}  // namespace mt
