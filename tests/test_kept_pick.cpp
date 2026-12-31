// What is picked, from one start of the game to the next: the file (src/plugin/data/kept_pick.h), and what the window makes of it
// (src/plugin/ui/kept_route.h). Every "start of the game" here is a PickKeeper of its own and pages that have let go of everything.
#include "testing.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "page_window.h"
#include "plugin/config.h"
#include "plugin/data/kept_pick.h"
#include "plugin/ui/kept_route.h"

namespace {

using namespace pages;
using tv::data::KeptPick;
using Kind = KeptPick::Kind;
namespace fs = std::filesystem;

int Good(const char* nickname) { return Mini().goods.FindGood(nickname); }
int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }

KeptPick Route()
{
    KeptPick pick;
    pick.kind = Kind::Route;
    pick.pilot = "Trent = the 2nd; Rațu";
    pick.good = "commodity_gold";
    pick.from = "Aa01_01_Base";
    pick.to = "Bb01_01_Base";
    pick.units = 20;
    pick.hold = 25;
    pick.credits = 25800.0;
    pick.gatesOnly = true;
    return pick;
}

// A folder of the test's own under the build folder, empty.
fs::path Folder()
{
    const fs::path folder = fs::path(TV_PACK_SCRATCH).parent_path() / "kept-pick";
    fs::remove_all(folder);
    fs::create_directories(folder);
    return folder;
}

std::string Bytes(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

size_t Files(const fs::path& folder) { return static_cast<size_t>(std::distance(fs::directory_iterator(folder), fs::directory_iterator())); }

// One start of the game, with that in the file, as the window goes through its frames.
struct Session {
    explicit Session(const Player& player, const KeptPick& kept = KeptPick(), void (*page)(const ui::Frame&) = ui::DrawTradeRoutes) : window(page, 1140.0f, 660.0f)
    {
        tv::g_cfg = tv::Config();
        window.frame.patrols = &MiniPatrols();
        window.frame.repRules = nullptr;
        stand_ins::KeptPick() = std::make_shared<KeptPick>(kept);
        stand_ins::PicksStored().clear();
        Is(player);
        ui::ClearTheMap(window.frame);                       // of the session before
        window.frame.shared->routeOwner = ui::kTabRoutes;  // as it is when the game starts
        stand_ins::Logged().clear();
    }
    ~Session()
    {
        ui::ClearTheMap(window.frame);
        stand_ins::KeptPick().reset();
    }
    void Is(const Player& player)
    {
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        ++window.frame.knownVersion;
        window.frame.tabFrames = 0;
    }
    // As overlay.cpp does it.
    std::string Frames()
    {
        std::string text;
        for (int i = 0; i < 6; ++i) {
            keeper.PickAgain(window.frame);
            ui::KeepRunOnMapCurrent(window.frame);
            ui::KeepPickedRouteCurrent(window.frame);
            text = window.Draw(1);
            keeper.KeepWhatIsPicked(window.frame);
        }
        return Flat(text);
    }
    // What was written last; and there has to have been something.
    KeptPick Stored() const
    {
        CHECK(!stand_ins::PicksStored().empty());
        return stand_ins::PicksStored().empty() ? KeptPick() : stand_ins::PicksStored().back();
    }
    const ui::Shared& On() const { return *window.frame.shared; }

    Window window;
    ui::PickKeeper keeper;
};

Player Trader()
{
    Player player = Now("four-systems.fl");
    player.pilot.name = "Trent";
    player.pilot.system = Mini().universe.FindSystem("Bb01");
    player.pilot.base = -1;
    player.pilot.standing.clear();
    player.pilot.closedJumps.assign(Mini().universe.jumps.size(), 0);
    player.pilot.closedBases.clear();
    player.pilot.hold = 25;
    player.pilot.money = 25800.0;
    player.pilot.cargo.clear();
    return player;
}

}  // namespace

TEST(kept_pick_reads_back_what_it_wrote)
{
    std::vector<KeptPick> picks = {Route()};
    KeptPick there = Route();
    there.kind = Kind::RoundTrip;
    picks.push_back(there);  // with nothing to carry back
    there.goodBack = "commodity_water";
    there.unitsBack = 25;
    there.gatesOnly = false;
    picks.push_back(there);
    KeptPick load;
    load.kind = Kind::Hold;
    load.good = "commodity_engines";
    load.to = "Cc01_01_Base";
    picks.push_back(load);  // nobody's: no save could be read
    KeptPick run;
    run.kind = Kind::Run;
    run.pilot = "Trent";
    run.good = "commodity_gold";
    run.from = "Aa01_01_Base";
    run.to = "Bb01_01_Base";
    run.way = "quietest";
    picks.push_back(run);
    for (const KeptPick& pick : picks) {
        KeptPick back;
        std::string problem;
        CHECK(tv::data::ReadKeptPickText(tv::data::KeptPickText(pick), &back, &problem));
        CHECK_EQ(problem, std::string());
        CHECK(back == pick);
    }
}

TEST(kept_pick_takes_nothing_that_is_not_whole)
{
    const std::string whole = tv::data::KeptPickText(Route());
    KeptPick back;
    std::string problem;
    for (size_t length = 0; length < whole.size() - 2; ++length) {  // but for the end of its last line
        problem.clear();
        const bool read = tv::data::ReadKeptPickText(whole.substr(0, length), &back, &problem);
        if (read || problem.empty() || back.kind != Kind::None)
            std::printf("    cut at %u of %u\n", static_cast<unsigned>(length), static_cast<unsigned>(whole.size()));
        CHECK(!read && !problem.empty() && back.kind == Kind::None);
    }
    const auto with = [&whole](const std::string& line, const std::string& instead) {
        std::string text = whole;
        const size_t at = text.find(line);
        CHECK(at != std::string::npos);
        return text.replace(at, line.size(), instead);
    };
    CHECK(tv::data::ReadKeptPickText(with("end = yes", "more = later\r\nend = yes"), &back, &problem));  // a line more is no harm
    for (const std::string& text : {with("version = 1", "version = 2"), with("picked = route", "picked = nose"), with("picked = route", "picked = run"), with("units = 20", "units = -20"),
                                    with("units = 20", "units = 0"), with("units = 20", "units = 99999999999"), with("good = commodity_gold", "good = "), with("from = Aa01_01_Base", "from Aa01"),
                                    std::string("\0\0\0\0\0\0", 6), std::string(3000, 'x')}) {
        CHECK(!tv::data::ReadKeptPickText(text, &back, &problem));
        CHECK(back.kind == Kind::None);
    }
}

TEST(kept_pick_the_file_is_there_as_long_as_something_is_picked)
{
    const fs::path folder = Folder(), file = folder / "picked-route.txt";
    KeptPick back = Route();
    std::string problem;
    CHECK(tv::data::LoadKeptPick(file, &back, &problem));  // no file: nothing is picked
    CHECK(back.kind == Kind::None && problem.empty());
    CHECK(tv::data::SaveKeptPick(file, KeptPick(), &problem));  // and nothing to delete
    CHECK(tv::data::SaveKeptPick(file, Route(), &problem));
    CHECK_EQ(Files(folder), size_t(1));  // the one it is written to first is gone
    CHECK_EQ(Bytes(file), tv::data::KeptPickText(Route()));
    KeptPick other = Route();
    other.to = "Cc01_01_Base";
    CHECK(tv::data::SaveKeptPick(file, other, &problem));
    CHECK(tv::data::LoadKeptPick(file, &back, &problem));
    CHECK(back == other);
    CHECK(tv::data::SaveKeptPick(file, KeptPick(), &problem));
    CHECK_EQ(Files(folder), size_t(0));
    CHECK_EQ(problem, std::string());
}

TEST(kept_pick_a_file_that_cannot_be_used_is_a_problem_and_no_more)
{
    const fs::path folder = Folder(), file = folder / "picked-route.txt";
    std::ofstream(file, std::ios::binary) << std::string(10000, 'x');
    KeptPick back;
    std::string problem;
    CHECK(!tv::data::LoadKeptPick(file, &back, &problem));
    CHECK_EQ(problem, std::string("it is far too large"));
    // A folder in its place can be neither read nor written over nor deleted.
    fs::remove(file);
    fs::create_directories(file / "in the way");
    for (const KeptPick& pick : {Route(), KeptPick()}) {
        problem.clear();
        CHECK(!tv::data::SaveKeptPick(file, pick, &problem));
        CHECK(!problem.empty());
    }
    problem.clear();
    CHECK(!tv::data::LoadKeptPick(file, &back, &problem) && !problem.empty());
    CHECK_EQ(Files(folder), size_t(1));  // nothing is left lying about
    problem.clear();
    CHECK(!tv::data::SaveKeptPick(folder / "no such folder" / "picked-route.txt", Route(), &problem) && !problem.empty());
}

TEST(kept_pick_a_route_is_back_at_the_next_start)
{
    const Player player = Trader();
    KeptPick kept;
    {
        Session first(player);
        first.Frames();
        CHECK(stand_ins::PicksStored().empty());  // nothing picked, nothing written
        CHECK(first.window.Click("ui: route row 1"));
        first.Frames();
        kept = first.Stored();
        CHECK(kept.kind == Kind::Route);
        CHECK_EQ(kept.pilot, std::string("Trent"));
        CHECK_EQ(stand_ins::PicksStored().size(), size_t(1));
        first.Frames();
        CHECK_EQ(stand_ins::PicksStored().size(), size_t(1));  // once, not in every frame
    }
    // Its cargo has been paid for since, and the pilot is elsewhere.
    Player later = player;
    later.pilot.money = 5.0;
    later.pilot.system = Mini().universe.FindSystem("Cc01");
    later.pilot.base = -1;
    Session next(later, kept);
    const std::string text = next.Frames();
    CHECK(stand_ins::LoggedLine("ui: picked again, as it was before the game was left: the route with "));
    CHECK_EQ(next.On().routeGood, Good(kept.good.c_str()));
    CHECK_EQ(next.On().routeFrom, Base(kept.from.c_str()));
    CHECK_EQ(next.On().routeTo, Base(kept.to.c_str()));
    CHECK(!next.On().routeWay.empty());
    CHECK(Has(text, "Buy " + std::to_string(kept.units) + " x "));  // as it was picked, not as the purse is now
    CHECK(stand_ins::PicksStored().empty());                        // the file has it already
    // Let go of, it does not come back.
    CHECK(next.window.Click("ui: route button 'clear'"));
    next.Frames();
    CHECK(next.Stored().kind == Kind::None);
}

TEST(kept_pick_a_round_trip_comes_back_whole)
{
    const Player player = Trader();
    Session session(player);
    session.Frames();
    CHECK(session.window.Click("ui: 'Round trip' box"));
    session.Frames();
    CHECK(session.window.Click("ui: route row 1"));
    session.Frames();
    const KeptPick kept = session.Stored();
    CHECK(kept.kind == Kind::RoundTrip);
    CHECK(!kept.goodBack.empty() && kept.unitsBack > 0);
    const std::string before = Said("ui: route says: Together: ");
    CHECK(session.window.Click("ui: route button 'clear'"));
    CHECK(session.window.Click("ui: 'Round trip' box"));  // as when the game starts
    session.Frames();
    CHECK(Has(Said("ui: trade routes: "), " routes ("));

    stand_ins::KeptPick() = std::make_shared<KeptPick>(kept);
    stand_ins::Logged().clear();
    stand_ins::PicksStored().clear();
    session.keeper = ui::PickKeeper();
    session.window.frame.shared->routeOwner = ui::kTabRoutes;
    session.Frames();
    CHECK(Has(Said("ui: trade routes: "), "round trips"));
    CHECK_EQ(Said("ui: route says: Together: "), before);
    CHECK(stand_ins::PicksStored().empty());
    session.window.frame.tabFrames = 0;
    session.Frames();
    CHECK(session.window.Click("ui: 'Round trip' box"));  // for the next test: the page keeps what is ticked
    CHECK(Has(Said("ui: trade routes: "), " routes ("));
}

TEST(kept_pick_a_load_goes_on_from_where_the_pilot_is)
{
    Player player = Trader();
    player.pilot.system = Mini().universe.FindSystem("Aa01");
    player.pilot.base = -1;
    player.pilot.cargo = {{Good("commodity_gold"), 11}};
    KeptPick kept;
    {
        Session first(player);
        first.Frames();
        CHECK(first.window.Click("ui: hold row 1"));
        first.Frames();
        kept = first.Stored();
        CHECK(kept.kind == Kind::Hold && kept.from.empty());
        CHECK_EQ(kept.to, std::string("Dd01_01_Base"));
        // A save further on changes nothing about what was picked.
        Player next = player;
        next.pilot.system = Mini().universe.FindSystem("Bb01");
        first.Is(next);
        first.Frames();
        CHECK_EQ(stand_ins::PicksStored().size(), size_t(1));
    }
    player.pilot.system = Mini().universe.FindSystem("Cc01");
    {
        Session next(player, kept);
        CHECK(Has(next.Frames(), "Sell 11 x "));
        CHECK_EQ(next.On().routeFromHere, Mini().universe.FindSystem("Cc01"));
        CHECK_EQ(next.On().routeWay.size(), size_t(2));
    }
    player.pilot.cargo.clear();
    Session sold(player, kept);
    sold.Frames();
    CHECK(stand_ins::LoggedLine("ui: what was picked before the game was left is let go of: there is none of it aboard any more"));
    CHECK_EQ(sold.On().routeGood, -1);
    CHECK(sold.Stored().kind == Kind::None);
}

TEST(kept_pick_waits_for_the_pilot_whose_it_is)
{
    const Player player = Trader();
    KeptPick kept = Route();
    kept.pilot = "Juni";
    kept.gatesOnly = false;
    Player other = player;
    other.pilot.name = "Juni";
    {
        Session session(player, kept);
        session.Frames();
        CHECK_EQ(session.On().routeGood, -1);
        CHECK(stand_ins::PicksStored().empty());  // the file stays as it is
        session.Is(other);
        session.Frames();
        CHECK_EQ(session.On().routeTo, Base("Bb01_01_Base"));
        CHECK(stand_ins::PicksStored().empty());
    }

    // Whoever flies now picks something: that is what is kept from then on.
    Session second(player, kept);
    second.Frames();
    CHECK(second.window.Click("ui: route row 1"));
    second.Frames();
    CHECK_EQ(second.Stored().pilot, std::string("Trent"));
    second.Is(other);
    second.Frames();
    CHECK_EQ(second.On().routeFrom, Base(second.Stored().from.c_str()));  // not that of the file they found
}

TEST(kept_pick_is_let_go_of_where_it_is_none_any_more)
{
    Player player = Trader();
    const auto letGo = [&player](const KeptPick& kept, const char* why) {
        Session session(player, kept);
        session.Frames();
        CHECK_EQ(Said("ui: what was picked before the game was left is let go of: "), std::string(why));
        CHECK_EQ(session.On().routeGood, -1);
        CHECK(session.Stored().kind == Kind::None);
        CHECK_EQ(stand_ins::PicksStored().size(), size_t(1));
    };
    KeptPick kept = Route();
    kept.pilot = "Trent";
    kept.gatesOnly = false;
    KeptPick gone = kept;
    gone.good = "commodity_of_a_mod";
    letGo(gone, "this install has no commodity_of_a_mod");
    gone = kept;
    gone.to = "Zz01_01_Base";
    letGo(gone, "this install has no Zz01_01_Base");
    gone = kept;
    gone.to = "Bb01_02_Base";  // where no ship can land
    letGo(gone, "it is no route to fly for this pilot any more");
    player.known.bases[static_cast<size_t>(Base("Bb01_01_Base"))] = 0;  // another career of the same name
    letGo(kept, "it is no route to fly for this pilot any more");
    KeptPick run = kept;
    run.kind = Kind::Run;
    run.way = "balanced";
    letGo(run, "it is no run to fly for this pilot");
}

TEST(kept_pick_a_run_is_on_the_map_again_by_its_way)
{
    const Player player = Trader();
    KeptPick kept;
    {
        Session first(player, KeptPick(), ui::DrawBlackMarket);
        first.Frames();
        CHECK(first.window.Click("ui: black market: button 'Show on map'"));
        first.window.frame.shared->showTab = -1;
        first.window.frame.tabFrames = 0;  // back on the page
        first.Frames();
        kept = first.Stored();
        CHECK(kept.kind == Kind::Run && !kept.way.empty());
        CHECK_EQ(first.On().routeOwner, static_cast<int>(ui::kTabBlackMarket));
        CHECK(first.window.Click("ui: black market: button 'Remove from map'"));
        first.Frames();
        CHECK(first.Stored().kind == Kind::None);
    }
    kept.way = "quietest";
    Session next(player, kept, ui::DrawBlackMarket);
    next.Frames();
    CHECK_EQ(next.On().routeOwner, static_cast<int>(ui::kTabBlackMarket));
    CHECK_EQ(next.On().routeGood, Good(kept.good.c_str()));
    CHECK_EQ(next.On().routeNote, std::string("the quietest way"));
    CHECK(stand_ins::PicksStored().empty());
    next.window.frame.tabFrames = 0;
    CHECK(Has(next.Frames(), "Remove from map"));  // the page is open on it, and on that way
}
