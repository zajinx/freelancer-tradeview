#include "config.h"

#include <cwchar>
#include <initializer_list>
#include <string>

namespace tv {

Config g_cfg;

namespace {

const wchar_t kSection[] = L"TradeView";

// The text of a file in which Windows does not find the section: one that begins with the three bytes some editors
// mark UTF-8 with, and has the section's name right after them. Empty for any other file.
std::wstring g_marked;

void ReadMarkedFile()
{
    g_marked.clear();
    const HANDLE file = CreateFileW(g_cfg.iniPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    std::string bytes(4, '\0');
    DWORD got = 0;
    if (ReadFile(file, &bytes[0], 4, &got, nullptr) && got == 4 && bytes == "\xEF\xBB\xBF[") {
        const DWORD size = GetFileSize(file, nullptr);
        bytes.resize(size < 1024 * 1024 ? size : 1024 * 1024);
        SetFilePointer(file, 3, nullptr, FILE_BEGIN);
        if (ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &got, nullptr) && got > 0) {
            g_marked.resize(got);  // never more letters than bytes
            g_marked.resize(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(got), &g_marked[0], static_cast<int>(got))));
        }
    }
    CloseHandle(file);
}

std::wstring Trimmed(const std::wstring& text)
{
    const size_t first = text.find_first_not_of(L" \t\r"), last = text.find_last_not_of(L" \t\r");
    return first == std::wstring::npos ? std::wstring() : text.substr(first, last - first + 1);
}

// GetPrivateProfileStringW, and what it would make of such a file without its mark: the first line with that key in
// the first section of that name.
void ReadText(const wchar_t* key, const wchar_t* fallback, wchar_t* text, DWORD size)
{
    if (g_marked.empty()) {
        GetPrivateProfileStringW(kSection, key, fallback, text, size, g_cfg.iniPath);
        return;
    }
    wcsncpy_s(text, size, fallback, _TRUNCATE);
    bool inside = false;
    for (size_t at = 0, end; at < g_marked.size(); at = end + 1) {
        end = g_marked.find(L'\n', at);
        if (end == std::wstring::npos)
            end = g_marked.size();
        const std::wstring line = Trimmed(g_marked.substr(at, end - at));
        if (!line.empty() && line[0] == L'[') {
            if (inside)
                return;
            inside = _wcsicmp(line.substr(1, line.find(L']') - 1).c_str(), kSection) == 0;
            continue;
        }
        const size_t equals = line.find(L'=');
        if (!inside || equals == std::wstring::npos || line[0] == L';' || _wcsicmp(Trimmed(line.substr(0, equals)).c_str(), key) != 0)
            continue;
        std::wstring value = Trimmed(line.substr(equals + 1));
        if (value.size() >= 2 && (value[0] == L'"' || value[0] == L'\'') && value.back() == value[0])
            value = value.substr(1, value.size() - 2);
        wcsncpy_s(text, size, value.c_str(), _TRUNCATE);
        return;
    }
}

int ReadInt(const wchar_t* key, int fallback)
{
    if (g_marked.empty())
        return static_cast<int>(GetPrivateProfileIntW(kSection, key, fallback, g_cfg.iniPath));
    wchar_t text[32] = L"";
    ReadText(key, L"", text, 32);
    return text[0] == L'\0' ? fallback : static_cast<int>(wcstol(text, nullptr, _wcsnicmp(text, L"0x", 2) == 0 ? 16 : 10));
}

// The value's first word, without quotes and without the note that may follow it. Windows hands over all of the line.
struct Word {
    wchar_t text[64] = L"";
    explicit Word(const wchar_t* key)
    {
        wchar_t line[64] = L"";
        ReadText(key, L"", line, 64);
        const wchar_t* const first = line + wcsspn(line, L" \t\"'");
        wcsncpy_s(text, first, wcscspn(first, L" \t\"';#"));
    }
    bool Is(const wchar_t* word) const { return _wcsicmp(text, word) == 0; }
};

// Remembers it for the log, which is not open yet. `readAs` is said after it where that is not what the setting ships with.
void NotUnderstood(const wchar_t* key, const Word& word, const wchar_t* readAs = L"")
{
    char* const said = g_cfg.notUnderstood;
    const size_t used = strlen(said);
    wchar_t item[64] = L"";
    _snwprintf_s(item, _TRUNCATE, L"%s%s = %.24s%s", used > 0 ? L", " : L"", key, word.text, readAs);
    if (word.text[0] != L'\0' && WideCharToMultiByte(CP_UTF8, 0, item, -1, said + used, static_cast<int>(sizeof(g_cfg.notUnderstood) - used), nullptr, nullptr) == 0)
        said[used] = '\0';  // no room for it
}

// `on` is the setting's own word for it; `any` whether the usual ones count as well.
bool ReadSwitch(const wchar_t* key, bool usual, const wchar_t* on = L"on", bool any = true)
{
    const Word word(key);
    if (word.Is(on) || (any && (word.Is(L"on") || word.Is(L"yes") || word.Is(L"true") || word.Is(L"1"))))
        return true;
    if (word.Is(L"off") || word.Is(L"no") || word.Is(L"false") || word.Is(L"0"))
        return false;
    NotUnderstood(key, word);
    return usual;
}

// For a setting that is one of a few words. The number of the one it is, or that of the word it ships with.
int ReadChoice(const wchar_t* key, int usual, std::initializer_list<const wchar_t*> words)
{
    const Word word(key);
    int number = 0;
    for (const wchar_t* const one : words) {
        if (word.Is(one))
            return number;
        ++number;
    }
    NotUnderstood(key, word);
    return usual;
}

// modules = auto or all. A word that is neither ("off", for one) means all: whoever wrote it did not want what the setting ships
// with, and a page that is on by mistake does no harm, while one that is off by mistake is missed.
bool ReadAllModules()
{
    const wchar_t* const key = L"modules";
    const Word word(key);
    if (word.text[0] == L'\0' || word.Is(L"auto"))
        return false;
    if (!word.Is(L"all"))
        NotUnderstood(key, word, L" (read as all)");
    return true;
}

double ReadNumber(const wchar_t* key, double usual, double low, double high)
{
    const Word word(key);
    wchar_t* end = nullptr;
    const double value = wcstod(word.text, &end);
    if (end != word.text && *end == L'\0' && value >= low && value <= high)  // "nan" is neither
        return value;
    NotUnderstood(key, word);
    return usual;
}

}  // namespace

void LoadConfig(HMODULE self)
{
    DWORD length = GetModuleFileNameW(self, g_cfg.iniPath, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        g_cfg.iniPath[0] = L'\0';
        return;
    }
    wchar_t* dot = wcsrchr(g_cfg.iniPath, L'.');
    if (dot == nullptr || wcslen(dot) < 4) {
        g_cfg.iniPath[0] = L'\0';
        return;
    }
    wcscpy_s(dot, 5, L".ini");  // TradeView.dll -> TradeView.ini, same length

    g_cfg.iniFound = GetFileAttributesW(g_cfg.iniPath) != INVALID_FILE_ATTRIBUTES;
    if (!g_cfg.iniFound)
        return;

    ReadMarkedFile();

    // Any key but those the window itself needs: 1 to 6 are the mouse's buttons, and Esc closes it. The hotkey never
    // reaches the game, and neither would they.
    const int hotkey = static_cast<int>(ReadNumber(L"hotkey", g_cfg.hotkey, VK_XBUTTON2 + 1, 255));
    if (hotkey != VK_ESCAPE)
        g_cfg.hotkey = hotkey;
    else
        NotUnderstood(L"hotkey", Word(L"hotkey"));

    g_cfg.uiScale = static_cast<float>(ReadNumber(L"ui_scale", g_cfg.uiScale, 0.0, 4.0));
    g_cfg.mouseSpeed = static_cast<float>(ReadNumber(L"mouse_speed", g_cfg.mouseSpeed, 0.1, 10.0));
    g_cfg.logLevel = static_cast<int>(ReadNumber(L"log_level", g_cfg.logLevel, -1000.0, 1000.0));
    g_cfg.diagnostics = ReadSwitch(L"diagnostics", g_cfg.diagnostics);
    g_cfg.diagnosticsTab = ReadSwitch(L"diagnostics_tab", g_cfg.diagnosticsTab);

    g_cfg.gameFont = ReadChoice(L"font", 0, {L"game", L"system"}) == 0;
    g_cfg.fadeMs = static_cast<int>(ReadNumber(L"fade_ms", g_cfg.fadeMs, 0.0, 2000.0));

    g_cfg.testFaultFrame = ReadInt(L"test_fault_frame", 0);
    g_cfg.testFaultThrow = ReadInt(L"test_fault_throw", 0) != 0;
    g_cfg.testFaultStack = ReadInt(L"test_fault_stack", 0);
    ReadText(L"test_exe_dir", L"", g_cfg.testExeDir, MAX_PATH);
    g_cfg.testDataDelayMs = ReadInt(L"test_data_delay_ms", 0);

    ReadText(L"test_save_dir", L"", g_cfg.testSaveDir, MAX_PATH);
    g_cfg.testSaveFaults = ReadInt(L"test_save_faults", 0) != 0;

    g_cfg.showAll = ReadChoice(L"show", 0, {L"visited", L"all"}) == 1;

    g_cfg.sounds = ReadSwitch(L"sounds", g_cfg.sounds, L"game");
    g_cfg.soundVolume = static_cast<float>(ReadNumber(L"sound_volume", g_cfg.soundVolume, 0.0, 4.0));
    g_cfg.testSoundSilent = ReadInt(L"test_sound_silent", 0) != 0;

    g_cfg.remember = ReadSwitch(L"remember", g_cfg.remember);
    g_cfg.economy = static_cast<EconomyMode>(ReadChoice(L"economy", static_cast<int>(g_cfg.economy), {L"off", L"preview", L"on"}));
    g_cfg.economyStrength = static_cast<float>(ReadNumber(L"economy_strength", g_cfg.economyStrength, 0.25, 2.0));
    g_cfg.allModules = ReadAllModules();
    g_cfg.waypoints = ReadSwitch(L"waypoints", g_cfg.waypoints);

    g_cfg.liveProbe = ReadSwitch(L"live", g_cfg.liveProbe, L"probe", false);
    g_cfg.testEconomyFactor = static_cast<float>(ReadNumber(L"test_economy_factor", 0.0, 0.0, 20.0));
    g_cfg.mouseMode = static_cast<MouseMode>(ReadChoice(L"mouse", static_cast<int>(MouseMode::Auto), {L"auto", L"dinput", L"window"}));
    g_marked = std::wstring();
}

}  // namespace tv
