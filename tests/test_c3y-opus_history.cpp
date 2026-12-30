// Which save follows which against the clock, saves cut short, and what is told of the real career. Written by c3y-opus (2026-12-27).
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "c1_base7_lineage.h"
#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/index.h"
#include "fldata/lineage.h"
#include "fldata/savegame.h"
#include "fldata/snapshot.h"
#include "fulldata.h"
#include "made_up_career.h"
#include "plugin/data/memory.h"
#include "plugin/data/remembered.h"

namespace {

namespace fs = std::filesystem;
using tv::data::History;
using tv::data::Remembered;

constexpr uint64_t kSecond = 10000000ull, kHour = 3600 * kSecond;

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

fs::path Scratch(const std::string& name)
{
    const fs::path folder = MiniInstall() / "scratch" / "c3y-opus" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    return folder;
}

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

Remembered::Arrival Arriving(const fl::Snapshot& save, bool seen)
{
    Remembered::Arrival arrival;
    arrival.save = save;
    arrival.written = static_cast<int64_t>(save.written);
    arrival.size = 1000;
    arrival.taken = arrival.written + static_cast<int64_t>(seen ? 3 * kSecond : 72 * kHour);
    return arrival;
}

}  // namespace

// Careers whose clock was right, was put back or forward for a while, changed with summer time, or lost its battery. The mark is there
// exactly where a save follows one that was made later by the clock; never while the clock was right; and it says the same out of the
// memory, before and after the file is opened again.
TEST(c3y_the_mark_against_the_clock_is_there_exactly_where_it_should_be)
{
    const fs::path folder = Scratch("marks");
    std::mt19937 dice(2027);
    int marked[5] = {}, links[5] = {}, wrong = 0, memoryDiffers = 0, reopenDiffers = 0, flightsWrong = 0, flightsMarked = 0, seenMarked = 0;
    for (int round = 0; round < 15; ++round) {
        const int kind = round % 5;
        CareerPlan plan;
        plan.saves = 45;
        plan.seed = 500 + static_cast<unsigned>(round);
        plan.goesBackEvery = 9;
        std::vector<fl::Snapshot> saves = MakeUpCareer(Mini(), plan);
        const size_t from = 5 + dice() % 15, to = from + 3 + dice() % 15;
        for (size_t i = 0; i < saves.size(); ++i) {
            int64_t off = 0;     // how wrong the clock was, local time and UTC alike
            int64_t zone = 2;    // hours ahead of Greenwich
            if (kind == 1 && i >= from && i < to)
                off = -static_cast<int64_t>(30 * kHour);
            if (kind == 2 && i >= from && i < to)
                off = static_cast<int64_t>(500 * kHour);
            if (kind == 3 && i >= from)
                zone = 1;
            if (kind == 4 && i >= from && i < to)
                off = -static_cast<int64_t>(200000 * kHour);
            saves[i].written = static_cast<uint64_t>(static_cast<int64_t>(saves[i].savedAt) + off) - 2 * kHour - dice() % 900000;
            saves[i].savedAt = static_cast<uint64_t>(static_cast<int64_t>(saves[i].savedAt) + off - (2 - zone) * static_cast<int64_t>(kHour));
        }
        // As fl::ReadSnapshots has them.
        std::vector<fl::Snapshot> sorted = saves;
        std::stable_sort(sorted.begin(), sorted.end(), [](const fl::Snapshot& a, const fl::Snapshot& b) { return a.savedAt < b.savedAt; });
        const fl::Lineage lineage = fl::TraceLineage(sorted);
        for (size_t i = 0; i < sorted.size(); ++i) {
            const int parent = lineage.parent[i];
            links[kind] += parent >= 0;
            const bool later = parent >= 0 && sorted[static_cast<size_t>(parent)].written > sorted[i].written;
            wrong += (lineage.againstClock[i] != 0) != later;
            marked[kind] += lineage.againstClock[i] != 0;
        }
        // The flights carry it.
        const History history = tv::data::MakeHistory(fl::Catalog(Mini()), sorted);
        for (const fl::Flight& flight : history.flights) {
            bool any = false;
            for (int at = flight.last; at >= 0 && at != flight.first; at = lineage.parent[static_cast<size_t>(at)])
                any = any || lineage.againstClock[static_cast<size_t>(at)] != 0;
            flightsWrong += any != flight.againstClock;
            flightsMarked += flight.againstClock;
        }
        for (size_t i = 0; i < history.moments.size(); ++i)
            wrong += history.moments[i].againstClock != (lineage.againstClock[i] != 0);

        for (const bool seen : {false, true}) {
            const fs::path file = folder / ("m" + std::to_string(round) + (seen ? "s" : "") + ".db");
            Remembered memory(file);
            CHECK(memory.Open().ok());
            for (const fl::Snapshot& save : saves) {
                int added = 0;
                CHECK(memory.Add({Arriving(save, seen)}, &added).ok());
            }
            const fl::Lineage kept = memory.Lineage();
            if (seen) {
                seenMarked += static_cast<int>(std::count_if(kept.againstClock.begin(), kept.againstClock.end(), [](char one) { return one != 0; }));
            } else if (kept.parent != lineage.parent || kept.againstClock != lineage.againstClock) {
                ++memoryDiffers;
            }
            memory.Close();
            Remembered again(file);
            CHECK(again.Open().ok());
            const fl::Lineage after = again.Lineage();
            reopenDiffers += after.parent != kept.parent || after.againstClock != kept.againstClock;
        }
    }
    const char* const names[] = {"right", "30 h behind for a while", "500 h ahead for a while", "summer time ends", "20 years behind for a while"};
    for (int kind = 0; kind < 5; ++kind)
        std::printf("    clock %-30s %4d links, %3d marked\n", names[kind], links[kind], marked[kind]);
    std::printf("    %d marks wrong; %d flights marked, %d wrongly; the memory differs in %d of 15 (not there when they were made) and marks %d where it was there; opened again %d differ\n", wrong, flightsMarked,
                flightsWrong, memoryDiffers, seenMarked, reopenDiffers);
    CHECK_EQ(wrong, 0);
    CHECK_EQ(flightsWrong, 0);
    CHECK_EQ(marked[0], 0);
    CHECK_EQ(marked[3], 0);
    CHECK(marked[1] > 0 && marked[2] > 0 && marked[4] > 0);
    CHECK_EQ(memoryDiffers, 0);
    CHECK_EQ(reopenDiffers, 0);
}

// The real saves: none refused, none marked, and the lineage that of the rule before the fixes.
TEST(full_c3y_the_real_saves)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    int read = 0, files = 0;
    std::error_code ec;
    std::vector<std::pair<uint64_t, std::string>> texts;  // when it was made
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (_wcsicmp(it->path().extension().c_str(), L".fl") != 0)
            continue;
        ++files;
        fl::Snapshot save;
        std::string error;
        const bool ok = fl::LoadSnapshot(it->path(), &save, &error);
        read += ok;
        if (!ok)
            std::printf("    refused: %s\n", error.c_str());
        if (_wcsicmp(it->path().filename().c_str(), L"Restart.fl") != 0)  // written by hand, its gates first; the history leaves it out
            texts.emplace_back(save.savedAt, fl::DecodeSave(Bytes(it->path())));
    }
    std::sort(texts.begin(), texts.end());
    std::printf("    %d of %d files read\n", read, files);
    CHECK_EQ(read, files);
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, nullptr);
    const fl::Lineage now = fl::TraceLineage(saves), before = base7::TraceLineage(saves);
    CHECK(now.parent == before.parent);
    CHECK_EQ(std::count_if(now.againstClock.begin(), now.againstClock.end(), [](char one) { return one != 0; }), 0);
    int leaving = 0, landing = 0, room = 0, space = 0, other = 0;
    for (const fl::Snapshot& save : saves) {
        const bool docked = !save.pilot.base.empty();
        leaving += fl::MadeOnLeaving(save);
        landing += fl::MadeOnLanding(save);
        room += docked && save.room != 0;
        space += !docked;
        other += docked && save.room == 0 && !fl::MadeOnLeaving(save) && !fl::MadeOnLanding(save);
        if (!docked || save.room == 0)
            std::printf("    %-14s base '%s' room %u title %u story %d\n", save.file.c_str(), save.pilot.base.c_str(), save.room, save.pilot.description, save.pilot.missionNum);
    }
    std::printf("    %d made on leaving, %d on landing, %d in a room, %d in space, %d neither\n", leaving, landing, room, space, other);

    // Half a save was once read as a whole one, a pilot who had been to fewer places; and the cure for that refused whole ones (c1-fable S2,
    // c1-opus S1), which every save above is asked about. Here it is cut at the end of a line, which is where a file that was not written to its end can look whole; and with zeros in the place
    // of what is missing, as Windows leaves a file when the power goes. Between two locked gates nobody can tell: that much is known.
    int cuts = 0, taken = 0, beforeGates = 0, takenBeforeGates = 0, zeros = 0, missingMost = 0;
    const auto cutAt = [&](const std::string& text, size_t end) {
        fl::Snapshot part;
        const bool before = end < std::min(text.find("[locked_gates]"), text.size());
        ++cuts;
        beforeGates += before;
        if (fl::ParseSnapshot(std::string_view(text).substr(0, end), &part, nullptr)) {
            ++taken;
            takenBeforeGates += before;
            missingMost = std::max(missingMost, static_cast<int>(text.size() - end));
        }
        zeros += fl::ParseSnapshot(text.substr(0, end) + std::string(text.size() - end, '\0'), &part, nullptr);
    };
    // Every save where it matters: without the last line before the gates, the last group, all groups and lists, its second half.
    // The whole way through, some thousand cuts for a few saves, only the oldest, every twentieth after it and the newest two: it takes
    // seconds for each, and the folder grows with every flight. FLHDE_EVERY_CUT=1 does it to all of them, for the run before a release.
    const bool every = !fulldata::Variable("FLHDE_EVERY_CUT").empty();
    int through = 0;
    for (size_t save = 0; save < texts.size(); ++save) {
        const std::string& text = texts[save].second;
        const size_t gates = std::min(text.find("[locked_gates]"), text.size());
        for (const size_t end : {text.rfind('\n', gates - 2) + 1, text.rfind("[Group]"), text.find("[mPlayer]"), text.find('\n', text.size() / 2) + 1}) {
            CHECK(end > 0 && end < gates);
            if (end > 0 && end < gates)
                cutAt(text, end);
        }
        if (!every && save % 20 != 0 && save + 2 < texts.size())
            continue;
        ++through;
        std::vector<size_t> ends;
        for (size_t at = text.find('\n'); at != std::string::npos; at = text.find('\n', at + 1))
            ends.push_back(at + 1);
        ends.pop_back();
        for (size_t i = 0; i < ends.size(); i += i + 700 > ends.size() ? 1 : 37)
            cutAt(text, ends[i]);
    }
    std::printf("    %d cuts at a line's end, %d of %zu saves all the way through: %d read as whole, the most missing of them %d bytes; %d of %d before the gates; with zeros behind the cut %d\n", cuts,
                through, texts.size(), taken, missingMost, takenBeforeGates, beforeGates, zeros);
    CHECK_EQ(takenBeforeGates, 0);
    CHECK_EQ(zeros, 0);
}

// What the page says, line for line, for a comparison with another tree: FLHDE_WORDS names the file (see fulldata_the_players_career_in_words).
