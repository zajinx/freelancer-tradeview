#include "snapshot.h"

#include <windows.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <system_error>
#include <utility>

#include "flhash.h"
#include "ini_reader.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

// --- numbers ----------------------------------------------------------------------------------
// A damaged file can hold anything where a number should be, "nan" and 1e999 included.

double Finite(double value, double fallback = 0.0) { return std::isfinite(value) ? value : fallback; }

int ToInt(long long value) { return static_cast<int>(std::clamp<long long>(value, INT_MIN, INT_MAX)); }

// A whole number of 32 bits. False if the text is not one.
bool ReadNumber(std::string_view text, uint32_t* out)
{
    if (text.empty() || text.size() > 10 || text.find_first_not_of("0123456789") != std::string_view::npos)
        return false;
    uint64_t value = 0;
    for (const char c : text)
        value = value * 10 + static_cast<uint64_t>(c - '0');
    if (value > UINT32_MAX)
        return false;
    *out = static_cast<uint32_t>(value);
    return true;
}

// The game names a thing by the hash of its nickname; Restart.fl, and saves made by hand, by the
// nickname itself. 0 if the text is neither.
uint32_t ReadId(std::string_view text)
{
    uint32_t id = 0;
    if (text.empty() || ReadNumber(text, &id))
        return id;
    return text.find_first_not_of("0123456789") != std::string_view::npos ? CreateId(text) : 0;
}

// How whole a thing is, from 0 to 1. Not said means whole.
double ReadCondition(const IniEntry& entry, size_t at)
{
    return entry.Str(at).empty() ? 1.0 : std::clamp(Finite(entry.Num(at, 1.0), 1.0), 0.0, 1.0);
}

// --- sections ---------------------------------------------------------------------------------

void AddTally(std::vector<Snapshot::Tally>* tallies, uint32_t what, long long count)
{
    if (count <= 0)
        return;
    const auto same = std::find_if(tallies->begin(), tallies->end(), [what](const Snapshot::Tally& tally) { return tally.what == what; });
    if (same != tallies->end()) {
        same->count = ToInt(same->count + std::min<long long>(count, INT_MAX));
        return;
    }
    Snapshot::Tally tally;
    tally.what = what;
    tally.count = ToInt(count);
    tallies->push_back(tally);
}

void ReadTallies(const IniSection& section, const char* key, std::vector<Snapshot::Tally>* out)
{
    for (const IniEntry* entry : section.All(key)) {
        uint32_t what = 0;
        if (ReadNumber(entry->Str(0), &what))
            AddTally(out, what, entry->Int(1));
    }
}

// A text and what goes into it: text, how many, then for each its value, its kind (a letter by
// number) and which one of its kind it is. Where the kind is '!' the value is a place in memory, and
// the text that was there follows. False if the line does not go on the way it should.
bool ReadLogText(const std::vector<std::string>& values, size_t* at, int depth, LogText* out)
{
    uint32_t count = 0;
    if (depth > 4 || *at >= values.size() || !ReadNumber(values[*at], &out->id))
        return false;
    ++*at;
    if (*at >= values.size() || !ReadNumber(values[*at], &count))
        return false;
    ++*at;
    for (uint32_t i = 0; i < count; ++i) {
        uint32_t value = 0, kind = 0;
        if (*at + 2 >= values.size() || !ReadNumber(values[*at], &value) || !ReadNumber(values[*at + 1], &kind) || kind > 127)
            return false;
        *at += 3;
        if (kind == '!') {
            LogText part;
            if (!ReadLogText(values, at, depth + 1, &part))
                return false;
            out->parts.push_back(std::move(part));
        } else {
            LogText::Value read;
            read.kind = static_cast<char>(kind);
            read.value = value;
            out->values.push_back(read);
        }
    }
    return true;
}

void ReadPlayer(const IniSection& section, Snapshot* out)
{
    uint32_t high = 0, low = 0;
    const IniEntry* stamp = section.Find("tstamp");
    // Beyond 2^31 in the upper half lies no date: nothing the game wrote. The file's date does instead.
    if (stamp != nullptr && ReadNumber(stamp->Str(0), &high) && ReadNumber(stamp->Str(1), &low) && high <= INT32_MAX)
        out->savedAt = (static_cast<uint64_t>(high) << 32) + low;

    for (const IniEntry* entry : section.All("equip")) {  // equip = what, where, condition
        Snapshot::Fitted fitted;
        fitted.item = ReadId(entry->Str(0));
        fitted.hardpoint = std::string(entry->Str(1));
        fitted.condition = ReadCondition(*entry, 2);
        if (fitted.item != 0)
            out->fitted.push_back(std::move(fitted));
    }
    for (const IniEntry* entry : section.All("cargo")) {  // cargo = what, how many, , condition, for a mission
        Snapshot::Carried carried;
        carried.item = ReadId(entry->Str(0));
        carried.count = ToInt(entry->Int(1));
        carried.condition = ReadCondition(*entry, 3);
        carried.mission = entry->Int(4) != 0;
        if (carried.item != 0 && carried.count > 0)
            out->hold.push_back(carried);
    }
    for (const IniEntry* entry : section.All("collision_group")) {  // collision_group = part, condition
        Snapshot::Part part;
        part.name = std::string(entry->Str(0));
        part.condition = ReadCondition(*entry, 1);
        if (!part.name.empty())
            out->parts.push_back(std::move(part));
    }
    if (section.Find("hull_status") != nullptr)
        out->hull = std::clamp(Finite(section.Num("hull_status", 1.0), 1.0), 0.0, 1.0);

    for (const IniEntry* entry : section.All("visit")) {  // visit = what, how it was seen
        Snapshot::Mark mark;
        if (ReadNumber(entry->Str(0), &mark.what)) {
            mark.flags = ToInt(entry->Int(1));
            out->map.push_back(mark);
        }
    }
    std::sort(out->map.begin(), out->map.end(), [](const Snapshot::Mark& a, const Snapshot::Mark& b) { return a.what < b.what; });

    for (const IniEntry* entry : section.All("log")) {
        LogText line;
        size_t at = 0;
        if (!ReadLogText(entry->values, &at, 0, &line)) {
            const uint32_t id = line.id;  // which text it was is still worth knowing
            line = LogText();
            line.id = id;
        }
        if (line.id != 0)
            out->log.push_back(std::move(line));
    }

    if (const IniEntry* place = section.Find("pos")) {
        out->x = Finite(place->Num(0));
        out->y = Finite(place->Num(1));
        out->z = Finite(place->Num(2));
    }
    out->room = ReadId(section.Str("location"));
    out->affiliation = std::string(section.Str("rep_group"));
}

void ReadJob(const IniSection& section, Snapshot::Job* out)
{
    const auto number = [&section](const char* key) {
        uint32_t value = 0;
        ReadNumber(section.Str(key), &value);
        return value;
    };
    out->type = std::string(section.Str("type"));
    out->offeredBy = number("offer_group");
    out->against = number("enemy_group");
    out->offeredAt = ReadId(section.Str("offer_base"));
    out->system = ReadId(section.Str("dest_sys"));
    out->reward = Finite(section.Num("reward"));
    out->difficulty = Finite(section.Num("difficulty"));
}

// --- files ------------------------------------------------------------------------------------

// The same shared read as in savegame.cpp and pilot.cpp, which keep theirs to themselves: a handle
// that keeps nobody else from writing, renaming or deleting the file meanwhile.
// The file's date comes along twice: as the clock on the wall had it, and in UTC.
bool ReadWhole(const fs::path& file, std::string* out, uint64_t* localTime, uint64_t* written, std::string* error)
{
    out->clear();
    const auto fail = [&](const char* what) {
        const DWORD code = GetLastError();
        if (error != nullptr)
            *error = std::string("cannot ") + what + " " + PathText(file) + " (error " + std::to_string(code) + ")";
        return false;
    };
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return fail("open");
    FILETIME world, local;
    if (GetFileTime(handle, nullptr, nullptr, &world) && FileTimeToLocalFileTime(&world, &local)) {
        *localTime = (static_cast<uint64_t>(local.dwHighDateTime) << 32) + local.dwLowDateTime;
        *written = (static_cast<uint64_t>(world.dwHighDateTime) << 32) + world.dwLowDateTime;
    }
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

// FNV-1a, 64 bits.
uint64_t Fingerprint(std::string_view text)
{
    uint64_t sum = 14695981039346656037ull;
    for (const char c : text)
        sum = (sum ^ static_cast<unsigned char>(c)) * 1099511628211ull;
    return sum;
}

// Whether the text has come to its end; the header says what is a sign of that. [Time] is none: in the player's saves
// half of the text comes after it.
bool IsWhole(std::string_view text, const IniFile& ini)
{
    if (ini.sections.empty())
        return false;
    bool lists = false;
    std::vector<const IniEntry*> standings;
    size_t groups = 0, reps = 0, fewest = 0;  // reps: in the last group; fewest: in any before it
    for (const IniSection& section : ini.sections) {
        if (section.Is("Player")) {
            standings = section.All("house");
        } else if (section.Is("mPlayer")) {
            lists = true;
        } else if (lists && section.Is("Group")) {
            fewest = groups < 2 ? reps : std::min(fewest, reps);
            reps = section.All("rep").size();
            ++groups;
        }
    }
    // The locked gates tell of the end only where they are the last there is: Restart.fl has them before the groups.
    const bool endsWithGates = lists && ini.sections.back().Is("locked_gates");
    if (!endsWithGates && (standings.empty() || groups < standings.size() || reps < fewest))
        return false;
    if (text.back() == '\n')
        return true;

    // The game ends every line. Where another program has left out the last end, the last line must have all that belongs to it.
    const std::vector<IniEntry>& entries = ini.sections.back().entries;
    if (entries.empty())
        return false;
    const IniEntry& last = entries.back();
    if (endsWithGates)  // locked_gate = 2395864064: a hash with its highest bit set, so less than that if digits are missing
        return last.values.size() == 1 && last.Int() >= int64_t(1) << 31;
    return std::any_of(standings.begin(), standings.end(), [&last](const IniEntry* house) {  // rep = 0.65, li_n_grp
        return !last.Str(1).empty() && EqualsNoCase(house->Str(1), last.Str(1));
    });
}

bool IsNamed(const fs::path& part, const wchar_t* name) { return _wcsicmp(part.c_str(), name) == 0; }

}  // namespace

uint32_t FactionId(std::string_view nickname)
{
    // A checksum of 16 bits (the polynomial 0x1021), its two halves the other way round at each step.
    uint32_t sum = 0xFFFF;
    for (const char c : nickname) {
        const char lower = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        uint32_t step = ((sum & 0xFF) ^ static_cast<unsigned char>(lower)) << 8;
        for (int bit = 0; bit < 8; ++bit)
            step = (step & 0x8000) != 0 ? ((step << 1) ^ 0x1021) & 0xFFFF : (step << 1) & 0xFFFF;
        sum = (sum >> 8) ^ step;
    }
    return sum;
}

bool MadeOnLeaving(const Snapshot& save) { return !save.pilot.base.empty() && save.room == 0 && save.pilot.description == kAutoSaveTitle; }
bool MadeOnLanding(const Snapshot& save)
{
    return !save.pilot.base.empty() && save.room == 0 && save.pilot.description >= kFirstStoryTitle && save.pilot.description <= kLastStoryTitle;
}
bool MadeNobodyKnowsWhen(const Snapshot& save)
{
    return !save.pilot.base.empty() && save.room == 0 && !MadeOnLeaving(save) && !MadeOnLanding(save);
}

bool Snapshot::OnMap(uint32_t what) const
{
    const auto found = std::lower_bound(map.begin(), map.end(), what, [](const Mark& mark, uint32_t wanted) { return mark.what < wanted; });
    return found != map.end() && found->what == what;
}

bool ParseSnapshot(std::string_view saveText, Snapshot* out, std::string* error)
{
    *out = Snapshot();
    Snapshot snapshot;
    if (!ParsePilot(saveText, &snapshot.pilot, error))
        return false;
    IniFile ini;
    ParseIniText(saveText, &ini);
    // Many sections have keys of the same names, so each key is read only where it is about the player.
    for (const IniSection& section : ini.sections) {
        if (section.Is("Player")) {
            ReadPlayer(section, &snapshot);
        } else if (section.Is("mPlayer")) {
            ReadTallies(section, "ship_type_killed", &snapshot.killsByShip);
            ReadTallies(section, "rm_completed", &snapshot.missionsDone);
            ReadTallies(section, "rm_failed", &snapshot.missionsFailed);
            ReadTallies(section, "rm_aborted", &snapshot.missionsGivenUp);
        } else if (section.Is("MissionState")) {
            snapshot.storyMission = section.Int("mission_accepted") != 0;
        } else if (section.Is("RandomMission")) {
            ReadJob(section, &snapshot.job);
        } else if (section.Is("StoryInfo")) {
            snapshot.worthGoal = Finite(section.Num("delta_worth", -1.0), -1.0);
        } else if (section.Is("Time")) {
            snapshot.gameSeconds = Finite(section.Num("seconds"));
        }
    }
    if (!IsWhole(saveText, ini)) {
        if (error != nullptr)
            *error = "the save is cut short (it ends before its last sections)";
        return false;
    }
    if (!ParseVisited(saveText, &snapshot.visited, error))
        return false;
    snapshot.content = Fingerprint(saveText);
    *out = std::move(snapshot);
    return true;
}

bool LoadSnapshot(const fs::path& file, Snapshot* out, std::string* error)
{
    *out = Snapshot();
    std::string bytes;
    uint64_t localTime = 0, written = 0;
    if (!ReadWhole(file, &bytes, &localTime, &written, error))
        return false;
    std::string reason;
    if (!ParseSnapshot(DecodeSave(std::move(bytes)), out, &reason)) {
        if (error != nullptr)
            *error = PathText(file) + ": " + reason;
        return false;
    }
    out->file = PathText(file.filename());
    out->written = written;
    if (out->savedAt == 0)
        out->savedAt = localTime;
    return true;
}

std::vector<Snapshot> ReadSnapshots(const fs::path& folder, std::vector<std::string>* problems)
{
    std::vector<Snapshot> saves;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryError;
        const fs::path& path = it->path();
        if (!IsNamed(path.extension(), L".fl") || IsNamed(path.filename(), L"Restart.fl"))
            continue;
        if (!it->is_regular_file(entryError) || entryError)
            continue;
        Snapshot save;
        std::string problem;
        if (LoadSnapshot(path, &save, &problem))
            saves.push_back(std::move(save));
        else if (problems != nullptr)
            problems->push_back(std::move(problem));
    }
    std::sort(saves.begin(), saves.end(), [](const Snapshot& a, const Snapshot& b) {
        if (a.savedAt != b.savedAt)
            return a.savedAt < b.savedAt;
        if (a.pilot.secondsPlayed != b.pilot.secondsPlayed)
            return a.pilot.secondsPlayed < b.pilot.secondsPlayed;
        return a.file < b.file;  // so that there is always exactly one order
    });
    return saves;
}

}  // namespace fl
