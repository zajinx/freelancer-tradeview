// The first line of the plugin's log says when the DLL was built. It is what tells two builds of one version apart in
// a log that somebody sends in, so it has to be the DLL's own time and not that of one of the files it is made of.
// The real TradeView.dll is loaded for it, by a second copy of this program under the game's name: under any other
// the DLL does nothing. Its log goes into a folder of the test's own.
#include "testing.h"

#include <windows.h>

#include <cstdint>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "fixture_install.h"
#include "plugin/version.h"

namespace {

namespace fs = std::filesystem;

const wchar_t* const kFolderVariable = L"TV_BUILT_FOLDER";

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

fs::path OwnFolder()
{
    wchar_t program[1024] = L"";
    GetModuleFileNameW(nullptr, program, 1024);
    return fs::path(program).parent_path();
}

// What the linker wrote into the file: seconds since 1970, UTC.
std::time_t LinkedAt(const fs::path& dll)
{
    const std::string bytes = Bytes(dll);
    uint32_t header = 0, seconds = 0;
    if (bytes.size() > 0x40)
        std::memcpy(&header, bytes.data() + 0x3C, 4);
    if (bytes.size() > header + 12u)
        std::memcpy(&seconds, bytes.data() + header + 8, 4);
    return static_cast<std::time_t>(seconds);
}

}  // namespace

// What the second copy of this program does. Run by itself it does nothing.
TEST(built_second_copy_loads_the_dll_as_the_game)
{
    wchar_t folder[1024] = L"";
    if (GetEnvironmentVariableW(kFolderVariable, folder, 1024) == 0)
        return;
    if (!SetEnvironmentVariableW(L"LOCALAPPDATA", folder))
        return;  // or it would write over the player's own log
    CHECK(LoadLibraryW((fs::path(folder) / L"TradeView.dll").c_str()) != nullptr);
}

TEST(built_the_log_names_the_time_the_dll_was_linked)
{
    const fs::path folder = MiniInstall() / "scratch" / "built", dll = OwnFolder() / L"TradeView.dll", game = folder / L"Freelancer.exe";
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    wchar_t program[1024] = L"";
    GetModuleFileNameW(nullptr, program, 1024);
    CHECK(fs::copy_file(program, game, ec));
    CHECK(fs::copy_file(dll, folder / L"TradeView.dll", ec));

    std::wstring command = L"\"" + game.wstring() + L"\" built_second_copy_loads_the_dll_as_the_game";
    STARTUPINFOW startup = {sizeof(startup)};
    PROCESS_INFORMATION info = {};
    SetEnvironmentVariableW(kFolderVariable, folder.c_str());
    const BOOL started = CreateProcessW(game.c_str(), &command[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info);
    SetEnvironmentVariableW(kFolderVariable, nullptr);
    CHECK(started);
    if (!started)
        return;
    CHECK_EQ(WaitForSingleObject(info.hProcess, 30000), DWORD(WAIT_OBJECT_0));
    DWORD failed = 1;
    GetExitCodeProcess(info.hProcess, &failed);
    CHECK_EQ(failed, DWORD(0));
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);

    const std::time_t linked = LinkedAt(dll);
    std::tm utc = {};
    CHECK_EQ(gmtime_s(&utc, &linked), 0);
    char when[32] = "";
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &utc);
    const std::string log = Bytes(folder / "TradeView" / "TradeView.log"), first = log.substr(0, log.find('\r'));
    const size_t said = first.find("TradeView ");
    CHECK_EQ(said == std::string::npos ? "(not in the first line: " + first + ")" : first.substr(said),
             "TradeView " TV_VERSION_STRING " (" TV_STAGE_STRING "), built " + std::string(when) + " UTC");

    // And it is a time that the linker writes there, as long as nobody asks it for a build that is the same every time
    // (/Brepro): then it is a hash. The file was written in the same moment, by the clock of the disk it is on.
    FILETIME written = {};
    const HANDLE file = CreateFileW(dll.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(file != INVALID_HANDLE_VALUE && GetFileTime(file, nullptr, nullptr, &written));
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    const int64_t ticks = (static_cast<int64_t>(written.dwHighDateTime) << 32) | written.dwLowDateTime;
    CHECK_NEAR(static_cast<double>(ticks / 10000000 - 11644473600 - static_cast<int64_t>(linked)), 0.0, 300.0);
}
