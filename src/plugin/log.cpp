#include "log.h"

#include "config.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace tv {
namespace {

CRITICAL_SECTION g_lock;
bool g_lockReady = false;
HANDLE g_file = INVALID_HANDLE_VALUE;
wchar_t g_path[MAX_PATH + 64] = L"";
const DWORD kMostBytes = 16 * 1024 * 1024;  // then it stops, so that a line that comes again and again cannot fill the disk
DWORD g_bytes = 0;                          // written since the log was opened

void WriteLine(const char* format, va_list args)
{
    if (g_file == INVALID_HANDLE_VALUE)
        return;

    char line[1200];
    SYSTEMTIME now;
    GetLocalTime(&now);
    int used = _snprintf_s(line, 48, _TRUNCATE, "%02u:%02u:%02u.%03u [%5lu] ",
                           now.wHour, now.wMinute, now.wSecond, now.wMilliseconds, GetCurrentThreadId());
    if (used < 0)
        used = 0;

    const size_t room = sizeof(line) - static_cast<size_t>(used) - 2;  // keep space for "\r\n"
    int written = _vsnprintf_s(line + used, room, _TRUNCATE, format, args);
    if (written < 0)
        written = static_cast<int>(strlen(line + used));

    size_t length = static_cast<size_t>(used + written);
    line[length++] = '\r';
    line[length++] = '\n';

    EnterCriticalSection(&g_lock);
    if (g_bytes < kMostBytes) {
        DWORD done = 0;
        WriteFile(g_file, line, static_cast<DWORD>(length), &done, nullptr);
        g_bytes += static_cast<DWORD>(length);
        if (g_bytes >= kMostBytes) {
            written = _snprintf_s(line + used, room, _TRUNCATE, "TradeView's log is full (%lu MB): nothing more is written to it until the game is started again\r\n", kMostBytes / (1024 * 1024));
            if (written > 0)
                WriteFile(g_file, line, static_cast<DWORD>(used + written), &done, nullptr);
        }
    }
    LeaveCriticalSection(&g_lock);
}

}  // namespace

void LogOpen()
{
    if (!g_lockReady) {
        InitializeCriticalSection(&g_lock);
        g_lockReady = true;
    }
    if (g_file != INVALID_HANDLE_VALUE)
        return;

    wchar_t base[MAX_PATH] = L"";
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        length = GetTempPathW(MAX_PATH, base);
        if (length == 0 || length >= MAX_PATH)
            return;
        if (base[length - 1] == L'\\')
            base[length - 1] = L'\0';
    }

    swprintf_s(g_path, L"%s\\TradeView", base);
    CreateDirectoryW(g_path, nullptr);  // fails harmlessly if it already exists
    wcscat_s(g_path, L"\\TradeView.log");

    g_file = CreateFileW(g_path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr,
                         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    g_bytes = 0;
}

void Log(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    WriteLine(format, args);
    va_end(args);
}

void LogVerbose(const char* format, ...)
{
    if (g_cfg.logLevel < 2)
        return;
    va_list args;
    va_start(args, format);
    WriteLine(format, args);
    va_end(args);
}

const wchar_t* LogPath()
{
    return g_path;
}

const char* DescribeAddress(const void* address, char* buffer, size_t size)
{
    MEMORY_BASIC_INFORMATION info = {};
    if (address == nullptr || VirtualQuery(address, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT) {
        _snprintf_s(buffer, size, _TRUNCATE, "0x%p", address);
        return buffer;
    }

    char path[MAX_PATH] = "";
    if (info.Type == MEM_IMAGE && GetModuleFileNameA(static_cast<HMODULE>(info.AllocationBase), path, MAX_PATH) != 0) {
        const char* name = strrchr(path, '\\');
        name = name ? name + 1 : path;
        const size_t offset = static_cast<const BYTE*>(address) - static_cast<const BYTE*>(info.AllocationBase);
        _snprintf_s(buffer, size, _TRUNCATE, "%s+0x%zX", name, offset);
    } else {
        _snprintf_s(buffer, size, _TRUNCATE, "private memory 0x%p", address);
    }
    return buffer;
}

namespace {

// Short owner name for an address: the module's file name, or "private memory" / "unmapped".
void OwnerName(const void* address, char* buffer, size_t size)
{
    MEMORY_BASIC_INFORMATION info = {};
    if (address == nullptr || VirtualQuery(address, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT) {
        _snprintf_s(buffer, size, _TRUNCATE, "unmapped");
        return;
    }
    char path[MAX_PATH] = "";
    if (info.Type == MEM_IMAGE && GetModuleFileNameA(static_cast<HMODULE>(info.AllocationBase), path, MAX_PATH) != 0) {
        const char* name = strrchr(path, '\\');
        _snprintf_s(buffer, size, _TRUNCATE, "%s", name ? name + 1 : path);
    } else {
        _snprintf_s(buffer, size, _TRUNCATE, "private memory");
    }
}

}  // namespace

void LogObjectLayout(const char* what, const void* object, unsigned slots)
{
    if (object == nullptr)
        return;
    void* const* table = *static_cast<void* const* const*>(object);

    MEMORY_BASIC_INFORMATION info = {};
    if (table == nullptr || VirtualQuery(table, &info, sizeof(info)) == 0 || info.State != MEM_COMMIT) {
        Log("%s %p: method table pointer %p is not readable", what, object, static_cast<const void*>(table));
        return;
    }
    const size_t readable = (static_cast<const BYTE*>(info.BaseAddress) + info.RegionSize - reinterpret_cast<const BYTE*>(table)) / sizeof(void*);
    if (slots > readable)
        slots = static_cast<unsigned>(readable);

    char line[700];
    char where[96];
    int used = _snprintf_s(line, sizeof(line), _TRUNCATE, "%s %p: method table at %s; methods ", what, object,
                           DescribeAddress(table, where, sizeof(where)));
    if (used < 0)
        return;

    // Runs of consecutive methods that live in the same place are written as one range.
    char current[64] = "";
    unsigned runStart = 0;
    for (unsigned i = 0; i <= slots; ++i) {
        char owner[64] = "";
        if (i < slots)
            OwnerName(table[i], owner, sizeof(owner));
        if (i == 0) {
            strcpy_s(current, owner);
            continue;
        }
        if (i < slots && strcmp(owner, current) == 0)
            continue;
        const int added = (runStart == i - 1)
            ? _snprintf_s(line + used, sizeof(line) - used, _TRUNCATE, "%s%u %s", runStart == 0 ? "" : ", ", runStart, current)
            : _snprintf_s(line + used, sizeof(line) - used, _TRUNCATE, "%s%u-%u %s", runStart == 0 ? "" : ", ", runStart, i - 1, current);
        if (added < 0)
            break;
        used += added;
        runStart = i;
        strcpy_s(current, owner);
    }
    Log("%s", line);
}

bool AddressInDllNamed(const void* address, const char* name)
{
    MEMORY_BASIC_INFORMATION info = {};
    char path[MAX_PATH] = "";
    if (address == nullptr || VirtualQuery(address, &info, sizeof(info)) == 0 || info.Type != MEM_IMAGE ||
        GetModuleFileNameA(static_cast<HMODULE>(info.AllocationBase), path, MAX_PATH) == 0)
        return false;
    const char* const file = strrchr(path, '\\');
    return _stricmp(file != nullptr ? file + 1 : path, name) == 0;
}

}  // namespace tv
