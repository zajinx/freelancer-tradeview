// Checks of what the plugin remembers by itself (src/plugin/data/remember.h): computer.db, in the folder of
// the run's own log. Part of host.cpp, which calls
//   CheckDatabase        once, with the window open, right after CheckHistory (see the top of
//                        check_history.h for the saves that are in the folder then);
//   CheckDatabaseClosed  once, a little later, with the window closed for the first time. It must
//                        leave the window closed and the pointer where it is;
//   LookOnceMore         after that, where nothing else opens the window again: so that the history of this start is
//                        that of all its saves, and the second start has something to be compared with.
// What is in the file, and what may go wrong with it, is for the unit tests (test_remembered.cpp,
// test_memory.cpp). The script clears away the file an earlier run of the same kind has left.
//   CheckDatabaseAfterFault  in the run in which the overlay faults on purpose, after that;
// and a second start in the same folder is in check_second_start.h.
#pragma once

// What the log has after the first of that marker, up to the end of the line.
std::string LogFirstLine(const char* marker)
{
    const std::string text = ReadLog();
    const size_t at = text.find(marker);
    if (at == std::string::npos)
        return std::string();
    const size_t from = at + std::strlen(marker);
    return text.substr(from, text.find('\r', from) - from);
}

std::wstring PluginFolder() { return LogPath().substr(0, LogPath().find_last_of(L'\\')); }

// The files in the folder the plugin writes to, beside its log and the file with what is picked, which comes and goes (KeptInTheFile).
std::string FilesBesideTheLog()
{
    std::string names;
    WIN32_FIND_DATAW found;
    const HANDLE search = FindFirstFileW((PluginFolder() + L"\\*").c_str(), &found);
    if (search == INVALID_HANDLE_VALUE)
        return "(the folder cannot be read)";
    do {
        if (wcscmp(found.cFileName, L".") == 0 || wcscmp(found.cFileName, L"..") == 0 || _wcsicmp(found.cFileName, L"TradeView.log") == 0 ||
            _wcsnicmp(found.cFileName, L"picked-route.txt", 16) == 0)
            continue;
        char name[MAX_PATH * 3] = "";
        WideCharToMultiByte(CP_UTF8, 0, found.cFileName, -1, name, sizeof(name), nullptr, nullptr);
        names += (names.empty() ? "" : ", ") + std::string(name);
    } while (FindNextFileW(search, &found));
    FindClose(search);
    return names;
}

// Whether the plugin has let go of its file: for a moment it can be had for oneself, and what SQLite has
// beside it while it is in use is gone. If the plugin is just then using it, that takes a moment.
bool DatabaseIsClosed()
{
    const ULONGLONG started = GetTickCount64();
    do {
        const HANDLE file = CreateFileW((PluginFolder() + L"\\computer.db").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            const bool alone = FilesBesideTheLog() == "computer.db";
            CloseHandle(file);
            if (alone)
                return true;
        }
        RenderFrame();
    } while (GetTickCount64() - started < 5000);
    return false;
}

// remember = off in the run's ini.
bool RemembersNothing() { return LogHas("data: memory: switched off (remember = off)"); }

// The game saves: one of the made-up saves again, made so much later, and never the same twice.
bool GameSavesAs(const Run& run, const wchar_t* made, unsigned minutesLater, const std::wstring& to)
{
    FILE* in = _wfopen(MadeUpSave(run, made).c_str(), L"rb");
    if (in == nullptr)
        return false;
    std::string bytes(1 << 20, '\0');
    bytes.resize(fread(&bytes[0], 1, bytes.size(), in));
    fclose(in);
    const size_t at = bytes.find("tstamp = ");
    unsigned high = 0, low = 0;
    if (at == std::string::npos || sscanf(bytes.c_str() + at, "tstamp = %u,%u", &high, &low) != 2)
        return false;
    const unsigned long long when = (static_cast<unsigned long long>(high) << 32 | low) + minutesLater * 600000000ull + (GetTickCount() % 100000u) * 10000ull;
    char line[60];
    snprintf(line, sizeof(line), "tstamp = %u,%u", static_cast<unsigned>(when >> 32), static_cast<unsigned>(when));
    bytes.replace(at, bytes.find_first_of("\r\n", at) - at, line);
    FILE* out = _wfopen(to.c_str(), L"wb");
    if (out == nullptr)
        return false;
    const bool ok = fwrite(bytes.data(), 1, bytes.size(), out) == bytes.size();
    fclose(out);
    return ok;
}

// With the window open the plugin looks at the newest save once a second, and that is not all that can come: here a save
// whose date is an hour back. Only the watch over the whole folder finds it, and it has to run beside those looks.
void CheckTheWatchWithTheWindowOpen(const Run& run)
{
    if (run.saveFrom.empty())
        return;
    const std::wstring file = run.saveTo.substr(0, run.saveTo.find_last_of(L'\\') + 1) + L"Save1a09.fl", aside = LogPath() + L".save";
    bool there = GameSavesAs(run, L"log-2.fl", 1, aside);
    const HANDLE handle = CreateFileW(aside.c_str(), FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    FILETIME date;
    GetSystemTimeAsFileTime(&date);
    ULARGE_INTEGER hourAgo{{date.dwLowDateTime, date.dwHighDateTime}};
    hourAgo.QuadPart -= 36000000000ull;
    date = {hourAgo.LowPart, hourAgo.HighPart};
    there = there && handle != INVALID_HANDLE_VALUE && SetFileTime(handle, nullptr, nullptr, &date);
    if (handle != INVALID_HANDLE_VALUE)
        CloseHandle(handle);
    const int before = LogCount(" is remembered; "), histories = LogCount("; made of the save games in "), saves = LastHistory().saves;
    there = there && MoveFileExW(aside.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);  // it is there all at once, with that date
    Check(there, "database, window open: a save turned up in the folder, older than the newest");
    const ULONGLONG started = GetTickCount64();
    while (LogCount(" is remembered; ") == before && GetTickCount64() - started < 15000)
        RenderFrame();
    Check(LogCount(" is remembered; ") == before + 1, "database, window open: it is remembered within %.1f s (%s)", static_cast<double>(GetTickCount64() - started) / 1000.0,
          LogLastWord("data: memory: ", '\r').c_str());
    while (LogCount("; made of the save games in ") == histories && GetTickCount64() - started < 20000)
        RenderFrame();
    Check(LogCount("; made of the save games in ") == histories + 1 && LastHistory().saves == saves + 1, "database, window open: and the history is made again, with it (%s)",
          LastHistory().said.c_str());
    DeleteFileW(file.c_str());  // the rest of the run knows nothing of it; the memory does
}

void CheckDatabase(const Run& run)
{
    const std::string said = LogLastWord("data: history: ", '\r');
    Check(RemembersNothing() == !run.remember, "database: the plugin %s, as this run's settings say", run.remember ? "remembers the saves" : "does not remember the saves");
    if (RemembersNothing()) {
        Check(FilesBesideTheLog().empty(), "database: switched off, the plugin keeps nothing but its log (%s)", FilesBesideTheLog().c_str());
        Check(LogCount("data: memory: ") == 1 && said.find("remembered") == std::string::npos, "database: and the history is that of the save folder (%s)", said.c_str());
        return;
    }
    Check(LogHas(" remembered in computer.db, "), "database: the saves in the folder were taken into it (%s)", LogLastWord("data: memory: ", '\r').c_str());
    // The script has cleared away what an earlier run of the same kind remembered, so every save is new.
    int first = 0, fresh = -1;
    const std::string begun = LogFirstLine("data: memory: ");
    const bool counted = sscanf(begun.c_str(), "%d save%*[s] are remembered in computer.db, %d of them new;", &first, &fresh) == 2;
    Check(counted && first > 0 && first == fresh, "database: it began empty (%s)", begun.c_str());
    Check(FilesBesideTheLog().find("computer.db") == 0, "database: the file is in the run's own folder (%s)", FilesBesideTheLog().c_str());
    int along = 0, saves = 0;
    const bool parsed = sscanf(said.c_str(), "%*d flight%*[s] along %d of %d saves", &along, &saves) == 2;
    Check(parsed && said.find(", those remembered among them") != std::string::npos, "database: the history is made of what is remembered (%s)", said.c_str());
    const int inFolder = LogLastNumber("data: career: ");
    if (!run.saveFrom.empty())  // the test has written over the autosave again and again
        Check(saves > inFolder, "database: saves that were written over are still in it (%d, and %d in the folder)", saves, inFolder);
    else
        Check(saves >= inFolder && inFolder > 0, "database: it has every save of the folder (%d of %d)", saves, inFolder);
    Check(LogCount("; the history is made of the save folder alone") == 0, "database: nothing went wrong with it");
    Check(DatabaseIsClosed(), "database: between two uses nobody has the file open (%s)", FilesBesideTheLog().c_str());
    CheckTheWatchWithTheWindowOpen(run);
}

// How many saves the plugin had remembered when it wrote that log; -1 if it does not say.
int RememberedIn(const std::string& log)
{
    int saves = -1;
    for (size_t at = log.find("data: memory: "); at != std::string::npos; at = log.find("data: memory: ", at + 1)) {
        const std::string line = log.substr(at, log.find('\r', at) - at);
        const size_t all = line.find(" in all, ");
        int count = 0;
        if (sscanf(line.c_str(), "data: memory: %d save%*[s] are remembered in computer.db, ", &count) == 1 && line.find(" remembered in computer.db, ") != std::string::npos)
            saves = count;
        else if (all != std::string::npos && line.find("remembered; ") != std::string::npos)
            saves = atoi(line.c_str() + line.find("remembered; ") + strlen("remembered; "));
    }
    return saves;
}

// The game saves with the window closed: once more what the test wrote last, made a little later.
bool GameSavesUnseen(const Run& run) { return GameSavesAs(run, L"log-last.fl", 1, run.saveTo); }

// The overlay has faulted and is off for this session. The saves are remembered all the same.
void CheckDatabaseAfterFault(const Run& run)
{
    if (!run.remember)
        return;
    Check(!RemembersNothing(), "fault, database: the plugin remembers the saves, as this run's settings say");
    Check(GameSavesUnseen(run), "fault, database: the test wrote a newer save game");
    const ULONGLONG started = GetTickCount64();
    while (RememberedIn(ReadLog()) != 5 && GetTickCount64() - started < 15000)  // four in the folder at first, and this one
        RenderFrame();
    Check(RememberedIn(ReadLog()) == 5, "fault, database: it is remembered within %.1f s, with what was in the folder before (%s)", static_cast<double>(GetTickCount64() - started) / 1000.0,
          LogLastWord("data: memory: ", '\r').c_str());
    Check(DatabaseIsClosed(), "fault, database: and the file is there, and closed (%s)", FilesBesideTheLog().c_str());
}

bool OpenOverlay(int expectedOpens);
bool CloseOverlayWithEscape(int expectedCloses);

void LookOnceMore(const Run& run, int opens)
{
    if (!run.remember)
        return;
    const int histories = LogCount("; made of the save games in "), remembered = RememberedIn(ReadLog());
    Check(OpenOverlay(opens), "database: F11 opens the overlay once more");
    const ULONGLONG started = GetTickCount64();
    while (LastHistory().saves != remembered && GetTickCount64() - started < 15000)
        RenderFrame();
    Check(LastHistory().saves == remembered && (run.saveFrom.empty() || LogCount("; made of the save games in ") > histories),
          "database: with somebody looking at it, the history is made of all that is remembered (%d; %s)", remembered, LastHistory().said.c_str());
    Check(CloseOverlayWithEscape(opens), "database: Esc closes the overlay again");
}

void CheckDatabaseClosed(const Run& run)
{
    if (run.saveFrom.empty())
        return;  // not a save folder the test may write to, or not one it is meant to
    if (RemembersNothing())
        return;  // nobody looks at the saves then
    const int before = LogCount(" is remembered; "), histories = LogCount("; made of the save games in ");
    Check(GameSavesUnseen(run), "database, window closed: the test wrote a newer save game");
    const ULONGLONG started = GetTickCount64();
    while (LogCount(" is remembered; ") == before && GetTickCount64() - started < 15000)
        RenderFrame();
    Check(LogCount(" is remembered; ") == before + 1, "database, window closed: the save was remembered within %.1f s all the same (%s)",
          static_cast<double>(GetTickCount64() - started) / 1000.0, LogLastWord("data: memory: ", '\r').c_str());
    Check(LogCount("; made of the save games in ") == histories, "database, window closed: the history waits until somebody looks at it");
    Check(DatabaseIsClosed(), "database, window closed: and the file is closed again (%s)", FilesBesideTheLog().c_str());
    RenderFrames(3);
}
