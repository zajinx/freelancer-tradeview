// TradeView.dll entry point.
//
// Freelancer loads every DLL named in EXE\dacom.ini [Libraries]. All that happens here is: read
// the ini, open the log, and redirect one import so we hear about Direct3DCreate8. Dear ImGui,
// DirectInput and everything else start later, on the first rendered frame.

#include <windows.h>

#include <cwchar>

#include "config.h"
#include "hooks/d3d8_hook.h"
#include "log.h"
#include "version.h"

namespace {

bool HostIsFreelancer(wchar_t* path, DWORD size)
{
    const DWORD length = GetModuleFileNameW(nullptr, path, size);
    if (length == 0 || length >= size)
        return false;
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name != nullptr ? name + 1 : path;
    return _wcsicmp(name, L"Freelancer.exe") == 0;
}

// A path as the log takes it, in UTF-8: with %ls a letter outside Latin-1 costs the whole line. On the
// stack and by kernel32 alone, which is what is safe while DLLs are being loaded.
struct Utf8 {
    char text[MAX_PATH * 3] = "";
    explicit Utf8(const wchar_t* path)
    {
        if (WideCharToMultiByte(CP_UTF8, 0, path, -1, text, sizeof(text), nullptr, nullptr) == 0)
            text[0] = '\0';
    }
};

// When this DLL was linked, in UTC: the linker writes it into the DLL's header, which is in memory with the rest of
// it. (__DATE__ would be when this one file was last compiled, and that can be hours earlier.)
SYSTEMTIME LinkedAt(HMODULE module)
{
    const BYTE* const image = reinterpret_cast<const BYTE*>(module);
    const auto* const header = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
    ULARGE_INTEGER ticks;  // from seconds since 1970 to Windows' count since 1601
    ticks.QuadPart = (header->FileHeader.TimeDateStamp + 11644473600ull) * 10000000ull;
    const FILETIME time = {ticks.LowPart, ticks.HighPart};
    SYSTEMTIME utc = {};
    FileTimeToSystemTime(&time, &utc);
    return utc;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID /*reserved*/)
{
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;

    // Loaded by something other than the game (a tool, the dedicated server): do nothing at all.
    wchar_t host[MAX_PATH] = L"";
    if (!HostIsFreelancer(host, MAX_PATH))
        return TRUE;

    // The hooks point into this module, so it must never be unloaded while the game runs.
    HMODULE pinned = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                       reinterpret_cast<LPCWSTR>(&DllMain), &pinned);

    tv::LoadConfig(module);
    tv::LogOpen();
    const SYSTEMTIME built = LinkedAt(module);
    tv::Log("TradeView " TV_VERSION_STRING " (" TV_STAGE_STRING "), built %04u-%02u-%02u %02u:%02u:%02u UTC", built.wYear, built.wMonth, built.wDay,
            built.wHour, built.wMinute, built.wSecond);
    tv::Log("host: %s", Utf8(host).text);
    const tv::Config& cfg = tv::g_cfg;
    tv::Log("settings: %s %s; show %s, hotkey %d, ui_scale %.2f, font %s, fade_ms %d, sounds %s, sound_volume %.2f, remember %s, economy %s, "
            "economy_strength %.2f, modules %s, waypoints %s, mouse_speed %.2f, mouse %s, log_level %d, diagnostics %d, diagnostics_tab %d, live %s",
            Utf8(cfg.iniPath).text, cfg.iniFound ? "read" : "not found, using defaults", cfg.showAll ? "all" : "visited", cfg.hotkey, cfg.uiScale,
            cfg.gameFont ? "game" : "system", cfg.fadeMs, cfg.sounds ? "game" : "off", cfg.soundVolume, cfg.remember ? "on" : "off",
            cfg.economy == tv::EconomyMode::Off ? "off" : cfg.economy == tv::EconomyMode::On ? "on" : "preview", cfg.economyStrength,
            cfg.allModules ? "all" : "auto", cfg.waypoints ? "on" : "off", cfg.mouseSpeed,
            cfg.mouseMode == tv::MouseMode::Auto ? "auto" : cfg.mouseMode == tv::MouseMode::DirectInput ? "dinput" : "window",
            cfg.logLevel, cfg.diagnostics ? 1 : 0, cfg.diagnosticsTab ? 1 : 0, cfg.liveProbe ? "probe" : "off");
    if (cfg.notUnderstood[0] != '\0')
        tv::Log("settings: not understood, and left as they ship: %s", cfg.notUnderstood);

    tv::d3d::InstallCreateHook();  // logs its own outcome; on failure the overlay simply stays off
    return TRUE;
}
