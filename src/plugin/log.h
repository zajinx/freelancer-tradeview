#pragma once

#include <windows.h>
#include <cstddef>

namespace tv {

// Opens %LOCALAPPDATA%\TradeView\TradeView.log, replacing the previous run's file. After 16 MB it says that
// it is full, once, and takes nothing more until the next run.
// Uses kernel32 only, so it is safe to call from DllMain.
void LogOpen();

// Writes one timestamped line. Safe from any thread; does nothing if the log could not be opened.
void Log(const char* format, ...);

// Same, but only when log_level is 2. Nothing in this version uses it, so every log_level writes the same log.
void LogVerbose(const char* format, ...);

const wchar_t* LogPath();

// Describes where an address lives: "dinput8.dll+0x1234", "private memory 0x00E20140" or "0x00000000".
const char* DescribeAddress(const void* address, char* buffer, size_t size);

// True if the address lies inside a loaded DLL of this file name (there can be two: one in the game's folder that hands on to Windows' own).
bool AddressInDllNamed(const void* address, const char* name);

// Logs where a COM object's method table lives and which module each of its first `slots` methods
// is in, e.g. "IDirect3D8 0x...: table at d3d8.dll+0x1234; methods 0-14 d3d8.dll, 15 apphelp.dll".
// This is how we learn what else has already put itself between the game and Direct3D.
void LogObjectLayout(const char* what, const void* object, unsigned slots);

}  // namespace tv
