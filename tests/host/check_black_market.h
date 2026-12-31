// Checks of the Black Market tab. Part of host.cpp, which calls CheckBlackMarket once, right after
// CheckReputation: see the top of check_reputation.h for where the pilot is then. It may leave any tab up.
//
// What there is to show with the hand-made install: gold, which the Navy and the Police scan for and the
// Bandits and Anglers are after. Planet Alpha sells it; Beta Station, Gamma Outpost and Delta Base buy it (so
// do three bases no ship can land at: see check_landing.h). Patrols fly at the gate from Alpha to Beta (Navy, Police), at
// the gate from Beta to Gamma (Anglers), and between the hole from Alpha and Gamma Outpost (Bandits).
//
// With the made-up saves read last the pilot is docked at Planet Alpha, whose owners are hostile: the
// gold can be had there now. With show = all they are at Beta Station, and it cannot.
#pragma once

// Clicks a control of the page and gives it time to be laid out again and to say where things are.
bool ClickMarket(const std::string& what)
{
    const bool clicked = ClickLogged(("ui: black market: " + what).c_str());
    RenderFrames(6);
    return clicked;
}

// The newest line of the log that has this in it.
std::string LogLineWith(const char* what)
{
    const std::string text = ReadLog();
    const size_t at = text.rfind(what);
    if (at == std::string::npos)
        return std::string();
    const size_t start = text.rfind("ui: ", at);
    return start == std::string::npos ? std::string() : text.substr(start, text.find('\r', at) - start);
}

// The page as it is after a save game that leaves nothing to pick, and why it says that is.
void CheckNoRun(const Run& run, const wchar_t* save, const char* says, const wchar_t* picture)
{
    const size_t before = LogEnd();
    Check(GameSaves(run, MadeUpSave(run, save)), "black market: the test wrote another save game, and it was read");
    Check(LogHasSince(before, says), "black market: with nothing to fly, the page says why (%s)", LogLastWord("ui: black market: list says: ", '\r').c_str());
    SaveView(picture);
}

// The list on the left: the good, the runs with it, the one that brings the most for each jump first, and the
// lessons under them. The way to where a run starts counts: at its start the short run comes first, from Beta
// Station, a jump away from there, the long one. In a run's row the profit is green and "watched" amber, as in the
// table beside it.
void CheckTheList(size_t since, bool inside)
{
    float x[4] = {}, y[4] = {};
    const char* const oneJump = "row 'Planet Alpha > Beta Station'";
    const char* const twoJumps = "row 'Planet Alpha > Gamma Outpost'";
    const char* const rows[] = {"row 'Gold'", inside ? oneJump : twoJumps, inside ? twoJumps : oneJump, "row 'How smuggling works'"};
    bool there = true;
    for (int i = 0; i < 4; ++i) {
        const std::string place = "ui: black market: " + std::string(rows[i]) + " centre at ";
        there = there && LogHasSince(since, place.c_str()) && LogLastPoint(place.c_str(), &x[i], &y[i]) && (i == 0 || y[i] > y[i - 1]);
    }
    Check(there, "black market: the list has the good, then its runs with the better one first, then how it works (at %.0f, %.0f, %.0f and %.0f)", y[0], y[1], y[2], y[3]);
    const std::string way = LogLastWord("ui: black market: way Balanced: ", '\r');
    Image shot;
    Capture(&shot);
    // The lower half of the row, under the bases' names; and for amber right of the good's picture, which is gold.
    const float u = g_height > 1200 ? 2.0f : 1.0f, high = 18.0f * u;
    const int green = PixelsOf(shot, x[1], y[1] + high * 0.5f, 280.0f * u, high, kGoodGreen);
    const int amber = PixelsOf(shot, x[1] + 20.0f * u, y[1] + high * 0.5f, 220.0f * u, high, kWarningAmber);
    Check(there && way.find(", watched, ") != std::string::npos && green >= 5 && amber >= 5,
          "black market: a watched run's profit is green there and \"watched\" amber (%d and %d pixels; the table: %s)", green, amber, way.c_str());
}

// The runs of the list that have been in sight, each with all of its row (the page tells of no other), by what a click
// on them is called: "row 'Planet Alpha > Beta Station'".
std::vector<std::string> RunsInSight()
{
    std::vector<std::string> rows;
    const std::string log = ReadLog(), marker = "ui: black market: row '";
    for (size_t at = log.find(marker); at != std::string::npos; at = log.find(marker, at + 1)) {
        const std::string line = log.substr(at + strlen("ui: black market: "), log.find("' centre at ", at) - at - strlen("ui: black market: ") + 1);
        if (line.find(" > ") != std::string::npos && line.find('\r') == std::string::npos && std::find(rows.begin(), rows.end(), line) == rows.end())
            rows.push_back(line);
    }
    return rows;
}

// A way that can cost the ship is marked in the table for all to see, in amber, and the words above it say how much
// that is: of each of the three both or neither. A run none of whose ways is any better is marked in the list as well.
// In the hand-made install a cloud lies round Gamma Outpost, so that is so of every way there and of none to Beta Station.
void CheckTheWear(const Run& run)
{
    const float u = g_height > 1200 ? 2.0f : 1.0f;
    int runs = 0, marked = 0, amber = 0, rows = 0, amberRows = 0;
    std::string wrong, wrongRows;
    for (const std::string& row : RunsInSight()) {
        if (!ClickMarket(row))
            continue;
        ++runs;
        const std::string page = LogSince("ui: black market: shows ");
        if (page.find("ui: black market: shows run " + row.substr(strlen("row "))) != 0) {  // or the page of another would be judged by
            wrongRows += (wrongRows.empty() ? "" : "; ") + row + " (a click on it brought up something else)";
            continue;
        }
        const size_t at = page.find("ui: black market: run says: "), end = page.find("ui: black market: run starts: ");
        const std::string words = at == std::string::npos ? std::string() : page.substr(at, end - at);
        const bool warned = words.find("takes a lot off the ship on ") != std::string::npos, every = words.find("the ship on every way (") != std::string::npos;
        MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));  // or the row's tooltip lies over them
        RenderFrames(20);
        Image shot;
        Capture(&shot);
        const int before = marked;
        int ways = 0, here = 0;
        for (const char* const way : {"Shortest", "Balanced", "Quietest"}) {
            std::string name = way;
            name[0] = static_cast<char>(name[0] - 'A' + 'a');
            const std::string place = std::string("ui: black market: mark of way ") + way + " centre at ";
            float x = 0, y = 0;
            const bool there = page.find(place) != std::string::npos && LogLastPoint(place.c_str(), &x, &y);
            if (there != (every || (warned && words.find("the " + name + " way (") != std::string::npos)))
                wrong += (wrong.empty() ? "" : "; ") + row + ", " + way;
            ways += page.find(std::string("ui: black market: way ") + way + ": ") != std::string::npos;
            here += there;
            amber += there && PixelsOf(shot, x, y, 30.0f * u, 14.0f * u, kWarningAmber) >= 5;
        }
        marked += here;
        float x = 0, y = 0;
        const bool rowMarked = LogLastPoint(("ui: black market: damage mark of " + row + " centre at ").c_str(), &x, &y);
        if (rowMarked != (ways > 0 && here == ways))
            wrongRows += (wrongRows.empty() ? "" : "; ") + row;
        rows += rowMarked;
        amberRows += rowMarked && PixelsOf(shot, x, y, 30.0f * u, 14.0f * u, kWarningAmber) >= 5;
        if (before == 0 && marked > 0)
            SaveView(L"2p-black-market-damage.png");
    }
    if (marked == 0 && rows == 0 && wrong.empty() && !run.miniData) {  // nothing was shown by that
        Say("note  no way of the %d runs in sight takes a lot off the ship", runs);
        return;
    }
    Check(runs > 0 && wrong.empty() && amber == marked && (!run.miniData || marked == 3),
          "black market: the ways that take a lot off the ship are marked, and no other (%d runs, %d ways marked, %d of them in amber%s%s)", runs, marked, amber, wrong.empty() ? "" : "; not so: ",
          wrong.c_str());
    Check(wrongRows.empty() && amberRows == rows && (!run.miniData || rows == 1),
          "black market: so are the runs that have no other way, in the list (%d of %d, %d of them in amber%s%s)", rows, runs, amberRows, wrongRows.empty() ? "" : "; not so: ", wrongRows.c_str());
}

// The parts of the run on show, each with a picture of it.
void CheckTheParts(const Run& run, const std::wstring& name)
{
    size_t before = LogEnd();
    Check(ClickMarket("part 'Whom to square'") && LogHasSince(before, "ui: black market: square says: A bribe never stops the law's scans."),
          "black market: 'whom to square' begins with what a bribe does not do");
    SaveView((name + L"-square.png").c_str());
    before = LogEnd();
    Check(ClickMarket("part 'Fences and talk'") && LogHasSince(before, "ui: black market: fences and talk: "), "black market: who buys it and who talks about it is a part of its own");
    if (run.miniData)
        Check(LogHasSince(before, "fences and talk: 0 fences; 1 rumours, 0 told now"), "black market: nobody outside the law buys gold, and the one rumour that names it is for friends of the Navy");
    SaveView((name + L"-talk.png").c_str());
    Check(ClickMarket("part 'The way'"), "black market: back to the way");
}

// By what the way chosen leaves each system, as the page tells it (the part 'The way' was up): "gate, hole".
std::string JumpsOfTheWay()
{
    const std::string log = ReadLog(), marker = "ui: black market: way says: ";
    std::string jumps;
    size_t at = log.rfind("ui: black market: way chosen: ");
    for (at = log.find(marker, at); at != std::string::npos; at = log.find(marker, at + 1)) {
        const std::string line = log.substr(at, log.find('\r', at) - at);
        if (line.find(", and turn there.") != std::string::npos)
            continue;  // a detour inside the system: as far as that gate or hole, not through it
        const bool gate = line.find(" to the jump gate to ") != std::string::npos, hole = line.find(" to the jump hole to ") != std::string::npos;
        if (gate || hole)
            jumps += std::string(jumps.empty() ? "" : ", ") + (gate ? "gate" : "hole");
    }
    return jumps;
}

// The run on show, put on the Map by the page's button. `gone`: what the Map says of its way there.
void CheckTheButtonToTheMap(const char* gone)
{
    const std::string said = JumpsOfTheWay();
    size_t before = LogEnd();
    const std::string log = ReadLog();
    const size_t takes = log.rfind("ui: black market: button 'Remove from map' centre at "), puts = log.rfind("ui: black market: button 'Show on map' centre at ");
    if (takes != std::string::npos && (puts == std::string::npos || puts < takes)) {
        // The Map draws that very way already: the same button takes it off, and then puts it there again.
        Check(ClickMarket("button 'Remove from map'") && LogHasSince(before, "ui: black market: taken off the map") && LogHasSince(before, "ui: black market: button 'Show on map' centre at "),
              "black market: while the Map draws the run, the button takes it off");
        before = LogEnd();
    }
    Check(ClickMarket("button 'Show on map'") && LogHasSince(before, "ui: showing tab 'Map'") && LogHasSince(before, "ui: black market: on the map: '"),
          "black market: a button puts the run on the Map (%s)", LogLastLine("ui: black market: on the map: ").c_str());
    RenderFrames(4);
    const std::string there = RouteOnTheMap();
    Check(gone != nullptr ? there == gone : there.find(" way: ") != std::string::npos, "black market: the Map draws it, and says which of its ways that is (%s)", there.c_str());
    // Whose way that is shows: a run is not flown like a route of Trade Routes.
    const std::string onTheMap = LogSince("ui: map: route: ");
    const MapSquare square = LastMapSquare();
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    // The words stand right of the good's name, whose letters have edges of nearly that colour. The name begins
    // at the column's left end, a little right of the map: so it ends before `after`.
    float x = 0, y = 0;
    const bool named = LogLastPoint(("ui: map: link '" + there.substr(0, there.find(',')) + "' centre at ").c_str(), &x, &y);
    const float right = static_cast<float>(InsideTheWindow().right), after = 2.0f * x - square.right;
    const int warned = named ? PixelsOf(shot, (after + right) * 0.5f, y, right - after, g_height > 1200 ? 40.0f : 18.0f, kWarningAmber) : 0;
    Check(onTheMap.find("ui: map: it is said to be a smuggling run\r") != std::string::npos && square.there && warned >= 5,
          "black market: the Map says beside it that this is a smuggling run, in the colour of a warning (%d pixels)", warned);
    // Between many systems there is a gate and, not where it is, a hole: the line drawn is that of the one to take.
    const std::string drawn = LogLastLine("ui: map: the way is drawn by: ");
    Check(!said.empty() && drawn == said, "black market: by the gates and holes the page names (%s; the page: %s)", drawn.c_str(), said.c_str());
}

// A way through many systems, or a window the player has made low, makes the run's page longer than there is room. The button is
// under it, not on it. Here the window is made low, so that this is so for every run and on every screen, and then put back.
void CheckTheButtonStaysInSight()
{
    const char* const place = "ui: black market: button 'Show on map' centre at ";
    const RECT inside = InsideTheWindow();
    const float cornerX = static_cast<float>(inside.right) - 1.0f, cornerY = static_cast<float>(inside.bottom) - 1.0f;
    const float low = static_cast<float>(inside.top) + 400.0f * std::max(1.0f, static_cast<float>(g_height) / 1080.0f);
    float x = 0, y = 0;
    // The page writes down where things are when it has come up, and not while the window is dragged.
    const auto comesUpAnew = [&] {
        const size_t before = LogEnd();
        const bool came = ClickLogged("ui: tab 'Log'") && ClickLogged("ui: tab 'Black Market'");
        RenderFrames(6);
        return came && LogHasSince(before, place) && LogLastPoint(place, &x, &y);
    };
    Drag(cornerX, cornerY, cornerX, low);
    const bool atTheFoot = comesUpAnew() && y > low - 40.0f * static_cast<float>(inside.bottom - inside.top) / 652.0f && y < low;
    int moved = 0, button = 0;
    if (atTheFoot) {
        // Over the page, well above the button. It may have been scrolled already: first to its beginning, then to its end.
        MovePointerTo(x + 100.0f, y - 100.0f);
        const auto wheel = [](int notches) {
            g_script.dz = 120 * notches;
            RenderFrame();
            g_script.dz = 0;
            RenderFrames(4);
        };
        Image top, end;
        wheel(40);
        Capture(&top);
        wheel(-40);
        Capture(&end);
        moved = CountDifferent(top, end, static_cast<int>(x - 40.0f), static_cast<int>(y - 260.0f), static_cast<int>(x + 200.0f), static_cast<int>(y - 30.0f), 40);
        button = CountDifferent(top, end, static_cast<int>(x - 30.0f), static_cast<int>(y - 6.0f), static_cast<int>(x + 30.0f), static_cast<int>(y + 6.0f), 40);
    }
    Check(atTheFoot && button == 0 && moved > 200, "black market: in a low window, with the run's page scrolled to its end, the button is at the foot as before (%.0f, %.0f; %d pixels of the page changed, %d of the button)",
          x, y, moved, button);
    SaveView(L"2p-black-market-run-end.png");
    Drag(cornerX, low, cornerX, cornerY);
    const bool asBefore = comesUpAnew() && y > low;
    Check(asBefore, "black market: the window is as high as before, and the button at its foot again (%.0f, %.0f)", x, y);
}

// On the real install most ways past the patrols take a hole that lies beside a gate, where the gate is what
// the Map would draw if nobody told it. The first run in sight with such a hole is put there too. What a
// pilot with a save game knows need not have one; with everything shown there are many.
void CheckAHoleBesideAGate(const Run& run)
{
    BringUp("Black Market");
    const std::vector<std::string> rows = RunsInSight();
    int looked = 0;
    for (const std::string& row : rows)
        for (const char* const way : {"way Quietest", "way Shortest"}) {
            if (looked >= 24 || !ClickMarket(row) || !ClickMarket(way))
                continue;
            ++looked;
            if (JumpsOfTheWay().find("hole") == std::string::npos)
                continue;
            CheckTheButtonToTheMap(nullptr);
            const int beside = LogLastNumber("ui: map: holes on the way beside a gate: ");
            SaveView(L"2q-map-with-a-run-by-a-hole.png");
            BringUp("Black Market");
            if (beside > 0) {
                Check(true, "black market: a hole beside a gate is drawn as the hole (%s; %s)", row.c_str(), LogLastLine("ui: map: the way is drawn by: ").c_str());
                return;
            }
        }
    Check(looked > 0 && !run.everything, "black market: ways were looked at for a hole beside a gate%s (%d of them)", run.everything ? ", and with everything shown some way takes one" : "", looked);
    if (!run.everything)
        Say("note  no run in sight takes a hole beside a gate (%d ways looked at)", looked);
}

// Whose route the Map draws: that of Trade Routes, or a run from here. Each stays what it is through a
// newer save game and gives way to the other only when the player asks for that. Starts with the pilot
// of log-last.fl and the run from Planet Alpha to Beta Station on show, by its quietest way; ends the same.
void CheckWhoseRouteItIs(const Run& run)
{
    const char* const beta = "Gold, Planet Alpha (Alpha) to Beta Station (Beta), 1 jump, the ";
    // A route picked in Trade Routes comes first; the run takes its place.
    ClickRoutes("ui: tab 'Trade Routes'");
    ClickRoutes("ui: 'Look anywhere' button");
    Check(ClickRoutes("ui: route row 1"), "whose route: one is picked in Trade Routes");
    Check(ClickRoutes("ui: tab 'Map'"), "whose route: the Map comes up");
    std::string trade = RouteOnTheMap();
    Check(!trade.empty() && trade.find(" way: ") == std::string::npos && LogSince("ui: map: route: ").find("smuggling run") == std::string::npos,
          "whose route: the Map draws that one, and does not call it a smuggling run (%s)", trade.c_str());
    BringUp("Black Market");
    CheckTheButtonToTheMap((std::string(beta) + "quietest way: Alpha > Beta").c_str());
    SaveView(L"2q-map-with-a-run.png");
    std::string kept = KeptInTheFile("run");
    Check(kept == "run", "whose route: that is what is picked again at the next start of the game (%s)", kept.c_str());

    // The game saves, in another system, with the Map up: both tabs look again at what is theirs.
    size_t before = LogEnd();
    Check(GameSaves(run, run.saveFrom) && LogHasSince(before, "ui: route kept: ") && LogHasSince(before, "ui: black market: on the map: ") &&
              RouteOnTheMap() == std::string(beta) + "quietest way: Alpha > Beta",
          "whose route: after a newer save the Map still draws the run, not the route Trade Routes has kept (%s)", RouteOnTheMap().c_str());
    // Another way chosen for it.
    Check(BringUp("Black Market") && ClickMarket("way Shortest") && ClickRoutes("ui: tab 'Map'") && RouteOnTheMap() == std::string(beta) + "shortest way: Alpha > Beta",
          "whose route: when another way is chosen for the run the Map draws that (%s)", RouteOnTheMap().c_str());
    // Looking at another run leaves the one that was put there.
    Check(BringUp("Black Market") && ClickMarket("row 'Planet Alpha > Gamma Outpost'") && ClickRoutes("ui: tab 'Map'") && RouteOnTheMap() == std::string(beta) + "shortest way: Alpha > Beta",
          "whose route: looking at another run changes nothing there (%s)", RouteOnTheMap().c_str());

    // Trade Routes takes the Map back when it is asked to, and the run stays away from it then.
    Check(ClickRoutes("ui: tab 'Trade Routes'") && ClickRoutes("ui: route button 'map'") && RouteOnTheMap() == trade, "whose route: Trade Routes' own button brings its route back (%s)",
          RouteOnTheMap().c_str());
    before = LogEnd();
    Check(GameSaves(run, MadeUpSave(run, L"log-last.fl")) && !LogHasSince(before, "ui: black market: on the map: ") && RouteOnTheMap() == trade,
          "whose route: after a newer save the Map still draws that (%s)", RouteOnTheMap().c_str());
    // The Map's own button empties it, and lets go of the route in Trade Routes too. Picked again, one is there again.
    before = LogEnd();
    const bool cleared = ClickLogged("ui: map: button 'Clear'");
    RenderFrames(4);
    Check(cleared && LogHasSince(before, "ui: route dropped") && LogHasSince(before, "ui: map: no route picked") && RouteOnTheMap().empty(), "whose route: the Map's own button empties it (%s)",
          RouteOnTheMap().c_str());
    SaveView(L"2q-map-cleared.png");
    kept = KeptInTheFile("");
    Check(kept.empty(), "whose route: and nothing is picked at the next start of the game (%s)", kept.c_str());
    const bool picked = ClickRoutes("ui: tab 'Trade Routes'") && ClickRoutes("ui: route row 1") && ClickRoutes("ui: route button 'map'");
    trade = RouteOnTheMap();
    Check(picked && !trade.empty(), "whose route: and a route picked after that is there again (%s)", trade.c_str());

    // A run to Gamma Outpost, and then a save by somebody who has never been there: the run is let go of. The
    // route from Trade Routes is still a route if that pilot knows both its ends.
    BringUp("Black Market");
    ClickMarket("row 'Planet Alpha > Gamma Outpost'");
    CheckTheButtonToTheMap("Gold, Planet Alpha (Alpha) to Gamma Outpost (Gamma), 2 jumps, the balanced way: Alpha > Beta > Gamma");  // the one it is judged by
    SaveView(L"2q-map-with-a-longer-run.png");
    before = LogEnd();
    Check(GameSaves(run, MadeUpSave(run, L"two-systems.fl")) && LogHasSince(before, "ui: black market: the run on the map is let go of") &&
              RouteOnTheMap() == (LogHasSince(before, "ui: route dropped") ? std::string() : trade),
          "whose route: a save that has never been to one of its bases lets go of it (%s)", RouteOnTheMap().c_str());
    Check(GameSaves(run, MadeUpSave(run, L"log-last.fl")), "whose route: the save from before is back");
    Check(BringUp("Black Market") && ClickMarket("row 'Planet Alpha > Beta Station'") && ClickMarket("way Quietest"), "whose route: and so is the run");
}

void CheckBlackMarket(const Run& run)
{
    if (run.miniData)
        Check(LogHas("data: patrols: 3 stretches flown by patrols that scan, in 3 systems, read in "), "black market: the patrols of the install were found");
    else
        Check(LogLastNumber("data: patrols: ") > 100, "black market: the install's patrols were found (%d stretches of patrol paths)",
              LogLastNumber("data: patrols: "));

    // --- as it comes up ---------------------------------------------------------------------------------
    const bool inside = run.miniData && !run.saveFrom.empty();  // docked where the gold is sold
    const size_t brought = LogEnd();
    Check(ClickLogged("ui: tab 'Black Market'") && WaitForLog("ui: showing tab 'Black Market'", 10), "tabs: a click brings up Black Market");
    RenderFrames(6);
    const std::string list = LogLineWith(" runs open, ");
    int goods = 0, open = 0, closed = 0;
    Check(sscanf(list.c_str(), "ui: black market: %d goods, %d runs open, %d runs closed", &goods, &open, &closed) == 3,
          "black market: the goods and the runs were worked out (%s)", list.c_str());
    if (inside)
        Check(goods == 1 && open == 3 && closed == 0 && list.find("hold 35, 25,800 credits, from 'Alpha'") != std::string::npos,
              "black market: one good and three runs, for this pilot's hold and credits, from where they are");
    else if (run.miniData)
        Check(goods == 1 && open == 0 && closed == 3 && LogSince(list.c_str()).find("ui: black market: list says: None: every run you know of needs a base that turns you away.\r") != std::string::npos,
              "black market: from Beta Station all runs need hostile Planet Alpha, and the page says so");
    else
        Check(goods > 0, "black market: there is contraband in this install (%d goods, %d runs, %d that need a base that turns the pilot away)", goods, open, closed);
    SaveView(L"2p-black-market.png");

    // --- a run --------------------------------------------------------------------------------------------
    const std::string first = LogLastWord("ui: black market: shows ", '\r');
    Check(first.find(open + closed > 0 ? "run '" : goods > 0 ? "good '" : "how smuggling works") == 0, "black market: it opens on the best run there is, or on what there is instead (%s)",
          first.c_str());
    if (run.miniData) {
        CheckTheList(brought, inside);
        CheckTheWear(run);
    }
    if (run.miniData) {
        size_t before = LogEnd();
        Check(ClickMarket("row 'Planet Alpha > Beta Station'") || first.find("Beta Station") != std::string::npos, "black market: a run can be picked");
        const std::string page = LogSince("ui: black market: shows ");  // the newest page: it may have been up already
        Check(page.find("ui: black market: shows run 'Planet Alpha > Beta Station' with 'Gold'") == 0, "black market: and its page is shown");
        Check(page.find("ui: black market: run says: A load of 35 costs 1,750. If it gets through, it brings 3,500 profit.") != std::string::npos,
              "black market: with what the load costs and brings");
        Check(LogLastWord("ui: black market: way Shortest: ", '\r').find("1 jumps, patrols about ") == 0 &&
                  LogLastWord("ui: black market: way Shortest: ", '\r').find("law scans: Alpha") != std::string::npos,
              "black market: the shortest way, and where the law scans on it (%s)", LogLastWord("ui: black market: way Shortest: ", '\r').c_str());
        Check(LogLastWord("ui: black market: way Quietest: ", '\r').find("quiet, ") != std::string::npos, "black market: the quietest way is a quiet one (%s)",
              LogLastWord("ui: black market: way Quietest: ", '\r').c_str());
        if (inside) {
            // Nothing is offered for the way back: Planet Alpha's owners are hostile, and once the pilot has
            // left they do not let them dock there again.
            const std::string starts = LogLastWord("ui: black market: run starts: ", '\r');
            Check(starts.find("you are docked here;") == 0 && starts.find("On the way back") == std::string::npos,
                  "black market: where the run starts from here, and no load back to a base that will not let the pilot in (%s)", starts.c_str());
        }
        CheckNameLook("Black Market", "ui: black market: link to base 'Beta Station'");
        Check(LogSince("ui: black market: way chosen: ").find("ui: black market: way says: Alpha: By trade lane, ") != std::string::npos, "black market: the way chosen is told system by system");
        before = LogEnd();
        Check(ClickMarket("way Quietest") && LogHasSince(before, "ui: black market: way chosen: Quietest, 2 legs") &&
                  LogHasSince(before, "ui: black market: way says: Alpha: Past the trade lanes, "),
              "black market: a click on another way shows that one");
        float x = 0, y = 0;
        if (Check(LogLastPoint("ui: black market: way Shortest centre at ", &x, &y), "black market: the shortest way is on screen")) {
            MovePointerTo(x, y);
            Check(WaitForLog("ui: black market: tooltip of way Shortest: ", 200), "black market: pointing at a way says who scans on it, and where (%s)",
                  LogLastWord("ui: black market: tooltip of way Shortest: ", '\r').c_str());
            const std::string tip = LogLastWord("ui: black market: tooltip of way Shortest: ", '\r');
            Check(tip.find("Alpha Police in Alpha") != std::string::npos && tip.find("Off the ship") == std::string::npos, "black market: and nothing of the ship, where nothing on it takes anything off it");
            RenderFrames(3);
            SaveView(L"2p-black-market-way.png");
        }
        if (LogLastPoint("ui: black market: row 'Planet Alpha > Gamma Outpost' centre at ", &x, &y)) {
            // A row's tooltip is logged when the pointer comes from another, and the log has had both rows' before.
            float otherX = 0, otherY = 0;
            const auto wait = [&before](const char* tooltip) {
                for (int i = 0; i < 200 && !LogHasSince(before, tooltip); ++i)
                    RenderFrames(1);
            };
            before = LogEnd();
            if (LogLastPoint("ui: black market: row 'Planet Alpha > Beta Station' centre at ", &otherX, &otherY)) {
                MovePointerTo(otherX, otherY);
                wait("ui: black market: tooltip of run 'Planet Alpha > Beta Station': ");
            }
            before = LogEnd();
            MovePointerTo(x, y);
            wait("ui: black market: tooltip of run 'Planet Alpha > Gamma Outpost': ");
            const std::string tip = LogSince("ui: black market: tooltip of run 'Planet Alpha > Gamma Outpost': ");
            const std::string text = tip.substr(0, tip.find('\r'));
            Check(LogHasSince(before, "ui: black market: tooltip of run 'Planet Alpha > Gamma Outpost': ") && text.find("': On the average it brings about ") != std::string::npos, "black market: pointing at a run says what the list goes by (%s)",
                  text.c_str());
            Check(text.find(";Every way takes a lot off the ship, the ") != std::string::npos && text.find(" one about ") != std::string::npos, "black market: and that no way there spares the ship");
            RenderFrames(3);
            SaveView(L"2p-black-market-order.png");
        }
        CheckTheParts(run, L"2p-black-market-run");

        // Whom to square leads to the Reputation page, a base to its own.
        Check(ClickMarket("part 'Whom to square'"), "black market: whom to square, again");
        before = LogEnd();
        Check(ClickMarket("link to faction 'Alpha Navy'") && LogHasSince(before, "ui: showing tab 'Reputation'") && LogHasSince(before, "ui: reputation: asked to show 'Alpha Navy'") &&
                  LogLastLine("ui: reputation: page: ").find("'Alpha Navy', ") == 0,
              "black market: a faction leads to its page in Reputation (%s)", LogLastLine("ui: reputation: page: ").c_str());
        Check(BringUp("Black Market") && ClickMarket("row 'Planet Alpha > Beta Station'") && ClickMarket("link to base 'Beta Station'") && LogHasSince(before, "ui: station tab: asked to show base 'Beta Station'"),
              "black market: a base leads to its page");
        Check(BringUp("Black Market") && ClickMarket("link to good 'Gold'") && LogHasSince(before, "ui: item tab: asked to show 'Gold'"), "black market: the good leads to its page");
        before = LogEnd();
        Check(BringUp("Black Market") && ClickMarket("link to system 'Beta'") && LogHasSince(before, "ui: station tab: asked to list system 'Beta'"),
              "black market: a system leads to its bases");
        Check(BringUp("Black Market") && ClickMarket("part 'The way'"), "black market: back to the way");
        SaveView(L"2p-black-market-run-way.png");
        if (inside)
            CheckWhoseRouteItIs(run);
        else
            CheckTheButtonToTheMap("Gold, Planet Alpha (Alpha) to Beta Station (Beta), 1 jump, the quietest way: Alpha > Beta");
        BringUp("Black Market");
    } else if (open + closed > 0) {
        const size_t before = LogEnd();
        // The page opens on the way the run is judged by, which can be the quietest.
        const std::string other = LogLastWord("ui: black market: way chosen: ", '\r').find("Quietest, ") == 0 ? "Shortest" : "Quietest";
        Check(ClickMarket(("way " + other).c_str()) && LogHasSince(before, ("ui: black market: way chosen: " + other + ", ").c_str()), "black market: a click on another way shows that one (%s)", other.c_str());
        SaveView(L"2p-black-market-way.png");
        CheckTheParts(run, L"2p-black-market-run");
        SaveView(L"2p-black-market-run-way.png");
        CheckTheButtonStaysInSight();
        CheckTheButtonToTheMap(nullptr);
        SaveView(L"2q-map-with-a-run.png");
        CheckAHoleBesideAGate(run);
        BringUp("Black Market");
        CheckTheWear(run);
    } else {
        Say("note  this pilot knows no run with contraband: %s", LogLastWord("ui: black market: list says: ", '\r').c_str());
    }

    // --- a good, and how it all works ----------------------------------------------------------------------
    if (goods > 0) {
        const std::string all = ReadLog();
        const size_t at = all.find("ui: black market: row '");
        const std::string row = at == std::string::npos ? std::string() : all.substr(at + 18, all.find("' centre at ", at) - at - 17);  // the first row is a good's
        // Without the money for any run the page came up with a good by itself, maybe this one, and a press on what is up already
        // shows nothing new: then another page goes first.
        const std::string shows = row.empty() ? row : "good " + row.substr(4) + ", ";
        if (LogLastWord("ui: black market: shows ", '\r').find(shows) == 0)
            Check(ClickMarket("row 'How smuggling works'") && LogLastWord("ui: black market: shows ", '\r').find("how smuggling works, picked") == 0, "black market: from the good that is up by itself to another page");
        size_t before = LogEnd();
        Check(!row.empty() && ClickMarket(row) && LogHasSince(before, ("ui: black market: shows " + shows + "picked").c_str()), "black market: a good can be picked (%s)", row.c_str());
        SaveView(L"2p-black-market-good.png");
        if (run.miniData) {
            Check(LogHasSince(before, "ui: black market: good says: Scanned for by Alpha Police and Alpha Navy."), "black market: with who looks for it");
            Check(LogHasSince(before, "ui: black market: it pays from 'Planet Alpha' to 'Delta Base'\r"), "black market: and where it pays, of what this pilot knows");
            // Its owners are hostile, which is no matter to a pilot who is docked there.
            Check(LogHasSince(before, "ui: black market: where it pays says: Planet Alpha turns you away: ") == !inside, "black market: with what stands in the way there, if anything does");
            before = LogEnd();
            Check(ClickMarket("button 'Show the ways'") && LogHasSince(before, "ui: black market: shows run 'Planet Alpha > Delta Base' with 'Gold', picked"),
                  "black market: from a good to its best run");
            SaveView(L"2p-black-market-gamma.png");
        }
    } else {
        Say("note  there is no good in this pilot's list to pick: %s", LogLastWord("ui: black market: list says: ", '\r').c_str());
    }
    Check(ClickMarket("row 'How smuggling works'") && LogLastWord("ui: black market: shows ", '\r').find("how smuggling works, picked") == 0,
          "black market: how smuggling works is told on a page of its own");
    SaveView(L"2p-black-market-lessons.png");

    // --- nothing to fly -------------------------------------------------------------------------------------
    if (inside) {
        Check(ClickMarket("row 'Gold'"), "black market: the good again");
        CheckNoRun(run, L"log-no-money.fl", "ui: black market: list says: You have no credits to buy a load with.\r", L"2p-black-market-no-credits.png");
        CheckNoRun(run, L"two-systems.fl", "ui: black market: list says: None: every run you know of needs a base that turns you away.\r", L"2p-black-market-no-run.png");
        Check(GameSaves(run, MadeUpSave(run, L"log-last.fl")), "black market: the save from before is back");
    }
}
