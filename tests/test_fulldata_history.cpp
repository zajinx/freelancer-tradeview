// The history made from a player's own saves (see fulldata.h): what has to hold whoever the
// player is. Set FLHDE_STORY to a file's name to have the career written there as text.
#include "fulldata.h"

#include <cmath>
#include <ctime>
#include <fstream>
#include <set>

#include "fldata/access.h"
#include "fldata/events.h"
#include "fldata/flhash.h"
#include "fldata/ledger.h"
#include "fldata/lineage.h"

namespace {

namespace fs = std::filesystem;
using fl::EventKind;

const std::vector<fl::Snapshot>* RealSaves()
{
    static std::vector<fl::Snapshot> saves;
    static bool read = false;
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return nullptr;
    if (!read) {
        std::vector<std::string> problems;
        saves = fl::ReadSnapshots(folder, &problems);
        for (const std::string& problem : problems)
            std::printf("    not read: %s\n", problem.c_str());
        CHECK(problems.empty());
        read = true;
    }
    return &saves;
}

const fl::Catalog* RealCatalog()
{
    static const fl::Catalog* catalog = nullptr;
    const fl::Index* index = fulldata::Install();
    if (index != nullptr && catalog == nullptr)
        catalog = new fl::Catalog(*index);
    return catalog;
}

// --- plain text, for reading only -----------------------------------------------------------------

std::string Money(double credits)
{
    std::string digits = std::to_string(std::llabs(std::llround(credits)));
    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3)
        digits.insert(static_cast<size_t>(at), ",");
    return digits;
}

std::string Two(double value)
{
    char text[40];
    std::snprintf(text, sizeof(text), "%.2f", value);
    return text;
}

std::string Moment(uint64_t ticks)
{
    // From 100 ns since 1601 to seconds since 1970; the save has local time, so no zone comes in.
    const time_t seconds = static_cast<time_t>(ticks / 10000000u - 11644473600u);
    std::tm when = {};
    gmtime_s(&when, &seconds);
    char text[40];
    std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &when);
    return text;
}

std::string Where(const fl::Place& place) { return place.base >= 0 ? place.baseName : "space in " + place.systemName; }

std::string Worth(const fl::Event& event)
{
    if (event.money == fl::Money::None)
        return {};
    const char* how = event.money == fl::Money::Exact ? "" : event.money == fl::Money::AddsUp ? "listed price, and it adds up: " : "about ";
    return std::string(", ") + how + (event.credits < 0 ? "-" : "+") + Money(event.credits);
}

std::string Tell(const fl::Event& event)
{
    const std::string count = std::to_string(event.count);
    const std::string goods = count + " " + (event.what.name.empty() ? "of something unknown" : event.what.name);
    const std::string at = event.place.base >= 0 ? " at " + event.place.baseName : "";
    const std::string mission = (event.count > 1 ? count + " missions" : std::string("a mission")) + (event.story ? " of the story" : " from the job board") +
                                (event.what.name.empty() ? "" : " for " + event.what.name) +
                                (event.against.name.empty() ? "" : " against " + event.against.name);
    switch (event.kind) {
    case EventKind::Began: return "First save, with " + Money(event.credits) + " credits";
    case EventKind::Repaired: return "Repaired the ship (worst part was at " + Two(event.before) + ")";
    case EventKind::Sold: return "Sold " + goods + at + Worth(event);
    case EventKind::ShipChanged: return "New ship: " + event.what.name + ", was " + event.old.name + at + Worth(event);
    case EventKind::Removed: return "Removed " + goods + (event.traded != 0 ? ", sold " + std::to_string(event.traded) + at : "") + Worth(event);
    case EventKind::Fitted: return "Fitted " + goods + (event.traded != 0 ? ", bought " + std::to_string(event.traded) + at : "") + Worth(event);
    case EventKind::Bought: return "Bought " + goods + at + Worth(event);
    case EventKind::MissionTaken:
        return "Took " + mission + at + (event.amount > 0 ? ", pays " + Money(event.amount) : "");
    case EventKind::Left: return "Left " + event.place.baseName;
    case EventKind::Travelled: {
        std::string text = "Travelled " + (event.way.empty() ? std::string() : event.way[0].fromName);
        for (const fl::Hop& hop : event.way)
            text += " > " + hop.toName + (hop.kind == fl::JumpKind::Hole ? " (by jump hole)" : "") + (hop.fresh ? "*" : "");
        return text + (event.supported ? "" : " (not borne out by the save)");
    }
    case EventKind::FoundSystem: return "First time in " + event.place.systemName;
    case EventKind::FoundBase: return "First landing on " + event.place.baseName + " (" + event.place.systemName + ")";
    case EventKind::UsedHole: return "First flight through the hole " + event.way[0].fromName + " > " + event.way[0].toName;
    case EventKind::FoundHole: return "Found a jump hole in " + event.way[0].fromName + ", leads to " + event.way[0].toName;
    case EventKind::Charted: return "New on the map: " + count + " other things";
    case EventKind::Destroyed: return "Destroyed " + goods;
    case EventKind::Damaged: return "Ship damaged (worst part " + Two(event.after) + ")";
    case EventKind::PickedUp: return "Picked up " + goods + (event.forMission ? " (a mission's)" : "");
    case EventKind::Used: return "Used " + goods;
    case EventKind::Lost: return "Lost " + goods + (event.forMission ? " (a mission's)" : "");
    case EventKind::MissionDone: return "Finished " + mission + Worth(event);
    case EventKind::MissionFailed: return "Failed " + mission;
    case EventKind::MissionGivenUp: return "Gave up " + mission;
    case EventKind::StoryReached:
        return "Story: point " + std::to_string(event.numberBefore) + " > " + std::to_string(event.number) + (event.text.empty() ? "" : ", \"" + event.text + "\"");
    case EventKind::StoryNote: {
        std::string text = event.text;  // "*PERSONAL ENTRY:", an empty line, the text
        for (char& c : text)
            c = c == '\n' || c == '\r' ? ' ' : c;
        const size_t cut = text.size() > 90 ? text.find(' ', 90) : std::string::npos;
        return "Diary: " + (cut != std::string::npos ? text.substr(0, cut) + " ..." : text);
    }
    case EventKind::Landed: return "Landed on " + event.place.baseName;
    case EventKind::LevelChanged: return "Level " + std::to_string(event.numberBefore) + " > " + std::to_string(event.number);
    case EventKind::StandingChanged: {
        const char* crossed = event.crossing == fl::Crossing::BecameHostile      ? ", now hostile"
                              : event.crossing == fl::Crossing::NoLongerHostile  ? ", no longer hostile"
                              : event.crossing == fl::Crossing::BecameFriendly   ? ", now friendly"
                              : event.crossing == fl::Crossing::NoLongerFriendly ? ", no longer friendly"
                                                                                 : "";
        return "Standing with " + event.what.name + " " + Two(event.before) + " > " + Two(event.after) + crossed;
    }
    case EventKind::OtherMoney: return std::string("Other ") + (event.credits < 0 ? "costs -" : "income +") + Money(event.credits);
    }
    return "?";
}

std::string Head(const fl::Flight& flight)
{
    std::string text = Where(flight.from) + (flight.state == fl::Flight::State::OnBase ? ", still there" : " > " + Where(flight.to));
    text += "  |  " + std::to_string(static_cast<int>(flight.seconds / 60.0 + 0.5)) + " min  |  " + (flight.credits < 0 ? "-" : "+") + Money(flight.credits) + " credits";
    if (flight.jumps > 0)
        text += "  |  " + std::to_string(flight.jumps) + (flight.jumps == 1 ? " jump" : " jumps");
    for (size_t i = 0; i < flight.cargo.size(); ++i)
        text += (i == 0 ? "  |  aboard: " : ", ") + std::to_string(flight.cargo[i].count) + " " + flight.cargo[i].good.name;
    return text + "  |  " + Moment(flight.ended);
}

}  // namespace

TEST(fulldata_every_real_save_is_a_snapshot_with_one_place)
{
    const std::vector<fl::Snapshot>* saves = RealSaves();
    if (saves == nullptr)
        return;
    CHECK(!saves->empty());
    const fl::Lineage lineage = fl::TraceLineage(*saves);
    std::vector<int> places(saves->size(), 0);
    size_t off = 0;
    for (const fl::Lineage::Career& career : lineage.careers) {
        for (const int i : career.line)
            ++places[static_cast<size_t>(i)];
        for (const fl::Lineage::Branch& branch : career.branches) {
            off += branch.snapshots.size();
            for (const int i : branch.snapshots)
                ++places[static_cast<size_t>(i)];
        }
    }
    for (const int count : places)
        CHECK_EQ(count, 1);
    // The save made last ends the line being played.
    CHECK(lineage.current >= 0);
    if (lineage.current >= 0)
        CHECK_EQ(lineage.careers[static_cast<size_t>(lineage.current)].line.back(), static_cast<int>(saves->size()) - 1);
    for (size_t i = 0; i < saves->size(); ++i)
        if (lineage.parent[i] >= 0)
            CHECK(fl::CanFollow((*saves)[static_cast<size_t>(lineage.parent[i])], (*saves)[i]));
    std::printf("    %zu saves, %zu careers, %zu off the lines\n", saves->size(), lineage.careers.size(), off);
}

TEST(fulldata_what_happened_adds_up_to_the_last_credit)
{
    const std::vector<fl::Snapshot>* saves = RealSaves();
    const fl::Catalog* catalog = RealCatalog();
    if (saves == nullptr || catalog == nullptr)
        return;
    const std::string story = fulldata::Variable("FLHDE_STORY");
    std::ofstream out;
    if (!story.empty())
        out.open(fs::u8path(story), std::ios::binary);
    const fl::Lineage lineage = fl::TraceLineage(*saves);
    for (const fl::Lineage::Career& career : lineage.careers) {
        const std::vector<fl::Stretch> stretches = fl::StretchesOf(*catalog, *saves, career.line);
        const std::vector<fl::Flight> flights = fl::FlightsOf(*catalog, *saves, stretches);
        double change = 0.0, events = 0.0;
        int number = 0;
        for (const fl::Flight& flight : flights) {
            change += flight.credits;
            out << "\n" << ++number << ". " << Head(flight) << "\n";
            for (const fl::Event& event : flight.events) {
                events += event.credits;
                out << "     " << Tell(event) << "\n";
            }
        }
        const fl::Snapshot& first = (*saves)[static_cast<size_t>(career.line.front())];
        const fl::Snapshot& last = (*saves)[static_cast<size_t>(career.line.back())];
        CHECK_NEAR(change, last.pilot.money - first.pilot.money, 0.001);
        CHECK_NEAR(events, last.pilot.money, 0.001);

        const fl::Ledger ledger = fl::MakeLedger(*catalog, *saves, stretches);
        CHECK_NEAR(ledger.first + ledger.goodsSpent + ledger.goodsEarned + ledger.ships + ledger.equipment + ledger.supplies + ledger.missions +
                       ledger.otherIncome + ledger.otherCosts,
                   ledger.last, 0.001);
        out << "\nLedger: goods " << ledger.goodsEarned << " " << ledger.goodsSpent << ", ships " << ledger.ships << ", equipment " << ledger.equipment
            << ", supplies " << ledger.supplies << ", missions " << ledger.missions << ", other " << ledger.otherIncome << " " << ledger.otherCosts << "\n";
        for (const fl::Ledger::Run& run : ledger.runs)
            out << "     " << run.units << " " << run.good.name << ", "
                << (run.origin == fl::Ledger::Run::Origin::Bought     ? "bought at " + run.from.baseName
                    : run.origin == fl::Ledger::Run::Origin::PickedUp ? std::string("picked up")
                                                                      : std::string("aboard from the start"))
                << ", sold at " << run.to.baseName << ": about " << Money(run.Profit()) << ", " << static_cast<int>(run.seconds / 60) << " min\n";
        int held = 0, aboard = 0;
        for (const fl::Ledger::GoodRecord& good : ledger.goods)
            held += good.held;
        for (const fl::Snapshot::Carried& load : last.hold)
            aboard += !load.mission && catalog->WareOf(load.item) == fl::Ware::Commodity ? load.count : 0;
        CHECK_EQ(held, aboard);
    }
}

TEST(fulldata_every_step_of_the_way_is_sound)
{
    const std::vector<fl::Snapshot>* saves = RealSaves();
    const fl::Catalog* catalog = RealCatalog();
    if (saves == nullptr || catalog == nullptr)
        return;
    const fl::Lineage lineage = fl::TraceLineage(*saves);
    int ways = 0, supported = 0, addUp = 0, trades = 0;
    for (size_t i = 0; i < saves->size(); ++i) {
        if (lineage.parent[i] < 0)
            continue;
        const fl::Snapshot& before = (*saves)[static_cast<size_t>(lineage.parent[i])];
        const fl::Snapshot& after = (*saves)[i];
        const std::vector<fl::Event> events = fl::EventsBetween(*catalog, before, after);
        double sum = 0.0;
        std::set<int> systems = {catalog->Of(before).system};
        bool left = false, landed = false, traded = false, exact = false;
        for (const fl::Event& event : events) {
            sum += event.credits;
            left = left || event.kind == EventKind::Left;
            landed = landed || event.kind == EventKind::Landed;
            traded = traded || event.money == fl::Money::Estimated || event.money == fl::Money::AddsUp;
            exact = exact || event.money == fl::Money::AddsUp;
            if (event.money == fl::Money::Estimated || event.money == fl::Money::AddsUp)
                CHECK(event.place.base >= 0);  // whatever has a listed price has a base that lists it
            if (event.kind != EventKind::Travelled)
                continue;
            // One end after the other, from where the pilot was to where the pilot is.
            ++ways;
            supported += event.supported ? 1 : 0;
            CHECK_EQ(event.way.front().from, catalog->Of(before).system);
            CHECK_EQ(event.way.back().to, catalog->Of(after).system);
            for (size_t k = 0; k < event.way.size(); ++k) {
                systems.insert(event.way[k].to);
                if (k > 0)
                    CHECK_EQ(event.way[k].from, event.way[k - 1].to);
            }
        }
        CHECK_NEAR(sum, after.pilot.money - before.pilot.money, 0.001);
        // Every system entered for the first time was come through, and every base first landed on is on the way.
        for (const fl::Event& event : events)
            if (event.kind == EventKind::FoundSystem || event.kind == EventKind::FoundBase)
                CHECK(systems.count(event.place.system) != 0);
        CHECK(!landed || !after.pilot.base.empty());
        CHECK(!left || !before.pilot.base.empty());
        trades += traded ? 1 : 0;
        addUp += exact ? 1 : 0;
    }
    std::printf("    %d ways, %d borne out by the saves; %d steps with trades, %d of them add up\n", ways, supported, trades, addUp);
}

TEST(fulldata_an_open_mission_pays_what_the_log_says)
{
    const std::vector<fl::Snapshot>* saves = RealSaves();
    if (saves == nullptr)
        return;
    int open = 0;
    for (const fl::Snapshot& save : *saves) {
        if (!save.job.Any())
            continue;
        ++open;
        double reward = 0.0;
        for (const fl::LogText& line : save.log)
            for (const fl::LogText& part : line.parts)
                if (line.id == 327681 && part.id == 327682 && part.values.size() == 2 && reward == 0.0)
                    reward = part.values[1].value;
        CHECK_EQ(reward, save.job.reward);
    }
    std::printf("    %d saves with a mission of the job board open\n", open);
}

TEST(fulldata_what_a_save_names_is_in_the_install)
{
    const std::vector<fl::Snapshot>* saves = RealSaves();
    const fl::Catalog* catalog = RealCatalog();
    if (saves == nullptr || catalog == nullptr)
        return;
    for (const fl::Snapshot& save : *saves) {
        CHECK(save.savedAt != 0);
        CHECK(catalog->Of(save).system >= 0);
        CHECK(catalog->Ship(save.pilot.ship).index >= 0);
        for (const fl::Snapshot::Fitted& fitted : save.fitted)
            CHECK(!catalog->Good(fitted.item).name.empty());
        for (const fl::Snapshot::Carried& load : save.hold)
            CHECK(!catalog->Good(load.item).name.empty());
        for (const fl::Snapshot::Tally& tally : save.killsByShip)
            CHECK(!catalog->Ship(tally.what).name.empty());
        for (const fl::Snapshot::Mark& mark : save.map)  // the factions met, by their 16-bit number
            if (mark.what < 65536)
                CHECK(catalog->FactionById(mark.what).index >= 0);
        if (save.job.Any()) {
            CHECK(catalog->FactionById(save.job.offeredBy).index >= 0);
            CHECK(catalog->FactionById(save.job.against).index >= 0);
            CHECK(catalog->BaseIndex(save.job.offeredAt) >= 0);
        }
    }
}
