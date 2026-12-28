#include "savegame.h"

#include <windows.h>

#include <system_error>

#include "flhash.h"
#include "ini_reader.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

const char kScrambledMark[] = "FLS1";

// Reads a whole file through a handle that keeps nobody else from writing, renaming or deleting
// it meanwhile: the file belongs to the game, which may save at any moment.
bool ReadWhole(const fs::path& file, std::string* out, std::string* error)
{
    out->clear();
    const HANDLE handle = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                      OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        if (error != nullptr)
            *error = "cannot open " + PathText(file) + " (error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    bool ok = false;
    LARGE_INTEGER size;
    if (GetFileSizeEx(handle, &size) && size.QuadPart >= 0 && size.QuadPart <= 64 * 1024 * 1024) {  // saves are a few hundred KB at most
        out->resize(static_cast<size_t>(size.QuadPart));
        size_t done = 0;
        ok = true;
        while (done < out->size()) {
            DWORD got = 0;
            if (!ReadFile(handle, &(*out)[done], static_cast<DWORD>(out->size() - done), &got, nullptr)) {
                ok = false;
                break;
            }
            if (got == 0)
                break;  // shorter than it said: somebody is rewriting it
            done += got;
        }
        out->resize(done);
    }
    if (!ok && error != nullptr)
        *error = "cannot read " + PathText(file) + " (error " + std::to_string(GetLastError()) + ")";
    CloseHandle(handle);
    return ok;
}

void AddAll(const IniSection& section, const char* key, std::unordered_set<uint32_t>* out)
{
    for (const IniEntry* entry : section.All(key)) {
        // Hashes fill all 32 bits, so they are read as text: a signed read would clip them.
        const std::string text(entry->Str());
        char* end = nullptr;
        const unsigned long value = strtoul(text.c_str(), &end, 10);
        if (end != text.c_str() && value != 0)
            out->insert(static_cast<uint32_t>(value));
    }
}

// A file name out of an ini file: UTF-8 if it is that, and else in the system's own code page, which
// is how Notepad and the game's own tools have long written such files. Never throws for its letters.
fs::path FromIniText(const std::string& text)
{
    const int length = static_cast<int>(text.size());
    for (const UINT page : {static_cast<UINT>(CP_UTF8), static_cast<UINT>(CP_ACP)}) {
        const DWORD strict = page == CP_UTF8 ? MB_ERR_INVALID_CHARS : 0;
        const int size = MultiByteToWideChar(page, strict, text.data(), length, nullptr, 0);
        if (size <= 0)
            continue;
        std::wstring wide(static_cast<size_t>(size), L'\0');
        MultiByteToWideChar(page, strict, text.data(), length, &wide[0], size);
        return wide;
    }
    return fs::path();
}

}  // namespace

std::string PathText(const fs::path& path)
{
    const std::wstring& wide = path.native();
    const int length = static_cast<int>(wide.size());
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
        return std::string();  // an empty path
    std::string text(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, &text[0], size, nullptr, nullptr);
    return text;
}

std::string DecodeSave(std::string bytes)
{
    const size_t mark = sizeof(kScrambledMark) - 1;
    if (bytes.size() <= mark || bytes.compare(0, mark, kScrambledMark) != 0)
        return bytes;
    // Each byte is combined with a running key made from the word "Gene" and the byte's position.
    static const unsigned char gene[4] = {'G', 'e', 'n', 'e'};
    std::string text(bytes.size() - mark, '\0');
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char key = static_cast<unsigned char>(((gene[i % 4] + i) % 256) | 0x80);
        text[i] = static_cast<char>(static_cast<unsigned char>(bytes[mark + i]) ^ key);
    }
    return text;
}

bool ParseVisited(std::string_view saveText, Visited* out, std::string* error)
{
    *out = Visited();
    IniFile ini;
    ParseIniText(saveText, &ini);
    bool found = false;
    for (const IniSection& section : ini.sections) {
        if (!section.Is("mPlayer"))
            continue;
        found = true;
        AddAll(section, "sys_visited", &out->systems);
        AddAll(section, "base_visited", &out->bases);
        AddAll(section, "holes_visited", &out->holes);
    }
    if (!found && error != nullptr)
        *error = "not a save game (it has no [mPlayer] section)";
    return found;
}

bool LoadVisited(const fs::path& file, Visited* out, std::string* error)
{
    *out = Visited();
    std::string bytes;
    if (!ReadWhole(file, &bytes, error))
        return false;
    std::string reason;
    if (!ParseVisited(DecodeSave(std::move(bytes)), out, &reason)) {
        if (error != nullptr)
            *error = PathText(file) + ": " + reason;
        return false;
    }
    return true;
}

fs::path SaveFolder(const fs::path& exeDir, const fs::path& documents)
{
    std::string name = "Freelancer";  // the original game's folder, and flplusplus's own default
    bool inGameFolder = false;
    IniFile ini;
    std::string ignored;
    if (LoadIni(exeDir / "flplusplus.ini", &ini, &ignored)) {
        for (const IniSection& section : ini.sections) {
            if (!section.Is("flplusplus"))
                continue;
            if (!section.Str("save_folder_name").empty())
                name = std::string(section.Str("save_folder_name"));
            inGameFolder = EqualsNoCase(section.Str("save_in_directory"), "true");
        }
    }
    const fs::path base = inGameFolder ? exeDir / ".." / "SAVE" : documents / "My Games" / FromIniText(name);
    return base / "Accts" / "SinglePlayer";
}

bool NewestSave(const fs::path& folder, SaveFile* out)
{
    *out = SaveFile();
    bool found = false;
    // A file dated later than now (copied from a machine whose clock runs ahead, or left from
    // before the clock was set back) ranks below every other: it would otherwise hide what the
    // game writes until the clock caught up. A few seconds' grace is for file systems that round
    // times up.
    const fs::file_time_type ahead = fs::file_time_type::clock::now() + std::chrono::seconds(5);
    bool foundAhead = false;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryError;
        if (!it->is_regular_file(entryError) || entryError)
            continue;
        const fs::path& path = it->path();
        if (!EqualsNoCase(PathText(path.extension()), ".fl") || EqualsNoCase(PathText(path.filename()), "Restart.fl"))
            continue;
        const fs::file_time_type written = it->last_write_time(entryError);
        if (entryError)
            continue;
        const uintmax_t size = it->file_size(entryError);
        if (entryError)
            continue;
        const bool isAhead = written > ahead;
        if (!found || (foundAhead && !isAhead) || (foundAhead == isAhead && written > out->written)) {
            out->path = path;
            out->written = written;
            out->size = size;
            found = true;
            foundAhead = isAhead;
        }
    }
    return found;
}

Known MakeKnown(const Universe& universe, const Visited& visited)
{
    Known known;
    known.systems.assign(universe.systems.size(), 0);
    known.bases.assign(universe.bases.size(), 0);
    known.jumps.assign(universe.jumps.size(), 0);

    for (size_t i = 0; i < universe.systems.size(); ++i)
        known.systems[i] = visited.systems.count(CreateId(universe.systems[i].nickname)) != 0;
    for (size_t i = 0; i < universe.bases.size(); ++i) {
        const Base& base = universe.bases[i];
        if (visited.bases.count(CreateId(base.nickname)) == 0)
            continue;
        known.bases[i] = 1;
        if (base.system >= 0 && static_cast<size_t>(base.system) < known.systems.size())
            known.systems[static_cast<size_t>(base.system)] = 1;  // landed there, so been there
    }

    // A jump hole is known from both sides once it was found from one.
    std::vector<char> found(universe.jumps.size(), 0);
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        found[i] = visited.holes.count(CreateId(universe.jumps[i].nickname)) != 0;
    for (size_t i = 0; i < universe.jumps.size(); ++i) {
        const Jump& jump = universe.jumps[i];
        if (!known.System(jump.from) || !known.System(jump.to))
            continue;
        bool usable = jump.kind != JumpKind::Hole || found[i] != 0;
        for (size_t other = 0; !usable && other < universe.jumps.size(); ++other) {
            const Jump& back = universe.jumps[other];
            usable = found[other] != 0 && back.kind == JumpKind::Hole && back.from == jump.to && back.to == jump.from;
        }
        known.jumps[i] = usable;
    }
    return known;
}

}  // namespace fl
