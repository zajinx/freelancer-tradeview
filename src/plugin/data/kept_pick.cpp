#include "kept_pick.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace tv::data {
namespace {

using Kind = KeptPick::Kind;

constexpr size_t kMostBytes = 4096;  // many times what one takes
constexpr char kVersion[] = "1";
constexpr char kHead[] = "; What is picked in TradeView, so that it is still there when the game is started again.\r\n"
                         "; TradeView writes this file and deletes it. Without it nothing is picked, and nothing else is lost.\r\n";
constexpr std::pair<Kind, const char*> kKinds[] = {{Kind::Route, "route"}, {Kind::RoundTrip, "round trip"}, {Kind::Hold, "hold"}, {Kind::Run, "run"}};
constexpr const char* kWays[] = {"shortest", "quietest", "balanced"};

// Nothing in a value may end its line.
std::string OnOneLine(std::string value)
{
    std::replace_if(value.begin(), value.end(), [](char c) { return static_cast<unsigned char>(c) < ' '; }, ' ');
    return value;
}

// A nickname of the game's files.
bool IsNickname(const std::string& text)
{
    return !text.empty() && text.size() <= 100 && std::all_of(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) > ' ' && c != ';' && c != '='; });
}

bool WholeNumber(const std::string& text, double most, double* number)
{
    if (text.empty() || text.size() > 15 || !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; }))
        return false;
    *number = std::strtod(text.c_str(), nullptr);
    return *number <= most;
}

std::string Error(const char* what, DWORD error)
{
    return std::string(what) + " (error " + std::to_string(error) + ")";
}

}  // namespace

bool KeptPick::operator==(const KeptPick& other) const
{
    return kind == other.kind && pilot == other.pilot && good == other.good && from == other.from && to == other.to && units == other.units && goodBack == other.goodBack &&
           unitsBack == other.unitsBack && hold == other.hold && credits == other.credits && gatesOnly == other.gatesOnly && way == other.way;
}

std::string KeptPickText(const KeptPick& pick)
{
    std::string text = kHead;
    const auto line = [&text](const char* key, const std::string& value) { text += std::string(key) + " = " + OnOneLine(value) + "\r\n"; };
    line("version", kVersion);
    for (const auto& kind : kKinds)
        if (kind.first == pick.kind)
            line("picked", kind.second);
    line("pilot", pick.pilot);
    line("good", pick.good);
    if (pick.kind != Kind::Hold)
        line("from", pick.from);
    line("to", pick.to);
    if (pick.kind == Kind::Route || pick.kind == Kind::RoundTrip) {
        char credits[32];
        std::snprintf(credits, sizeof(credits), "%.0f", std::clamp(pick.credits, 0.0, 1e12));
        line("units", std::to_string(pick.units));
        line("hold", std::to_string(pick.hold));
        line("credits", credits);
    }
    if (pick.kind == Kind::RoundTrip && !pick.goodBack.empty()) {
        line("good_back", pick.goodBack);
        line("units_back", std::to_string(pick.unitsBack));
    }
    if (pick.kind == Kind::Run)
        line("way", pick.way);
    else
        line("gates_only", pick.gatesOnly ? "yes" : "no");
    line("end", "yes");  // a file without its last line has been cut short
    return text;
}

bool ReadKeptPickText(const std::string& text, KeptPick* pick, std::string* problem)
{
    *pick = KeptPick();
    KeptPick read;
    bool ended = false;
    std::string version;
    const auto refuse = [problem](const std::string& why) {
        *problem = why;
        return false;
    };
    for (size_t at = 0; at < text.size();) {
        const size_t stop = std::min(text.find('\n', at), text.size());
        std::string line = text.substr(at, stop - at);
        at = stop + 1;
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (line.empty() || line[0] == ';')
            continue;
        const size_t equals = line.find(" = ");
        if (equals == std::string::npos)
            return refuse("a line is not understood");
        const std::string key = line.substr(0, equals), value = line.substr(equals + 3);
        double number = 0.0;
        const auto count = [&](int* into) {
            const bool good = WholeNumber(value, 1e9, &number);
            *into = static_cast<int>(number);
            return good;
        };
        bool good = true;
        if (key == "version") {
            version = value;
        } else if (key == "picked") {
            for (const auto& kind : kKinds)
                if (value == kind.second)
                    read.kind = kind.first;
            good = read.kind != Kind::None;
        } else if (key == "pilot") {
            read.pilot = value;
        } else if (key == "good") {
            good = IsNickname(read.good = value);
        } else if (key == "from") {
            good = IsNickname(read.from = value);
        } else if (key == "to") {
            good = IsNickname(read.to = value);
        } else if (key == "good_back") {
            good = IsNickname(read.goodBack = value);
        } else if (key == "units") {
            good = count(&read.units);
        } else if (key == "units_back") {
            good = count(&read.unitsBack);
        } else if (key == "hold") {
            good = count(&read.hold);
        } else if (key == "credits") {
            good = WholeNumber(value, 1e12, &read.credits);
        } else if (key == "gates_only") {
            read.gatesOnly = value == "yes";
        } else if (key == "way") {
            read.way = value;
            good = std::find(std::begin(kWays), std::end(kWays), value) != std::end(kWays);
        } else if (key == "end") {
            ended = value == "yes";
        }
        if (!good)
            return refuse("'" + key + "' does not say anything that can be used");
    }
    if (version != kVersion)
        return refuse(version.empty() ? "it is no such file" : "it is of another version of TradeView");
    if (!ended)
        return refuse("it is cut short");
    const bool route = read.kind == Kind::Route || read.kind == Kind::RoundTrip;
    if (read.kind == Kind::None || read.good.empty() || read.to.empty() || read.from.empty() != (read.kind == Kind::Hold) || (route && read.units < 1) ||
        read.goodBack.empty() != (read.unitsBack < 1) || (!read.goodBack.empty() && read.kind != Kind::RoundTrip) || read.way.empty() != (read.kind != Kind::Run))
        return refuse("something is missing in it");
    *pick = std::move(read);
    return true;
}

bool LoadKeptPick(const std::filesystem::path& file, KeptPick* pick, std::string* problem)
{
    *pick = KeptPick();
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return true;
        *problem = Error("it cannot be opened", error);
        return false;
    }
    std::string text(kMostBytes + 1, '\0');
    DWORD done = 0;
    const BOOL read = ReadFile(handle, &text[0], static_cast<DWORD>(text.size()), &done, nullptr);
    const DWORD error = GetLastError();
    CloseHandle(handle);
    if (!read) {
        *problem = Error("it cannot be read", error);
        return false;
    }
    if (done > kMostBytes) {
        *problem = "it is far too large";
        return false;
    }
    text.resize(done);
    return ReadKeptPickText(text, pick, problem);
}

bool SaveKeptPick(const std::filesystem::path& file, const KeptPick& pick, std::string* problem)
{
    if (pick.kind == Kind::None) {
        if (DeleteFileW(file.c_str()))
            return true;
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return true;
        *problem = Error("it cannot be deleted", error);
        return false;
    }
    const std::string text = KeptPickText(pick);
    std::filesystem::path beside = file;
    beside += L".new";
    const HANDLE handle = CreateFileW(beside.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        *problem = Error("it cannot be written", GetLastError());
        return false;
    }
    DWORD done = 0;
    const BOOL written = WriteFile(handle, text.data(), static_cast<DWORD>(text.size()), &done, nullptr) && done == text.size() && FlushFileBuffers(handle);
    DWORD error = GetLastError();
    CloseHandle(handle);
    if (written && MoveFileExW(beside.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return true;
    if (written)
        error = GetLastError();
    DeleteFileW(beside.c_str());
    *problem = Error("it cannot be written", error);
    return false;
}

}  // namespace tv::data
