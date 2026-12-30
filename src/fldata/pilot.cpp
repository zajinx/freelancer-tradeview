#include "pilot.h"

#include <windows.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <limits>
#include <system_error>
#include <utility>

#include "flhash.h"
#include "ini_reader.h"
#include "savegame.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

// --- text -------------------------------------------------------------------------------------

// Never fails: what is no valid text (Windows allows such file names) becomes a replacement mark.
std::string ToUtf8(std::wstring_view wide, DWORD flags = 0)
{
    if (wide.empty())
        return std::string();
    const int length = static_cast<int>(wide.size());
    const int size = WideCharToMultiByte(CP_UTF8, flags, wide.data(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return std::string();
    std::string text(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, flags, wide.data(), length, &text[0], size, nullptr, nullptr);
    return text;
}

int HexDigit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// The game writes what the player typed as the hex digits of its UTF-16 code units, four to a
// unit: "Trent" is 005400720065006e0074. False if the text is not that.
bool DecodeHexName(std::string_view written, std::string* out)
{
    if (written.empty() || written.size() % 4 != 0)
        return false;
    bool capitals = false;
    std::wstring wide;
    for (size_t i = 0; i < written.size(); i += 4) {
        unsigned unit = 0;
        for (size_t k = i; k < i + 4; ++k) {
            const int digit = HexDigit(written[k]);
            if (digit < 0)
                return false;
            capitals = capitals || (written[k] >= 'A' && written[k] <= 'F');
            unit = unit * 16 + static_cast<unsigned>(digit);
        }
        if (unit >= 0x20)  // a zero at the end, or a control character, is not part of a name
            wide.push_back(static_cast<wchar_t>(unit));
    }
    // A name can look like hex digits too: "Cafe". The game writes the digits in lower case, so
    // capitals mean a name, unless it starts with the 00 that every Western letter has.
    if (capitals && written.substr(0, 2) != "00")
        return false;
    std::string text = ToUtf8(wide, WC_ERR_INVALID_CHARS);
    if (text.empty() && !wide.empty())
        return false;  // units that make no text ("dead")
    *out = std::move(text);
    return true;
}

std::string ReadName(std::string_view written)
{
    std::string name;
    if (written.empty() || DecodeHexName(written, &name))
        return name;
    // Spelled out, as in Restart.fl. Like the rest of the game's text that is one byte per letter
    // (Latin-1), unless it was written by something that uses UTF-8.
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, written.data(), static_cast<int>(written.size()), nullptr, 0) > 0)
        return std::string(written);
    std::wstring wide;
    for (const char c : written)
        wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    return ToUtf8(wide);
}

// --- numbers ----------------------------------------------------------------------------------
// A damaged file can hold anything where a number should be, "nan" and 1e999 included.

double Finite(double value) { return std::isfinite(value) ? value : 0.0; }

int ToInt(long long value)
{
    return static_cast<int>(std::clamp<long long>(value, INT_MIN, INT_MAX));
}

// For counts: never goes backwards, and stops at the largest number instead of wrapping round.
int Plus(int total, long long count)
{
    return count > 0 ? ToInt(total + std::min<long long>(count, INT_MAX)) : total;
}

// The game names a thing by the hash of its nickname; Restart.fl, and saves made by hand, by the
// nickname itself. 0 if the text is neither.
uint32_t ReadId(std::string_view text)
{
    if (text.empty())
        return 0;
    if (text.find_first_not_of("0123456789") != std::string_view::npos)
        return CreateId(text);
    uint64_t value = 0;
    for (const char c : text) {
        value = value * 10 + static_cast<uint64_t>(c - '0');
        if (value > UINT32_MAX)
            return 0;
    }
    return static_cast<uint32_t>(value);
}

// --- sections ---------------------------------------------------------------------------------

void ReadPlayer(const IniSection& section, Pilot* out)
{
    out->name = ReadName(section.Str("name"));
    out->system = std::string(section.Str("system"));
    out->base = std::string(section.Str("base"));
    out->money = Finite(section.Num("money"));
    out->rank = ToInt(section.Int("rank"));
    out->ship = ReadId(section.Str("ship_archetype"));
    out->title = ReadName(section.Str("description"));  // written the way the pilot's name is
    const long long title = section.Int("descrip_strid");
    out->description = title > 0 && title <= UINT32_MAX ? static_cast<uint32_t>(title) : 0;

    for (const IniEntry* entry : section.All("cargo")) {  // cargo = what, how many, , condition, for a mission
        Pilot::Cargo line;
        line.item = ReadId(entry->Str(0));
        line.count = Plus(0, entry->Int(1));
        if (line.item != 0 && line.count > 0)
            out->cargo.push_back(line);
    }
    for (const IniEntry* entry : section.All("house")) {  // house = standing, faction
        Pilot::Standing line;
        line.value = entry->Num(0, std::numeric_limits<double>::quiet_NaN());
        line.faction = std::string(entry->Str(1));
        if (std::isfinite(line.value) && !line.faction.empty())
            out->standing.push_back(std::move(line));
    }
}

void AddLockedGates(const IniSection& section, Pilot* out)
{
    for (const IniEntry* entry : section.All("locked_gate"))
        if (const uint32_t gate = ReadId(entry->Str(0)))
            out->lockedGates.insert(gate);
}

void ReadProgress(const IniSection& section, Pilot* out)
{
    AddLockedGates(section, out);
    out->secondsPlayed = Finite(section.Num("total_time_played"));
    for (const IniEntry* entry : section.All("ship_type_killed"))  // ship_type_killed = ship, how many
        out->kills = Plus(out->kills, entry->Int(1));
    for (const IniEntry* entry : section.All("rm_completed"))  // rm_completed = kind of mission, how many
        out->missionsDone = Plus(out->missionsDone, entry->Int(1));
}

// --- files ------------------------------------------------------------------------------------

// The same shared read as in savegame.cpp, which keeps its own to itself: a handle that keeps
// nobody else from writing, renaming or deleting the file meanwhile.
bool ReadWhole(const fs::path& file, std::string* out, std::string* error)
{
    out->clear();
    const auto fail = [&](const char* what) {
        const DWORD code = GetLastError();
        if (error != nullptr)
            *error = std::string("cannot ") + what + " " + ToUtf8(file.native()) + " (error " + std::to_string(code) + ")";
        return false;
    };
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return fail("open");
    LARGE_INTEGER size;
    bool ok = GetFileSizeEx(handle, &size) != 0;
    if (ok && size.QuadPart > 64 * 1024 * 1024) {  // saves are a few hundred KB at most
        SetLastError(ERROR_FILE_TOO_LARGE);
        ok = false;
    }
    if (ok) {
        out->resize(static_cast<size_t>(size.QuadPart));
        size_t done = 0;
        while (done < out->size()) {
            DWORD got = 0;
            ok = ReadFile(handle, &(*out)[done], static_cast<DWORD>(out->size() - done), &got, nullptr) != 0;
            if (!ok || got == 0)
                break;  // got nothing: shorter than it said, somebody is rewriting it
            done += got;
        }
        out->resize(done);
    }
    if (!ok)
        fail("read");  // before the handle is closed, which would change the reason
    CloseHandle(handle);
    return ok;
}

bool IsNamed(const fs::path& part, const wchar_t* name) { return _wcsicmp(part.c_str(), name) == 0; }

}  // namespace

bool ParsePilot(std::string_view saveText, Pilot* out, std::string* error)
{
    *out = Pilot();
    IniFile ini;
    ParseIniText(saveText, &ini);
    // Many sections have keys of the same names (a [Group] has a name and standings of its own),
    // so each key is read only where it is about the player.
    bool found = false;
    Pilot pilot;
    for (const IniSection& section : ini.sections) {
        if (section.Is("Player")) {
            found = true;
            ReadPlayer(section, &pilot);
        } else if (section.Is("mPlayer")) {
            ReadProgress(section, &pilot);
        } else if (section.Is("StoryInfo")) {
            pilot.mission = std::string(section.Str("Mission"));
            pilot.missionNum = ToInt(section.Int("MissionNum", -1));
        } else if (section.Is("locked_gates")) {
            AddLockedGates(section, &pilot);
        }
    }
    if (found)
        *out = std::move(pilot);
    else if (error != nullptr)
        *error = "not a save game (it has no [Player] section)";
    return found;
}

bool LoadPilot(const fs::path& file, Pilot* out, std::string* error, std::string* text)
{
    *out = Pilot();
    std::string bytes;
    if (!ReadWhole(file, &bytes, error))
        return false;
    std::string reason, save = DecodeSave(std::move(bytes));
    if (!ParsePilot(save, out, &reason)) {
        if (error != nullptr)
            *error = ToUtf8(file.native()) + ": " + reason;
        return false;
    }
    if (text != nullptr)
        *text = std::move(save);
    return true;
}

double Situation::Standing(std::string_view faction) const
{
    const auto found = standing.find(ToLower(faction));
    return found != standing.end() ? found->second : 0.0;
}

Situation MakeSituation(const Index& index, const Pilot& pilot)
{
    Situation now;
    now.name = pilot.name;
    now.rank = pilot.rank;
    now.money = pilot.money;
    now.system = index.universe.FindSystem(pilot.system);
    now.base = index.universe.FindBase(pilot.base);
    now.secondsPlayed = pilot.secondsPlayed;
    now.kills = pilot.kills;
    now.missionsDone = pilot.missionsDone;
    now.mission = pilot.mission;
    now.missionNum = pilot.missionNum;

    const std::vector<Ship>& ships = index.goods.ships;
    for (size_t i = 0; pilot.ship != 0 && i < ships.size(); ++i) {
        if (CreateId(ships[i].nickname) != pilot.ship)
            continue;
        now.ship = static_cast<int>(i);
        now.hold = ships[i].holdSize;
        if (index.resources != nullptr && ships[i].idsName != 0)
            now.shipName = index.resources->Name(ships[i].idsName);
        if (now.shipName.empty())
            now.shipName = ships[i].nickname;
        break;
    }

    // What the hold carries is equipment of some kind, commodities included. In FLHDE every good
    // bears the nickname of the equipment it stands for; should a mod name the two differently,
    // the equipment's nickname counts as well.
    const std::vector<Good>& goods = index.goods.goods;
    std::unordered_map<uint32_t, int> goodFor;
    if (!pilot.cargo.empty()) {
        for (size_t i = 0; i < goods.size(); ++i)
            goodFor.emplace(CreateId(goods[i].nickname), static_cast<int>(i));
        for (size_t i = 0; i < goods.size(); ++i)
            if (!goods[i].equipment.empty())
                goodFor.emplace(CreateId(goods[i].equipment), static_cast<int>(i));
    }
    for (const Pilot::Cargo& line : pilot.cargo) {
        const auto good = goodFor.find(line.item);
        if (good == goodFor.end())
            continue;
        const auto same = std::find_if(now.cargo.begin(), now.cargo.end(),
                                       [&good](const Situation::Load& load) { return load.good == good->second; });
        if (same != now.cargo.end()) {
            same->count = Plus(same->count, line.count);
        } else {
            Situation::Load load;
            load.good = good->second;
            load.count = line.count;
            now.cargo.push_back(load);
        }
    }
    for (const Situation::Load& load : now.cargo)
        if (static_cast<size_t>(load.good) < index.goodVolumes.size())
            now.cargoUnits += load.count * index.goodVolumes[static_cast<size_t>(load.good)];

    // Each direction of a connection is an object of its own, and is locked on its own.
    now.closedJumps.reserve(index.universe.jumps.size());
    for (const Jump& jump : index.universe.jumps)
        now.closedJumps.push_back(pilot.lockedGates.count(CreateId(jump.nickname)) != 0);
    // Where several objects lead into one base, one closed is enough: a planet is closed by its ring.
    now.closedBases.assign(index.universe.bases.size(), 0);
    for (size_t i = 0; !pilot.lockedGates.empty() && i < now.closedBases.size(); ++i)
        for (const std::string& door : index.universe.bases[i].doors)
            if (pilot.lockedGates.count(CreateId(door)) != 0)
                now.closedBases[i] = 1;

    for (const Pilot::Standing& line : pilot.standing)
        now.standing[ToLower(line.faction)] = line.value;
    return now;
}

std::vector<CareerEntry> ReadCareer(const fs::path& folder, std::vector<std::string>* problems)
{
    std::vector<CareerEntry> career;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryError;
        const fs::path& path = it->path();
        if (!IsNamed(path.extension(), L".fl") || IsNamed(path.filename(), L"Restart.fl"))
            continue;
        if (!it->is_regular_file(entryError) || entryError)
            continue;
        CareerEntry entry;
        entry.fileName = ToUtf8(path.filename().native());
        entry.written = it->last_write_time(entryError);
        std::string problem;
        if (entryError)
            problem = "cannot tell when " + ToUtf8(path.native()) + " was written (error " + std::to_string(entryError.value()) + ")";
        else if (LoadPilot(path, &entry.pilot, &problem))
            career.push_back(std::move(entry));
        if (!problem.empty() && problems != nullptr)
            problems->push_back(std::move(problem));
    }
    std::sort(career.begin(), career.end(), [](const CareerEntry& a, const CareerEntry& b) {
        if (a.pilot.secondsPlayed != b.pilot.secondsPlayed)
            return a.pilot.secondsPlayed < b.pilot.secondsPlayed;
        if (a.written != b.written)
            return a.written < b.written;
        return a.fileName < b.fileName;  // so that there is always exactly one order
    });
    return career;
}

}  // namespace fl
