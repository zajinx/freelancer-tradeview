// c3y-fable: writes what the history makes of the player's own saves to a file, so that two trees can be compared line by
// line (this file compiles in base8 and in the tree with the second round of fixes). It checks nothing by itself.
//   C3Y_DUMP  the file to write; not set: skipped
// Uses only what both trees have. The memory's file is made under the build folder.
#include "testing.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_set>
#include <vector>

#include "fixture_install.h"
#include "fldata/events.h"
#include "fldata/eventwords.h"
#include "fldata/ledger.h"
#include "fldata/lineage.h"
#include "fldata/snapshot.h"
#include "fulldata.h"
#include "plugin/data/memory.h"
#include "plugin/data/remembered.h"

namespace {

namespace fs = std::filesystem;

void DumpEvent(std::ostream& out, const fl::Event& e)
{
    out << "      ev kind=" << static_cast<int>(e.kind) << " when=" << static_cast<int>(e.when) << " exact=" << e.exact << " credits=" << static_cast<long long>(e.credits)
        << " money=" << static_cast<int>(e.money) << " base=" << e.place.baseName << " sys=" << e.place.systemName << " other=" << e.otherPlace << " known="
        << e.PlaceIsKnown() << " what=" << e.what.nickname << " old=" << e.old.nickname << " count=" << e.count << " traded=" << e.traded << " unit="
        << static_cast<long long>(e.unitPrice) << " withShip=" << e.withShip << " mission=" << e.forMission << " story=" << e.story << " n=" << e.number << "\n";
}

void DumpFlight(std::ostream& out, const fl::Narrator& narrator, const fl::Flight& flight, int number)
{
    const fl::FlightWords words = narrator.Tell(flight);
    out << "  flight " << number << " state=" << static_cast<int>(flight.state) << " first=" << flight.first << " last=" << flight.last << " from=" << flight.from.baseName
        << " to=" << flight.to.baseName << " seconds=" << static_cast<long long>(flight.seconds) << " credits=" << static_cast<long long>(flight.credits)
        << " jumps=" << flight.jumps << " destroyed=" << flight.destroyed << " missions=" << flight.missions << " | " << words.route << " | " << words.time << " | "
        << words.credits << " | " << words.jumps << "\n";
    for (const fl::Flight::Load& load : flight.cargo)
        out << "      cargo " << load.count << " " << load.good.nickname << "\n";
    for (const fl::Event& event : flight.events)
        DumpEvent(out, event);
    for (const fl::Chapter& chapter : words.chapters) {
        out << "    " << fl::TextOf(chapter.title) << "\n";
        for (const fl::EventLine& line : chapter.lines) {
            out << "       " << fl::TextOf(line) << "\n";
            for (const fl::Words& folded : line.folded)
                out << "          " << fl::TextOf(folded) << "\n";
        }
    }
}

void DumpLedger(std::ostream& out, const fl::Ledger& ledger)
{
    out << "  ledger first=" << static_cast<long long>(ledger.first) << " last=" << static_cast<long long>(ledger.last) << " goodsSpent=" << static_cast<long long>(ledger.goodsSpent)
        << " goodsEarned=" << static_cast<long long>(ledger.goodsEarned) << " ships=" << static_cast<long long>(ledger.ships) << " equipment="
        << static_cast<long long>(ledger.equipment) << " supplies=" << static_cast<long long>(ledger.supplies) << " missions=" << static_cast<long long>(ledger.missions)
        << " otherIncome=" << static_cast<long long>(ledger.otherIncome) << " otherCosts=" << static_cast<long long>(ledger.otherCosts) << " seconds="
        << static_cast<long long>(ledger.seconds) << "\n";
    for (const fl::Ledger::Run& run : ledger.runs)
        out << "    run " << run.units << " " << run.good.nickname << " origin=" << static_cast<int>(run.origin) << " " << run.from.baseName << " > " << run.to.baseName
            << " spent=" << static_cast<long long>(run.spent) << " earned=" << static_cast<long long>(run.earned) << " trips=" << run.trips << " seconds="
            << static_cast<long long>(run.seconds) << " addsUp=" << run.addsUp << "\n";
    for (const fl::Ledger::GoodRecord& good : ledger.goods)
        out << "    good " << good.good.nickname << " bought=" << good.bought << " pickedUp=" << good.pickedUp << " sold=" << good.sold << " lost=" << good.lost << " held="
            << good.held << " spent=" << static_cast<long long>(good.spent) << " earned=" << static_cast<long long>(good.earned) << "\n";
}

void DumpLineage(std::ostream& out, const std::vector<fl::Snapshot>& list, const fl::Lineage& lineage)
{
    for (size_t i = 0; i < list.size(); ++i)
        out << "  save " << i << " " << list[i].file << " content=" << list[i].content << " parent="
            << (lineage.parent[i] >= 0 ? list[static_cast<size_t>(lineage.parent[i])].content : 0) << " career=" << lineage.career[i] << " onLine="
            << static_cast<int>(lineage.onLine[i]) << "\n";
    out << "  current=" << lineage.current << " careers=" << lineage.careers.size() << "\n";
    for (const fl::Lineage::Career& career : lineage.careers) {
        out << "  line:";
        for (const int save : career.line)
            out << " " << list[static_cast<size_t>(save)].file;
        out << "\n";
        for (const fl::Lineage::Branch& branch : career.branches) {
            out << "  branch from " << list[static_cast<size_t>(branch.from)].file << ":";
            for (const int save : branch.snapshots)
                out << " " << list[static_cast<size_t>(save)].file;
            out << "\n";
        }
    }
}

}  // namespace

TEST(c3y_dump_of_the_players_own_saves)
{
    const std::string file = fulldata::Variable("C3Y_DUMP");
    if (file.empty()) {
        testing::Skip("C3Y_DUMP is not set");
        return;
    }
    fs::path folder;
    const fl::Index* index = fulldata::Install();
    if (index == nullptr || !fulldata::Saves(&folder))
        return;
    std::vector<std::string> problems;
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, &problems);
    std::ofstream out(fs::u8path(file), std::ios::binary);
    out << "saves " << saves.size() << " problems " << problems.size() << "\n";
    for (const std::string& problem : problems)
        out << "  problem " << problem << "\n";
    for (size_t i = 0; i < saves.size(); ++i)
        out << "  read " << i << " " << saves[i].file << " savedAt=" << saves[i].savedAt << " base=" << saves[i].pilot.base << " room=" << saves[i].room << " title="
            << saves[i].pilot.description << " money=" << static_cast<long long>(saves[i].pilot.money) << " played=" << static_cast<long long>(saves[i].pilot.secondsPlayed)
            << " systems=" << saves[i].visited.systems.size() << " bases=" << saves[i].visited.bases.size() << " marks=" << saves[i].map.size() << " hold="
            << saves[i].hold.size() << " fitted=" << saves[i].fitted.size() << "\n";

    const fl::Catalog catalog(*index);
    const fl::Narrator narrator(catalog);
    const fl::Lineage lineage = fl::TraceLineage(saves);
    out << "lineage by TraceLineage\n";
    DumpLineage(out, saves, lineage);

    out << "flights by the library\n";
    for (const fl::Lineage::Career& career : lineage.careers) {
        const std::vector<fl::Stretch> stretches = fl::StretchesOf(catalog, saves, career.line);
        int number = 0;
        for (const fl::Flight& flight : fl::FlightsOf(catalog, saves, stretches))
            DumpFlight(out, narrator, flight, ++number);
        DumpLedger(out, fl::MakeLedger(catalog, saves, stretches));
    }

    out << "history by the plugin, from the saves alone\n";
    const tv::data::History history = tv::data::MakeHistory(catalog, saves);
    out << "  careers=" << history.careers << " career=" << history.career << " line=" << history.line.size() << " flights=" << history.flights.size()
        << " offLine=" << history.offLine.size() << " flightsOffLine=" << history.flightsOffLine << "\n";
    int number = 0;
    for (const fl::Flight& flight : history.flights)
        DumpFlight(out, narrator, flight, ++number);
    DumpLedger(out, history.ledger);
    for (const tv::data::History::OffLine& off : history.offLine) {
        out << "  off line from " << off.from << "\n";
        for (const fl::Flight& flight : off.flights)
            DumpFlight(out, narrator, flight, ++number);
    }

    // The same saves by way of the memory, taken in as one start of the game would: all at once, long after they were made.
    const fs::path scratch = MiniInstall() / "scratch" / "c3y-dump";
    std::error_code ec;
    fs::remove_all(scratch, ec);
    fs::create_directories(scratch, ec);
    tv::data::Remembered memory(scratch / "computer.db");
    CHECK(memory.Open().ok());
    std::vector<tv::data::Remembered::Arrival> arrivals;
    for (const fl::Snapshot& save : saves) {
        tv::data::Remembered::Arrival arrival;
        arrival.save = save;
        arrival.written = static_cast<int64_t>(save.written);
        arrival.size = 1000;
        arrival.folder = 7;
        arrivals.push_back(std::move(arrival));
    }
    int added = 0;
    CHECK(memory.Add(arrivals, &added).ok());
    out << "lineage by the memory, " << added << " taken in\n";
    DumpLineage(out, memory.List(), memory.Lineage(7));
    memory.Close();
    // And after a second start.
    tv::data::Remembered again(scratch / "computer.db");
    CHECK(again.Open().ok());
    out << "lineage by the memory after a second start\n";
    DumpLineage(out, again.List(), again.Lineage(7));
    again.Close();
    std::printf("    wrote %s\n", file.c_str());
}
