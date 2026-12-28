// Checks of the history (src/plugin/data/memory.h) and of what the Log page makes of it: the timeline of
// flights and the ledger. Part of host.cpp, which calls CheckHistory once, right after CheckBlackMarket. It may
// leave any tab up. The page's totals and its chart are checked in check_map_log.h, before these.
//
// The made-up saves in the folder at that time: Save1a01.fl "First flight" (in space in Alpha),
// Save1a02.fl (Planet Alpha, 30 gold just bought), Save1a03.fl "Before the long haul" (Beta Station,
// gone back on) and AutoSave.fl, which is log-last.fl (Planet Alpha), or still log-now.fl (Beta
// Station) with show = all. Either way: two flights, the gold sold on the second, one flight gone back on.
// That is with the memory off (Run::ExactHistory). With it on, every save the test has written over that
// autosave before is in the history too, and what is asked for is what holds for any (check_any_history.h).
#pragma once

// Everything the page has written down since it last listed its flights: what is shown now.
std::string PageNow()
{
    const std::string log = ReadLog();
    const size_t at = log.rfind("ui: log: flights: ");
    return at == std::string::npos ? std::string() : log.substr(at);
}

int CountIn(const std::string& text, const std::string& needle)
{
    int count = 0;
    for (size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + needle.size()))
        ++count;
    return count;
}

// A picture of the page with nothing under the pointer.
void Picture(const wchar_t* name)
{
    MovePointerTo(static_cast<float>(g_width / 2), static_cast<float>(InsideTheWindow().top + 6));
    RenderFrames(3);
    Image shot;
    Capture(&shot);
    SavePng(shot, name);
}

// No line of an opened flight runs past the edge of its room: "..., the widest 512 of 660".
bool LinesFit(const std::string& opened)
{
    int widest = 0, room = 0;
    const size_t at = opened.find("the widest ");
    return at != std::string::npos && sscanf(opened.c_str() + at, "the widest %d of %d", &widest, &room) == 2 && widest > 0 && widest <= room;
}

void CheckTheTimeline(const Run& run, int flights, int back)
{
    Check(ClickLogged("ui: tab 'Log'"), "timeline: the Log page comes up");
    RenderFrames(6);
    Picture(L"4a-log-flights.png");
    std::string now = PageNow();
    int listed = -1, off = -1, cut = -1;
    sscanf(now.c_str(), "ui: log: flights: %d on the line, %d gone back on; %d cut short", &listed, &off, &cut);
    Check(listed == flights && off == back, "timeline: every flight has its line, and those gone back on are counted (%d and %d)", listed, off);
    Check(cut == 0, "timeline: no line of the list is cut short (%d)", cut);
    const bool made = run.miniData && !run.saveFrom.empty();
    if (run.miniData && !run.ExactHistory()) {
        // Newest first: the last flight ends where the newest save was made, and the first one is the same in any case.
        Check(now.find("ui: log: flight 1: ") != std::string::npos && LogLastLine("ui: log: flight 1: ").find(made ? " | 2026-12-25 22:15 | " : " | 2026-12-25 21:10 | ") != std::string::npos &&
                  now.find("ui: log: flight " + std::to_string(flights) + ": In space, Alpha > Planet Alpha | 2026-12-25 16:30 | 1 h 15 min |  | +4,200\r") != std::string::npos,
              "timeline: newest first, from the first save to the newest (%s)", LogLastLine("ui: log: flight 1: ").c_str());
    } else if (run.miniData) {
        // Newest first. Which save is the newest depends on the run (see the top of this file).
        Check(now.find(made ? "ui: log: flight 1: Planet Alpha and back | 2026-12-25 22:15 | 3 h 40 min | " : "ui: log: flight 1: Planet Alpha > Beta Station | 2026-12-25 21:10 | 2 h 35 min | 1 jump | ") !=
                      std::string::npos &&
                  now.find("ui: log: flight 2: In space, Alpha > Planet Alpha | 2026-12-25 16:30 | 1 h 15 min |  | +4,200\r") != std::string::npos,
              "timeline: newest first, each with where it went, when, how long it took, its jumps and its credits (%s)", LogLastLine("ui: log: flight 1: ").c_str());
    }
    std::string chain;
    const bool chained = IsAChain(FlightsListed(now, "flight"), &chain);
    Check(chained, "timeline: every flight begins where the one before it ended, and later (%s)", chain.c_str());
    CheckTheFoot(run, "timeline");

    // The newest flight folded open. (On a real career the newest entry can be one that has not left its base yet: the one before it.)
    // With the memory on it is the one with the gold, the second of the career in any case: a newer one can be empty.
    const std::string which = "ui: log: flight " + (run.miniData && !run.ExactHistory() ? std::to_string(flights - 1) : std::string(!run.miniData && flights > 1 ? "2" : "1"));
    Check(ClickRoutes(which.c_str()), "timeline: a flight can be pressed");
    Picture(L"4b-log-flight-open.png");
    now = PageNow();
    std::string opened = LogLastLine((which + " opened: ").c_str());
    const int lines = CountIn(now, which + " says: ");
    Check(!opened.empty() && lines > 3 && now.find(which + " says: Landed on ") != std::string::npos && now.find(which + " says: All in all") != std::string::npos,
          "timeline: it folds open to what happened (%s)", opened.c_str());
    Check(LinesFit(opened), "timeline: and every line of it stays inside its room (%s)", opened.c_str());
    if (run.miniData)
        Check(now.find(" says: Took off from Planet Alpha") != std::string::npos && now.find(" says: Sold 30 Gold") != std::string::npos,
              "timeline: in plain words");
    if (run.miniData)
        CheckNameLook("Log", "ui: log: link '" + std::string(made ? "Planet Alpha" : "Beta Station") + "'");

    // A name leads to its page, and the flight is still open on the way back.
    const std::string base = made ? "Planet Alpha" : run.miniData ? "Beta Station" : LogLastWord((which + " says: Took off from ").c_str(), '\r');
    const size_t before = LogEnd();
    if (base.empty() && run.everything)  // the made-up career read against a real install, which has none of its bases: no name to press
        Check(now.find(which + " says: An unknown place\r") != std::string::npos && now.find(which + " says: Landed on an unknown base\r") != std::string::npos,
              "timeline: a base this install does not have is called unknown, and leads nowhere");
    else
        Check(ClickRoutes(("ui: log: link '" + base + "'").c_str()) && LogHasSince(before, ("ui: station tab: asked to show base '" + base + "'\r").c_str()) &&
                  LogHasSince(before, "ui: showing tab 'Stations'"),
              "timeline: pressing the name of a base brings up its page (%s)", base.c_str());
    Check(ClickLogged("ui: tab 'Log'"), "timeline: back to the Log page");
    RenderFrames(6);
    Check(CountIn(PageNow(), which + " says: ") == lines, "timeline: the flight is still open");

    // So does the name of a faction, in Reputation. Those are at the end of a flight, which can be below the
    // window's edge (in the game's font it is): then topics are left out until one is in sight.
    // (A real career's flight need not have any of these.)
    const auto factionInSight = []() {
        const std::string page = PageNow();
        for (const char* const name : {"Alpha Navy", "Alpha Police", "Liberty Navy", "Liberty Police, Inc.", "Bretonia Armed Forces", "Bretonia Police"})
            if (page.find("ui: log: link '" + std::string(name) + "' centre at ") != std::string::npos)
                return std::string(name);
        return std::string();
    };
    std::string faction = factionInSight();
    std::vector<std::string> out;
    for (const char* const name : {"Travel", "Trade", "Missions"}) {
        if (!faction.empty())
            break;
        out.push_back("ui: log: filter '" + std::string(name) + "'");
        ClickRoutes(out.back().c_str());
        faction = factionInSight();
    }
    if (run.miniData || !faction.empty()) {
        const size_t pressed = LogEnd();
        Check(ClickRoutes(("ui: log: link '" + faction + "'").c_str()) && LogHasSince(pressed, "ui: showing tab 'Reputation'") &&
                  LogHasSince(pressed, ("ui: reputation: asked to show '" + faction + "'\r").c_str()) && LogLastLine("ui: reputation: page: ").find("'" + faction + "', ") == 0,
              "timeline: pressing the name of a faction brings it up in Reputation (%s; %s)", faction.c_str(), LogLastLine("ui: reputation: page: ").c_str());
        Check(ClickLogged("ui: tab 'Log'"), "timeline: back to the Log page once more");
        RenderFrames(6);
    }
    for (const std::string& topic : out)
        ClickRoutes(topic.c_str());

    // Leaving a topic out, and having it back.
    const std::string said = run.miniData ? " says: Sold 30 Gold" : " says: Took off from ";
    const std::string topic = run.miniData ? "ui: log: filter 'Trade'" : "ui: log: filter 'Travel'";
    Check(ClickRoutes(topic.c_str()), "timeline: a filter can be pressed");
    Picture(L"4c-log-filter-off.png");
    now = PageNow();
    Check(now.find(said) == std::string::npos && CountIn(now, which + " says: ") < lines && CountIn(now, which + " says: ") > 0,
          "timeline: switched off, its events are gone and the others stay (%d of %d lines)", CountIn(now, which + " says: "), lines);
    ClickRoutes(topic.c_str());
    Check(CountIn(PageNow(), which + " says: ") == lines, "timeline: switched on again, they are back");

    // The small print behind a line of its own: real careers have it on nearly every flight, but it can be
    // far down one. With the other topics left out it comes into sight.
    std::vector<std::string> left;
    for (const char* name : {"Travel", "Trade", "Combat", "Ship"}) {
        if (run.miniData || PageNow().find("ui: log: fold '") != std::string::npos)
            break;
        left.push_back("ui: log: filter '" + std::string(name) + "'");
        ClickRoutes(left.back().c_str());
    }
    now = PageNow();
    if (now.find("ui: log: fold '") != std::string::npos) {
        const int shut = CountIn(now, which + " says: ");
        const std::string fold = "ui: log: fold '" + LogLastWord("ui: log: fold '", '\'') + "'";
        Check(ClickRoutes(fold.c_str()) && CountIn(PageNow(), which + " says: ") > shut && LinesFit(LogLastLine((which + " opened: ").c_str())),
              "timeline: a line with small print behind it folds open to it (%s)", fold.c_str());
        Picture(L"4d-log-small-print.png");
        ClickRoutes(fold.c_str());
        Check(CountIn(PageNow(), which + " says: ") == shut, "timeline: and shut again");
    } else {
        Check(run.miniData, "timeline: a real career has small print to fold away");
    }
    for (const std::string& topicLeftOut : left)
        ClickRoutes(topicLeftOut.c_str());
    // However far down it one has read, the flight's own line is there to press.
    Check(PageNow().find(which + " centre at ") != std::string::npos && ClickRoutes(which.c_str()) && PageNow().find(which + " says: ") == std::string::npos,
          "timeline: pressed again, the flight folds shut");
    Check(PageNow().find(which + " centre at ") != std::string::npos, "timeline: and its line stays in sight");

    if (back > 0) {
        Check(PageNow().find("ui: log: back flight ") == std::string::npos, "timeline: what was gone back on stays folded away");
        Check(ClickRoutes("ui: log: gone back on"), "timeline: the line that counts it can be pressed");
        Picture(L"4e-log-gone-back-on.png");
        now = PageNow();
        const std::vector<Flown> line = FlightsListed(now, "flight"), gone = FlightsListed(now, "back flight");
        std::string both;
        for (const Flown& one : gone)
            for (const Flown& other : line)
                if (one.all == other.all)
                    both += (both.empty() ? "" : "; ") + one.all;
        Check(static_cast<int>(gone.size()) == back && both.empty(), "timeline: as many as were counted, and none of them is on the line as well (%d%s%s)", static_cast<int>(gone.size()),
              both.empty() ? "" : ": ", both.c_str());
        Check(now.find("ui: log: back flight 1: ") != std::string::npos &&
                  (!run.ExactHistory() || now.find("ui: log: back flight 1: Planet Alpha > Beta Station | 2026-12-25 18:30 | 2 h 00 min | 1 jump | -2,440\r") != std::string::npos),
              "timeline: and folds open to those flights (%s)", LogLastLine("ui: log: back flight 1: ").c_str());
        ClickRoutes("ui: log: gone back on");
    }
}

void CheckTheLedger(const Run& run)
{
    Check(ClickLogged("ui: log: view 'Ledger'"), "ledger: a click brings it up");
    RenderFrames(6);
    Picture(L"4f-log-ledger.png");
    const std::string now = LogSince("ui: log: ledger: ");
    // What came in and went out makes the last save's credits out of the first one's.
    const auto figure = [](std::string text) {
        text.erase(std::remove(text.begin(), text.end(), ','), text.end());
        return std::strtoll(text.c_str(), nullptr, 10);
    };
    long long first = 0, last = 0, sum = 0;
    const size_t end = now.find("\r");
    const std::string head = now.substr(0, end);
    const size_t at = head.find(" at first, ");
    if (at != std::string::npos) {
        first = figure(head.substr(std::strlen("ui: log: ledger: "), at));
        last = figure(head.substr(at + std::strlen(" at first, ")));
    }
    int purposes = 0;
    for (size_t line = now.find("ui: log: purpose: "); line != std::string::npos; line = now.find("ui: log: purpose: ", line + 1), ++purposes) {
        const std::string text = now.substr(line, now.find('\r', line) - line);
        sum += figure(text.substr(text.rfind(' ') + 1));
    }
    Check(at != std::string::npos && purposes > 0 && first + sum == last, "ledger: what came in and went out adds up from the first save to the last (%lld and %lld make %lld)", first,
          sum, last);
    if (run.miniData)  // both are there in any case: the career begins with log-1.fl, and the newest save is the one in the folder
        Check(first == 500 && last == (run.saveFrom.empty() ? 12345 : 25800), "ledger: it goes from the first save's credits to the newest one's (%lld and %lld)", first, last);
    if (run.miniData)
        Check(now.find("ui: log: run 1: 30 Gold, ") != std::string::npos && now.find("ui: log: traded 1: Gold, ") != std::string::npos,
              "ledger: the run with the gold is there, and so is the gold (%s)", LogLastLine("ui: log: run 1: ").c_str());
    else
        Check(now.find("ui: log: run 1: ") != std::string::npos || now.find("ui: log: no runs yet") != std::string::npos, "ledger: the best runs are listed (%s)",
              LogLastLine("ui: log: run 1: ").c_str());

    // A good leads to its page.
    if (run.miniData) {
        const size_t before = LogEnd();
        RenderFrames(4);
        Check(ClickRoutes("ui: log: link 'Gold'") && LogHasSince(before, "ui: item tab: asked to show 'Gold'\r"), "ledger: pressing the name of a good brings up its page");
        ClickLogged("ui: tab 'Log'");
        RenderFrames(6);
        Check(LogLastLine("ui: log: shows the ") == "ledger", "ledger: it is still up on the way back");
    }
    // The rest of it, where it is longer than the window: by its scroll bar.
    float x = 0, top = 0, bottom = 0;
    if (LogHas("ui: log: ledger's bar at ") && sscanf(LogLastLine("ui: log: ledger's bar at ").c_str(), "%f, %f to %f", &x, &top, &bottom) == 3) {
        MovePointerTo(x, top + 12.0f);
        g_script.button0 = true;
        RenderFrames(3);
        MovePointerTo(x, bottom);
        g_script.button0 = false;
        RenderFrames(3);
        Picture(L"4g-log-ledger-below.png");
    }
    Check(ClickLogged("ui: log: view 'Flights'"), "ledger: and back to the flights");
    RenderFrames(4);
}

void CheckHistory(const Run& run)
{
    // It is worked out on the same occasions as the pilot's log is read, right after it.
    const ULONGLONG started = GetTickCount64();
    while (LogCount("; made of the save games in ") < LogCount(" save games read in ") && GetTickCount64() - started < 10000)
        RenderFrame();
    const int read = LogCount(" save games read in "), made = LogCount("; made of the save games in ");
    Check(made == read && made > (run.saveFrom.empty() ? 0 : 1), "history: worked out again each time the pilot's log is read (%d of %d times)", made, read);

    const std::string said = LogLastWord("data: history: ", '\r');
    int flights = 0, along = 0, saves = 0, back = 0;
    const bool parsed = sscanf(said.c_str(), "%d flight%*[s] along %d of %d saves, %d gone back on", &flights, &along, &saves, &back) == 4;
    if (run.remember)  // how many saves there are is for CheckDatabase
        Check(parsed && LastHistory().fromMemory && flights > 0 && along > flights && along <= saves && saves >= LogLastNumber("data: career: "),
              "history: made of every save that is remembered (%s)", said.c_str());
    else if (run.miniData)
        Check(said.find("2 flights along 3 of 4 saves, 1 gone back on; 1 career; ") == 0, "history: two flights, and one that was gone back on (%s)", said.c_str());
    else
        Check(parsed && flights > 0 && along > 0 && saves == LogLastNumber("data: career: "), "history: made of every save in the folder (%s)", said.c_str());
    CheckTheTimeline(run, flights, back);
    CheckTheLedger(run);
}
