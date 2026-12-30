// The Map's button "Set waypoints": when it is there, when it is grey and what it says then, what it hands over, and what the
// page says of it afterwards. The running game's part is played by the test: it writes into Shared::waypoints what
// live/waypoints_run.h would. See page_window.h for how a page is drawn here.
#include "testing.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fldata/flhash.h"
#include "page_window.h"
#include "plugin/config.h"

namespace {

using namespace pages;
using Game = tv::live::WaypointsState;
using Wish = tv::live::GameWaypoints::Wish;
using Answer = tv::live::GameWaypoints::Answer;

const char kButton[] = "ui: map: button 'Set waypoints'";

int Base(const char* nickname) { return Mini().universe.FindBase(nickname); }

struct Map {
    explicit Map(const Player& player, float width = 1140.0f, float height = 700.0f) : window(ui::DrawMap, width, height), game(window.frame.shared->waypoints)
    {
        tv::g_cfg = tv::Config();
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        window.frame.mapPicture = width > 600.0f ? 1 : 0;  // with the game's picture the map is square, and its text beside it
        game.state = Game::Ready;
        In("Aa01");
    }
    void In(const char* system) { game.system = fl::CreateId(system); }
    ~Map() { tv::g_cfg = tv::Config(); }
    void Route(const char* from = "Aa01_01_Base", const char* to = "Cc01_01_Base")
    {
        ui::Shared& shared = *window.frame.shared;
        shared.routeGood = Mini().goods.FindGood("commodity_gold");
        shared.routeFrom = Base(from);
        shared.routeTo = Base(to);
        shared.routeOwner = ui::kTabRoutes;
    }
    std::string Draw() { return Flat(window.Draw()); }
    // What the button says while the pointer is on it.
    std::string Tip()
    {
        Draw();
        CHECK(window.PointAt(kButton));
        const std::string text = Flat(window.Draw(60));
        ImGui::GetIO().AddMousePosEvent(-1.0f, -1.0f);
        window.Draw(2);
        const size_t at = text.find("game's own navigation");
        return at == std::string::npos ? "(no tooltip) " + text : text.substr(at);
    }
    bool Press()
    {
        Draw();
        game.wish = Wish::Nothing;
        CHECK(window.Click(kButton));
        return game.wish == Wish::Set;
    }
    void Comes(Answer answer, int count = 0)
    {
        game.wish = Wish::Nothing;
        game.answer = answer;
        game.count = count;
        game.ours = answer == Answer::Set || (game.ours && answer == Answer::NotEmptied);
    }
    std::string Handed() const
    {
        std::string names;
        for (const std::string& name : game.list.names)
            names += (names.empty() ? "" : " ") + name;
        return names;
    }

    Window window;
    tv::live::GameWaypoints& game;
};

Player Trader()
{
    Player player = Now("four-systems.fl");
    player.pilot.cargo.clear();
    return player;
}

}  // namespace

TEST(page_waypoints_the_button_hands_over_the_way_that_is_drawn)
{
    const Player player = Trader();
    for (const float width : {1140.0f, 420.0f}) {
        Map map(player, width, width > 500.0f ? 700.0f : 420.0f);
        map.Route();
        map.game.dockedAt = fl::CreateId("Aa01_01_Base");
        CHECK(Has(map.Draw(), "Set waypoints"));
        CHECK(map.game.shown);
        CHECK(map.Press());
        const std::string drawn = Said("ui: map: the way is drawn by: ");
        std::printf("    %.0f wide, drawn by %s: %s\n", width, drawn.c_str(), map.Handed().c_str());
        CHECK_EQ(map.Handed(), std::string(drawn == "hole" ? "Aa01_to_Cc01_hole Cc01_01" : "Aa01_to_Bb01 Bb01_to_Cc01 Cc01_01"));
        CHECK(map.game.list.state == fl::WaypointList::State::Ready);
        CHECK_EQ(map.game.list.points.size(), map.game.list.names.size());
    }
}

// Where Black Market has chosen the jumps, it is those: here the hole, though there may be gates on the way round.
TEST(page_waypoints_a_run_goes_by_its_own_jumps)
{
    const Player player = Trader();
    Map map(player);
    map.Route();
    ui::Shared& shared = *map.window.frame.shared;
    const auto system = [](const char* name) { return Mini().universe.FindSystem(name); };
    const auto jump = [](const char* name) {
        for (size_t i = 0; i < Mini().universe.jumps.size(); ++i)
            if (Mini().universe.jumps[i].nickname == name)
                return static_cast<int>(i);
        return -1;
    };
    map.game.dockedAt = fl::CreateId("aa01_01_base");
    shared.routeWay = {system("Aa01"), system("Bb01"), system("Cc01")};
    shared.routeJumps = {jump("Aa01_to_Bb01"), jump("Bb01_to_Cc01")};
    CHECK(map.Press());
    CHECK_EQ(map.Handed(), std::string("Aa01_to_Bb01 Bb01_to_Cc01 Cc01_01"));
    shared.routeWay = {system("Aa01"), system("Cc01")};
    shared.routeJumps = {jump("Aa01_to_Cc01_hole")};
    CHECK(map.Press());
    CHECK_EQ(map.Handed(), std::string("Aa01_to_Cc01_hole Cc01_01"));
}

// The cargo has to be fetched first, unless the pilot is where it is sold or has it already.
TEST(page_waypoints_begin_where_the_cargo_is_bought)
{
    Player player = Trader();
    const auto first = [](Map& map) { return map.game.list.names.empty() ? std::string("none") : map.game.list.names[0]; };
    Map map(player);
    map.Route();
    CHECK(map.Press());
    CHECK_EQ(first(map), std::string("Aa01_docking_ring"));
    CHECK(Has(map.Tip(), "It begins at Planet Alpha (Alpha), where you buy."));
    map.game.dockedAt = fl::CreateId("Aa01_01_Base");
    CHECK(map.Press());
    CHECK(first(map) != "Aa01_docking_ring");
    CHECK(!Has(map.Tip(), "It begins at"));
    map.game.dockedAt = 0;
    fl::Situation::Load load{};
    load.good = Mini().goods.FindGood("commodity_gold");
    load.count = 3;
    player.pilot.cargo.push_back(load);
    ++map.window.frame.knownVersion;
    CHECK(map.Press());
    CHECK(first(map) != "Aa01_docking_ring");
}

// The game marks nothing but the first point, and that only in the system it is in. So it is one in the pilot's, or there is none.
TEST(page_waypoints_begin_in_the_system_the_pilot_is_in)
{
    Player player = Trader();
    Map map(player);
    map.Route();
    ui::Shared& shared = *map.window.frame.shared;
    const auto system = [](const char* name) { return Mini().universe.FindSystem(name); };
    const auto jump = [](const char* name) {
        for (size_t i = 0; i < Mini().universe.jumps.size(); ++i)
            if (Mini().universe.jumps[i].nickname == name)
                return static_cast<int>(i);
        return -1;
    };
    shared.routeWay = {system("Aa01"), system("Bb01"), system("Cc01")};
    shared.routeJumps = {jump("Aa01_to_Bb01"), jump("Bb01_to_Cc01")};
    const auto grey = [&map](const char* why) {
        const std::string tip = map.Tip();
        if (!Has(tip, why))
            std::printf("    expected '%s' in '%s'\n", why, tip.c_str());
        return Has(tip, why) && !map.Press() && map.game.list.points.empty();
    };
    map.In("Aa01");
    CHECK(map.Press());
    CHECK_EQ(map.Handed(), std::string("Aa01_docking_ring Aa01_to_Bb01 Bb01_to_Cc01 Cc01_01"));
    CHECK(!Has(map.Tip(), "where you are now"));
    map.game.list = fl::WaypointList();

    // It is aboard, as in a save made on the way.
    fl::Situation::Load load{};
    load.good = Mini().goods.FindGood("commodity_gold");
    load.count = 3;
    player.pilot.cargo.push_back(load);
    ++map.window.frame.knownVersion;
    const std::pair<const char*, const char*> kOnTheWay[] = {{"Aa01", "Aa01_to_Bb01 Bb01_to_Cc01 Cc01_01"}, {"Bb01", "Bb01_to_Cc01 Cc01_01"}, {"Cc01", "Cc01_01"}};
    for (const auto& [in, names] : kOnTheWay) {
        map.In(in);
        CHECK(map.Press());
        CHECK_EQ(map.Handed(), std::string(names));
        CHECK_EQ(Has(map.Tip(), "It begins in the system where you are now."), std::string(in) != "Aa01");
    }
    map.game.list = fl::WaypointList();
    map.In("Ee01");
    CHECK(grey("This way does not go through the system you are in"));
    // Without a pilot there is no system either, and that is what it says.
    map.game.state = Game::Nobody;
    map.game.system = 0;
    CHECK(grey("No pilot is in the game."));
}

// Who has been through every connection, and finds all of them open.
static Player Everywhere()
{
    Player player = Trader();
    player.known.jumps.assign(Mini().universe.jumps.size(), 1);
    player.pilot.closedJumps.assign(Mini().universe.jumps.size(), 0);
    return player;
}

// The cargo has yet to be fetched from another system: the list leads there first, by a way under the rules of the route's own, and
// that is on the map as well.
TEST(page_waypoints_lead_to_where_the_cargo_is_bought_first)
{
    Player player = Everywhere();
    Map map(player);
    map.Route();
    ui::Shared& shared = *map.window.frame.shared;
    const auto jump = [](const char* name) {
        for (size_t i = 0; i < Mini().universe.jumps.size(); ++i)
            if (Mini().universe.jumps[i].nickname == name)
                return i;
        CHECK(!"there is such a jump");
        return size_t{0};
    };
    const auto system = [](const char* name) { return Mini().universe.FindSystem(name); };
    shared.routeWay = {system("Aa01"), system("Bb01"), system("Cc01")};
    shared.routeJumps = {static_cast<int>(jump("Aa01_to_Bb01")), static_cast<int>(jump("Bb01_to_Cc01"))};
    const std::string way = "Aa01_docking_ring Aa01_to_Bb01 Bb01_to_Cc01 Cc01_01";
    const auto handed = [&map](const std::string& names) {
        const bool pressed = map.Press();
        if (map.Handed() != names)
            std::printf("    expected '%s', not '%s'\n", names.c_str(), map.Handed().c_str());
        const bool right = pressed && map.Handed() == names;
        map.game.list = fl::WaypointList();
        return right;
    };
    const auto grey = [&map](const char* why) {
        const std::string all = std::string("The cargo is bought in another system, and your newest save has none of it aboard. ") + why, tip = map.Tip();
        if (!Has(tip, all.c_str()))
            std::printf("    expected '%s' in '%s'\n", all.c_str(), tip.c_str());
        return Has(tip, all.c_str()) && !map.Press() && map.game.list.points.empty();
    };
    const char* const leads = "It begins where you are and leads to Planet Alpha (Alpha) first. Your newest save has none of the cargo aboard. The dashed line is the way there.";

    // Beta is on the way, but behind where it begins; Delta is not on it.
    map.In("Bb01");
    CHECK(Has(map.Tip(), leads));
    CHECK(handed("Bb01_to_Aa01 " + way));
    map.Comes(Answer::Set, 5);
    map.Draw();
    CHECK_EQ(Said("ui: map: the waypoints' note: "), std::string("5 waypoints set. They begin where you are and lead to Planet Alpha first."));
    map.In("Dd01");
    CHECK(Has(map.Tip(), leads));
    CHECK(handed("Dd01_to_Cc01_hole Cc01_to_Aa01_hole " + way));
    // In the system itself there is no way there, only the base.
    map.In("Aa01");
    CHECK(!Has(map.Tip(), "leads to"));
    CHECK(handed(way));
    map.Comes(Answer::Set, 4);
    map.Draw();
    CHECK_EQ(Said("ui: map: the waypoints' note: "), std::string("4 waypoints set"));

    // By what is open and known, and by gates alone for who takes nothing else.
    map.In("Bb01");
    player.pilot.closedJumps[jump("Bb01_to_Aa01")] = 1;
    ++map.window.frame.knownVersion;
    CHECK(handed("Bb01_to_Cc01 Cc01_to_Aa01_hole " + way));
    player.pilot.closedJumps[jump("Cc01_to_Aa01_hole")] = 1;
    ++map.window.frame.knownVersion;
    CHECK(grey("The way there leads through a connection that is closed to you."));
    player.pilot.closedJumps.assign(Mini().universe.jumps.size(), 0);
    player.known.jumps[jump("Bb01_to_Aa01")] = player.known.jumps[jump("Cc01_to_Aa01_hole")] = 0;
    ++map.window.frame.knownVersion;
    CHECK(grey("You know no way there from here."));
    player.known.jumps[jump("Bb01_to_Aa01")] = player.known.jumps[jump("Cc01_to_Aa01_hole")] = 1;
    ++map.window.frame.knownVersion;
    map.In("Dd01");
    shared.routeByGates = true;
    CHECK(grey("You know no open way there by jump gates alone."));
    shared.routeByGates = false;
    map.In("a system of another mod");
    CHECK(grey("You know no way there from here."));
    map.window.frame.known = nullptr;
    ++map.window.frame.knownVersion;
    CHECK(grey("There is no way there from here."));
}

// Dashed, and beside the route where that takes the same line.
TEST(page_waypoints_the_way_to_the_cargo_is_drawn)
{
    const Player player = Everywhere();
    for (const float width : {1140.0f, 420.0f}) {
        Map map(player, width, width > 500.0f ? 700.0f : 420.0f);
        map.Route("Aa01_01_Base", "Bb01_01_Base");
        // Corners in the colour of the route round the middle between two systems.
        const auto drawn = [&map](const char* a, const char* b) {
            map.Draw();
            float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
            CHECK(Window::PlaceOf(std::string("ui: map: '") + a + "'", &ax, &ay) && Window::PlaceOf(std::string("ui: map: '") + b + "'", &bx, &by));
            const float x = (ax + bx) * 0.5f, y = (ay + by) * 0.5f;
            return CornersOf(tv::style::Accent, x - 7.0f, y - 11.0f, x + 7.0f, y + 11.0f);
        };
        const char* const by = "ui: map: the dashed way to Planet Alpha (Alpha) is drawn by: ";
        map.In("Aa01");
        const int route = drawn("Alpha", "Beta");
        CHECK(route > 0);
        CHECK_EQ(drawn("Gamma", "Delta"), 0);
        CHECK_EQ(Said(by), std::string("(no such line)"));
        map.In("Dd01");
        const int dashed = drawn("Gamma", "Delta");
        CHECK(dashed > 0);
        CHECK_EQ(Said(by), std::string("hole, hole"));
        map.In("Bb01");
        CHECK(drawn("Alpha", "Beta") > route);
        CHECK(Has(map.Tip(), "The dashed line is the way there."));
        CHECK_EQ(drawn("Gamma", "Delta"), 0);
        CHECK_EQ(Said(by), std::string("gate"));
        std::printf("    %.0f wide, corners: the route %d, a dashed line %d\n", width, route, dashed);
        // It is the waypoints' way: without their button it is not there.
        tv::g_cfg.waypoints = false;
        ++map.window.frame.knownVersion;
        CHECK_EQ(drawn("Alpha", "Beta"), route);
    }
}

// On the way back for the next load it goes along the whole route, the other way. It keeps to one hand of the pilot there, also where
// the map's lines are drawn from one end and then from the other, and to the one with fewer names in the way.
TEST(page_waypoints_the_dashed_way_keeps_to_one_side)
{
    Player player = Everywhere();
    const auto jump = [](const char* name) {
        for (size_t i = 0; i < Mini().universe.jumps.size(); ++i)
            if (Mini().universe.jumps[i].nickname == name)
                return i;
        CHECK(!"there is such a jump");
        return size_t{0};
    };
    player.pilot.closedJumps[jump("Bb01_to_Aa01")] = 1;  // from Beta to Alpha by Gamma: one line from its beginning, one from its end
    Map map(player);
    map.Route("Aa01_01_Base", "Bb01_01_Base");
    ui::Shared& shared = *map.window.frame.shared;
    const auto system = [](const char* name) { return Mini().universe.FindSystem(name); };
    shared.routeWay = {system("Aa01"), system("Cc01"), system("Bb01")};
    shared.routeJumps = {static_cast<int>(jump("Aa01_to_Cc01_hole")), static_cast<int>(jump("Cc01_to_Bb01"))};
    map.In("Bb01");
    map.Draw();
    CHECK_EQ(Said("ui: map: the dashed way to Planet Alpha (Alpha) is drawn by: "), std::string("gate, hole"));
    // One line of the log for each: first from Beta to Gamma, which is to the right, then from there to Alpha, to the left.
    const float ways[] = {1.0f, -1.0f};
    size_t lines = 0;
    for (const std::string& line : stand_ins::Logged()) {
        char side[8] = "";
        float x = 0.0f, y = 0.0f;
        int left = -1, right = -1;
        if (std::sscanf(line.c_str(), "ui: map: dashed on the %5[a-z] of who flies there: middle %f, %f from the route's; behind names: %d on the left, %d on the right", side, &x, &y, &left, &right) != 5)
            continue;
        std::printf("    %s\n", line.c_str());
        CHECK_EQ(std::string(side), std::string(left < right ? "left" : "right"));
        CHECK(x == 0.0f && std::string(side) == (y * ways[lines % 2] > 0.0f ? "right" : "left") && std::fabs(std::fabs(y) - 9.0f) < 0.1f);
        ++lines;
    }
    CHECK_EQ(lines, size_t{2});

    // That is where it is drawn.
    float bx = 0.0f, by = 0.0f, cx = 0.0f, cy = 0.0f;
    CHECK(Window::PlaceOf("ui: map: 'Beta'", &bx, &by) && Window::PlaceOf("ui: map: 'Gamma'", &cx, &cy) && bx < cx && by == cy);
    const float x = (bx + cx) * 0.5f;
    const int above = CornersOf(tv::style::Accent, x - 7.0f, by - 11.5f, x + 7.0f, by - 7.5f), below = CornersOf(tv::style::Accent, x - 7.0f, by + 7.5f, x + 7.0f, by + 11.5f);
    std::printf("    corners above the line %d, below it %d\n", above, below);
    CHECK((above > 0) != (below > 0));
}

TEST(page_waypoints_the_button_is_grey_and_says_why)
{
    const Player player = Trader();
    Map map(player);
    const auto grey = [&map](const char* why) {
        const std::string tip = map.Tip();
        const bool says = Has(tip, why);
        if (!says)
            std::printf("    expected '%s' in '%s'\n", why, tip.c_str());
        return says && !map.Press() && map.game.list.points.empty();
    };
    CHECK(grey("Nothing is on the map yet."));
    CHECK(!map.game.shown);  // so the game is not asked anything
    map.Route();
    CHECK(!Has(map.Tip(), "Nothing is on the map"));
    for (const auto& [state, why] : {std::pair<Game, const char*>{Game::Mission, "Not during a mission"}, {Game::OtherPlayers, "Only in a single-player game."}, {Game::Nobody, "No pilot is in the game."},
                                     {Game::NotOffered, "This version of the game does not offer it."}, {Game::Off, "off until the game is started again"}}) {
        map.game.state = state;
        CHECK(grey(why));
        CHECK(map.game.shown);  // it is still asked: that can change
    }
    map.game.state = Game::Ready;
    map.window.frame.storyPath = true;
    CHECK(grey("The story is showing you the way to the next meeting"));
    map.window.frame.storyPath = false;
    map.window.frame.patrols = nullptr;
    CHECK(grey("still being read"));
    fl::PatrolMap places = MiniPatrols();
    places.baseAt[static_cast<size_t>(Base("Cc01_01_Base"))] = -1;
    map.window.frame.patrols = &places;
    CHECK(grey("do not say where every gate and base on this way is"));
    map.window.frame.patrols = &MiniPatrols();
    CHECK(map.Press());
}

TEST(page_waypoints_what_came_of_it_stands_there_until_something_else_is_drawn)
{
    const Player player = Trader();
    for (const float width : {1140.0f, 560.0f}) {
        Map map(player, width, width > 600.0f ? 700.0f : 300.0f);
        map.Route();
        map.Draw();
        map.Comes(Answer::Set, 4);
        // Beside the map the page's text is drawn letter by letter, and only the log has its words.
        const auto says = [&map, width](const char* what) {
            const std::string text = map.Draw();
            return Has(Said("ui: map: the waypoints' note: "), what) && (width > 600.0f || Has(text, what));
        };
        CHECK(says("4 waypoints set"));
        map.Comes(Answer::Set, 1);
        CHECK(says("1 waypoint set"));
        // Clear takes them out, and says so on the empty map.
        CHECK(map.window.Click("ui: map: button 'Clear'"));
        CHECK(map.game.wish == Wish::Empty);
        CHECK_EQ(map.window.frame.shared->routeGood, -1);
        map.Comes(Answer::Emptied);
        CHECK(says("The game's waypoints were taken out as well."));
        map.Route();
        map.Draw();
        // What is not this page's own is left alone.
        CHECK(map.window.Click("ui: map: button 'Clear'"));
        CHECK(map.game.wish == Wish::Nothing);
        map.Route();
        map.game.state = Game::Mission;
        map.Comes(Answer::NotSet);
        CHECK(says("No waypoints were set. Not during a mission"));
    }
}

TEST(page_waypoints_off_there_is_no_button_and_nothing_is_asked)
{
    const Player player = Trader();
    for (const float width : {1140.0f, 420.0f}) {
        Map map(player, width, width > 500.0f ? 700.0f : 420.0f);
        tv::g_cfg.waypoints = false;
        CHECK(!Has(map.Draw(), "waypoints"));
        map.Route();
        const std::string text = map.Draw();
        CHECK(Has(text, "Clear") && !Has(text, "waypoints"));
        CHECK(!map.game.shown);
        CHECK(map.window.Click("ui: map: button 'Clear'"));
        CHECK(map.game.wish == Wish::Nothing);
    }
}

// --- the two other buttons that take a way off the map ----------------------------------------------------

namespace {

const char kGoToo[] = "The waypoints set in the game from the Map are taken out as well, with any you have added since.";
const char kTakenOut[] = "The game's waypoints were taken out as well.";
const char kRunOn[] = "ui: black market: button 'Show on map'", kRunOff[] = "ui: black market: button 'Remove from map'";
const char kStripClear[] = "ui: route button 'clear'";

void (*g_shown)(const ui::Frame&) = nullptr;
// As the window does before each frame of any page.
void Shown(const ui::Frame& frame)
{
    ui::KeepRunOnMapCurrent(frame);
    ui::KeepPickedRouteCurrent(frame);
    g_shown(frame);
}

// Trade Routes, Black Market and the Map in one window, for a pilot who can fly routes and runs.
struct Three {
    explicit Three(float width = 1140.0f, float height = 700.0f) : player(Now("log-last.fl")), window(Shown, width, height), game(window.frame.shared->waypoints)
    {
        tv::g_cfg = tv::Config();
        for (const fl::Faction& faction : Mini().factions.factions)
            player.pilot.standing[faction.nickname] = 0.1;
        player.pilot.money = 100000.0;
        g_shown = ui::DrawTradeRoutes;
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = &MiniPatrols();
        game.state = Game::Ready;
        window.Draw();
        ui::ClearTheMap(window.frame);  // the pages keep what another test has picked
        window.Draw();
    }
    ~Three() { tv::g_cfg = tv::Config(); }
    std::string Show(void (*page)(const ui::Frame&))
    {
        g_shown = page;
        window.frame.tabFrames = 0;
        window.frame.shared->showTab = -1;  // the window has brought it up
        if (page == ui::DrawMap)  // it says where its buttons are when it lays itself out anew
            ImGui::GetIO().DisplaySize.x += (wider = !wider) ? 1.0f : -1.0f;
        return Flat(window.Draw());
    }
    bool Route()
    {
        Show(ui::DrawTradeRoutes);
        return window.Click("ui: route row 1") && window.frame.shared->routeOwner == ui::kTabRoutes;
    }
    bool Run()
    {
        Show(ui::DrawBlackMarket);
        return window.Click("ui: black market: row 'Planet Alpha > Gamma Outpost'") && window.Click(kRunOn) && window.frame.shared->routeOwner == ui::kTabBlackMarket;
    }
    // The way on the map into the game, which takes it.
    bool SetThem()
    {
        const fl::Universe& universe = Mini().universe;  // the pilot is where it begins
        game.system = fl::CreateId(universe.systems[static_cast<size_t>(universe.bases[static_cast<size_t>(window.frame.shared->routeFrom)].system)].nickname);
        Show(ui::DrawMap);
        const bool pressed = window.Click(kButton) && game.wish == Wish::Set;
        Comes(Answer::Set);
        game.ours = true;
        return pressed && Has(Flat(window.Draw()) + Said("ui: map: the waypoints' note: "), "3 waypoints set");
    }
    void Comes(Answer answer)
    {
        game.wish = Wish::Nothing;
        game.answer = answer;
        game.count = 3;
        game.ours = false;
    }
    std::string Tip(const char* button)
    {
        CHECK(window.PointAt(button));
        const std::string text = Flat(window.Draw(60));
        ImGui::GetIO().AddMousePosEvent(-1.0f, -1.0f);
        window.Draw(2);
        return text;
    }

    Player player;
    Window window;
    tv::live::GameWaypoints& game;
    bool wider = false;
};

}  // namespace

// Clear in Trade Routes, and "Remove from map" in Black Market: the waypoints of what they take away go with it, and the page
// they are on says so, until it is left or there is something on the map again.
TEST(page_waypoints_go_with_the_route_or_the_run_they_were_set_for)
{
    for (const float width : {1140.0f, 560.0f})
        for (const bool run : {false, true}) {
            Three pages(width);
            const auto page = run ? ui::DrawBlackMarket : ui::DrawTradeRoutes;
            const char* const button = run ? kRunOff : kStripClear;
            CHECK(run ? pages.Run() : pages.Route());
            pages.Show(page);
            CHECK(!Has(pages.Tip(button), kGoToo));  // none have been set
            CHECK(pages.SetThem());
            CHECK(!Has(pages.Show(page), "waypoints"));  // what the Map says of it stays there
            CHECK(Has(pages.Tip(button), kGoToo));

            CHECK(pages.window.Click(button));
            CHECK(pages.game.wish == Wish::Empty);
            CHECK_EQ(pages.window.frame.shared->routeGood, -1);
            pages.Comes(Answer::Emptied);
            const std::string says = Flat(pages.window.Draw());
            CHECK(Has(says, kTakenOut) || (width < 600.0f && Has(says, "waypoints")));  // cut where there is no room
            CHECK_EQ(Said(run ? "ui: black market: the waypoints' note: " : "ui: routes: the waypoints' note: "), std::string(kTakenOut));
            CHECK(!Has(pages.Show(page), "waypoints"));  // it is over once the page has been left

            CHECK(run ? pages.Run() : pages.Route());
            CHECK(pages.SetThem());
            pages.Show(page);
            CHECK(pages.window.Click(button));
            pages.Comes(Answer::NotEmptied);
            CHECK(Has(Flat(pages.window.Draw()), "waypoints could not be") || width < 600.0f);
            CHECK(run ? pages.window.Click(kRunOn) : pages.window.Click("ui: route row 1"));
            pages.window.frame.shared->showTab = -1;
            CHECK(!Has(Flat(pages.window.Draw()), "waypoints"));  // something is on the map again
        }
}

// What is not theirs they leave: waypoints that were set for what the other page has on the map, and those the game has lost.
TEST(page_waypoints_of_another_route_are_left_alone)
{
    Three pages;
    CHECK(pages.Route() && pages.Run() && pages.SetThem());  // for the run; the route is still picked
    pages.Show(ui::DrawTradeRoutes);
    CHECK(!Has(pages.Tip(kStripClear), kGoToo));
    CHECK(pages.window.Click(kStripClear));
    CHECK(pages.game.wish == Wish::Nothing && pages.game.ours);
    CHECK_EQ(pages.window.frame.shared->routeOwner, static_cast<int>(ui::kTabBlackMarket));

    ui::ClearTheMap(pages.window.frame);
    CHECK(pages.Route() && pages.SetThem() && pages.Run());  // for the route; the run is drawn over it
    pages.Show(ui::DrawBlackMarket);
    CHECK(!Has(pages.Tip(kRunOff), kGoToo));
    CHECK(pages.window.Click(kRunOff));
    CHECK(pages.game.wish == Wish::Nothing && pages.game.ours);
    pages.Show(ui::DrawTradeRoutes);  // which has it picked still, and takes them out though the map is empty
    CHECK(Has(pages.Tip(kStripClear), kGoToo));
    CHECK(pages.window.Click(kStripClear));
    CHECK(pages.game.wish == Wish::Empty);

    // The Map's own Clear takes them out whatever they were set for.
    pages.Comes(Answer::Emptied);
    CHECK(pages.Route() && pages.SetThem() && pages.Run());
    pages.Show(ui::DrawMap);
    CHECK(Has(pages.Tip("ui: map: button 'Clear'"), kGoToo));
    CHECK(pages.window.Click("ui: map: button 'Clear'"));
    CHECK(pages.game.wish == Wish::Empty);

    pages.Comes(Answer::Emptied);
    CHECK(pages.Route() && pages.SetThem());
    pages.game.ours = false;  // another game was loaded
    pages.Show(ui::DrawTradeRoutes);
    CHECK(!Has(pages.Tip(kStripClear), kGoToo));
    CHECK(pages.window.Click(kStripClear));
    CHECK(pages.game.wish == Wish::Nothing);
}
