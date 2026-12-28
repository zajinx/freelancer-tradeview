// Checks of the Reputation tab. Part of host.cpp, which calls CheckReputation once, with the window
// open and everything read, after the checks of the Map and the Log. It may leave any tab up.
//
// Where that leaves the pilot, with the made-up saves (tests/fixtures/saves/make_saves.py):
//   - the test has "saved again" (run.saveFrom is not empty): log-last.fl. Level 5, 25,800 credits,
//     docked at Planet Alpha, all four bases visited; Navy -0.70, Police 0.65, nobody else mentioned.
//   - with show = all: still log-now.fl. Level 4, 12,345 credits, docked at Beta Station, standings the same.
// What there is to show of rules, bribes and jobs: tests/fixtures/mini/DATA/missions/mbases.ini and
// empathy.ini. With a real install's data (!run.miniData) only something sensible can be asked for.
//
// The evening before that (log-1.fl, log-2.fl; log-3.fl was gone back on) is what the changes and the
// chart are about. Beta Station belongs to the Police and sells a bribe for the Bandits; the Navy, at
// Planet Alpha, gives no jobs to a pilot it regards as this one.
#pragma once

const DWORD kGoodGreen = 0x70D660;  // style::Good

// What the log has after that marker since `end` (a LogEnd()), up to the end of the line; the last one.
std::string LineSince(size_t end, const std::string& marker)
{
    const std::string text = ReadLog();
    const size_t at = text.rfind(marker);
    if (at == std::string::npos || at < end)
        return std::string();
    const size_t from = at + marker.size();
    return text.substr(from, text.find('\r', from) - from);
}

bool ClickReputation(const std::string& what)
{
    const bool clicked = ClickLogged(("ui: reputation: " + what).c_str());
    RenderFrames(4);  // the page writes down where things are on its third frame
    return clicked;
}

// Puts exactly that into the filter box and waits for the list of it. How many factions it has; -1 if it never came.
int FilterFactions(const char* capitals)
{
    std::string listed = std::string(", filter '") + capitals + "'";
    for (size_t i = 10; i < listed.size(); ++i)
        listed[i] = static_cast<char>(tolower(static_cast<unsigned char>(listed[i])));
    ClickLogged("ui: reputation: filter box");
    PostKey(VK_END);
    for (int i = 0; i < 24; ++i)
        PostKey(VK_BACK);
    RenderFrames(60);
    const bool empty = *capitals == '\0';
    const int before = LogCount(listed.c_str());
    TypeText(capitals);
    for (int i = 0; i < 300 && !empty && LogCount(listed.c_str()) == before; ++i)
        RenderFrame();
    RenderFrames(6);
    const std::string line = LogLastLine("ui: reputation: list: ");
    return line.find(listed + ";") == std::string::npos ? -1 : atoi(line.c_str());
}

// The page's lower end, or its top: presses below or above the grab of its scroll bar go there page by
// page. (Not right at the lower end, which is where the window's own corner is for pulling it
// larger.) False if it has none.
// `since`: a LogEnd() from before the page was brought up: a bar that an earlier page had is not one.
bool ScrollReputation(bool down, size_t since = 0)
{
    float x = 0, top = 0, bottom = 0;
    if (!LogHasSince(since, "ui: reputation: page's scroll bar at ") || sscanf(LogLastLine("ui: reputation: page's scroll bar at ").c_str(), "%f, from %f to %f", &x, &top, &bottom) != 3)
        return false;
    MovePointerTo(x, down ? bottom - 24.0f : top + 4.0f);
    for (int i = 0; i < 6; ++i)
        ClickPolled();
    if (down) {
        // What is left after the last whole page: the grab itself, pulled to the end.
        g_script.button0 = true;
        RenderFrames(3);
        MovePointerTo(x, bottom + 10.0f);
        g_script.button0 = false;
    }
    RenderFrames(6);
    return true;
}

// Scrolls down until that is in sight, which is when the page writes down where it is. `since`: a
// LogEnd() from before whatever moved things last.
bool FindOnThePage(size_t since, const std::string& what)
{
    const std::string place = "ui: reputation: " + what + " centre at ";
    float x = 0, top = 0, bottom = 0;
    for (int i = 0; i < 8 && !LogHasSince(since, place.c_str()); ++i) {
        if (sscanf(LogLastLine("ui: reputation: page's scroll bar at ").c_str(), "%f, from %f to %f", &x, &top, &bottom) != 3)
            return false;
        MovePointerTo(x, bottom - 24.0f);
        ClickPolled();
        RenderFrames(6);
    }
    return LogHasSince(since, place.c_str());
}

// The evening's saves, one after the other, for what is at stake with cargo aboard.
void CheckWhatIsAtStake(const Run& run)
{
    size_t from = LogEnd();
    Check(GameSaves(run, MadeUpSave(run, L"log-2.fl")), "reputation: the test wrote the save of a pilot with gold aboard");
    Check(LineSince(from, "ui: reputation: at stake 1: ") ==
              "Alpha Navy (-0.52): destroy 3 more of their ships, by estimate, and they shut you out of Planet Alpha, where your Gold is traded.",
          "reputation: the page says that the Navy is about to turn hostile, and what of (%s)", LogLastLine("ui: reputation: at stake 1: ").c_str());
    SaveView(L"2o-reputation-at-stake.png");

    from = LogEnd();
    Check(GameSaves(run, MadeUpSave(run, L"log-3.fl")), "reputation: the test wrote the save of a pilot with gold at Beta Station");
    Check(LineSince(from, "ui: reputation: at stake 1: ").find("Alpha Navy (-0.58): destroy one more of their ships") == 0 &&
              LineSince(from, "ui: reputation: at stake 2: ") == "Alpha Police (0.50): neutral, and they trade in your Gold at Beta Station.",
          "reputation: two factions matter there, the pressing one first");
    SaveView(L"2o-reputation-two-at-stake.png");
    from = LogEnd();
    // (What was typed last has left the Police picked.)
    Check(ClickReputation("stake 'Alpha Navy'") && LineSince(from, "ui: reputation: page: ").find(run.ExactHistory() ? "'Alpha Navy', -0.58, neutral, -0.06 since the save before; " : "'Alpha Navy', -0.58, neutral, ") == 0,
          "reputation: a click on such a line shows that faction (%s)", LogLastLine("ui: reputation: page: ").c_str());

    from = LogEnd();
    // The save from before all this, so that the pages checked after this one find the pilot where they expect them.
    Check(GameSaves(run, MadeUpSave(run, L"log-last.fl")) && LineSince(from, "ui: reputation: at stake: ") == "nobody",
          "reputation: with an empty hold and nobody near the edge, nothing is at stake");
}

void CheckReputationOnMiniData(const Run& run)
{
    Image shot;
    float x = 0, y = 0;
    // --- the list, as it comes up
    // What the save before had, and what the chart is made of, is known only without the memory: see Run::ExactHistory.
    const bool exact = run.ExactHistory();
    const std::string listed = LogLastLine("ui: reputation: list: ");
    Check(exact ? listed == "2 factions, sorted by standing upwards, filter ''; the first: Alpha Navy -0.70 hostile -0.18, Alpha Police 0.65 friendly +0.10"
                : listed.find("2 factions, sorted by standing upwards, filter ''; the first: Alpha Navy -0.70 hostile") == 0 && listed.find(", Alpha Police 0.65 friendly") != std::string::npos,
          "reputation: every faction of the save is listed, lowest first, with what the save before had (%s)", LogLastLine("ui: reputation: list: ").c_str());
    Check(LogLastLine("ui: reputation: at stake: ") == "nobody", "reputation: nobody is near to turning hostile");
    Capture(&shot);
    SavePng(shot, L"2o-reputation.png");
    const bool navy = LogLastPoint("ui: reputation: standing of 'Alpha Navy' centre at ", &x, &y);
    const int red = PixelsLike(shot, x, y, 60, 8, kHostileRed);
    const bool police = LogLastPoint("ui: reputation: standing of 'Alpha Police' centre at ", &x, &y);
    const int green = PixelsLike(shot, x, y, 60, 8, kGoodGreen);
    Check(navy && police && red >= 40 && green >= 40, "reputation: hostile is red and friendly green (%d and %d pixels)", red, green);

    // --- the page of the first
    Check(LogLastLine("ui: reputation: page: ").find(exact ? "'Alpha Navy', -0.70, hostile, -0.18 since the save before; " : "'Alpha Navy', -0.70, hostile, ") == 0, "reputation: the lowest is picked at first (%s)",
          LogLastLine("ui: reputation: page: ").c_str());
    const std::string charted = "'Alpha Navy', " + std::to_string(exact ? 3 : LastHistory().along) + " saves over ";
    Check(LogLastLine("ui: reputation: chart: ").find(charted) == 0 && LogLastLine("ui: reputation: chart: ").find(", from -0.40 to -0.70") != std::string::npos,
          "reputation: the chart has the line that is being played, without what was gone back on (%s)", LogLastLine("ui: reputation: chart: ").c_str());
    const bool newest = LogLastPoint("ui: reputation: chart's newest point centre at ", &x, &y);
    Check(newest && PixelIs(shot, x, y, kAccentColour), "reputation: the newest point is in the accent colour (0x%06lX at %.0f, %.0f)", PixelAt(shot, x, y), x, y);
    // By way of the first point: the log is told of a point only if it is another than the last it was told of, and
    // that can have been this one, long ago, if a press on another page left the pointer here.
    if (LogLastPoint("ui: reputation: chart's point 1 centre at ", &x, &y)) {
        MovePointerTo(x, y + 6.0f);
        RenderFrames(4);
    }
    size_t from = LogEnd();
    const bool second = LogLastPoint("ui: reputation: chart's point 2 centre at ", &x, &y);
    MovePointerTo(x, y + 6.0f);
    RenderFrames(4);
    Check(second && LineSince(from, "ui: reputation: chart tooltip: ").find("-0.52 neutral after 1 h 30 min") != std::string::npos,
          "reputation: pointing at the chart says which save it is and how things stood (%s)", LogLastLine("ui: reputation: chart tooltip: ").c_str());
    SaveView(L"2o-reputation-chart.png");

    // --- the ways, in words: the planner's own numbers are checked in tests/test_repplan.cpp
    Check(LogLastLine("ui: reputation: way 'Bribe': ") == "closed: Nobody sells a bribe for them.", "reputation: nobody sells a bribe for the Navy, and the page says so");
    Check(LogLastLine("ui: reputation: way 'Jobs from them': ").find("blocked, +0.10 each: About 2 jobs until no longer hostile, 13 until friendly. At Planet Alpha (Alpha), ") == 0 &&
              LogLastLine("ui: reputation: way 'Jobs from them': ").find("First: better than -0.20 with them (now -0.70).") != std::string::npos,
          "reputation: their jobs are out of reach, and the page says what has to come first (%s)", LogLastLine("ui: reputation: way 'Jobs from them': ").c_str());
    // 0.1 short, at 0.004 a ship: 25 leave the Navy a hair below -0.6. (On a thread with the precision Direct3D 8
    // sets, this once said 25, and the unit tests 26: test_precision.cpp.)
    Check(LogLastLine("ui: reputation: way 'Fight Bandits': ").find("open, +0.0040 each: About 26 ships until no longer hostile, 325 until friendly. In ") == 0,
          "reputation: destroying Bandits helps (%s)", LogLastLine("ui: reputation: way 'Fight Bandits': ").c_str());
    Check(LogLastLine("ui: reputation: way 'Jobs from Alpha Police': ").find("open, +0.040 each: About 3 jobs until no longer hostile, 33 until friendly. At Beta Station (Beta), ") == 0,
          "reputation: and so do the jobs of the Police, whom the Navy likes (%s)", LogLastLine("ui: reputation: way 'Jobs from Alpha Police': ").c_str());

    from = LogEnd();
    Check(ClickReputation("way 'Fight Bandits'") && LineSince(from, "ui: reputation: unfolded: ").find("'Fight Bandits', 3 places, ") == 0,
          "reputation: a click unfolds a way (%s)", LogLastLine("ui: reputation: unfolded: ").c_str());
    Check(FindOnThePage(from, "effect on 'Bandits'"), "reputation: with what it does to the others");
    MovePointerTo(4.0f, 4.0f);
    SaveView(L"2o-reputation-unfolded.png");

    CheckNameLook("Reputation, a system", "ui: reputation: place 'In Alpha'", 200.0f);
    // That one can be half below the page's edge: a notch of the wheel over the page, and all of it is there.
    if (LogLastPoint("ui: reputation: place 'In Alpha' centre at ", &x, &y)) {
        MovePointerTo(x, y);
        g_script.dz = -120;
        RenderFrame();
        g_script.dz = 0;
        RenderFrames(6);
    }
    CheckNameLook("Reputation, another faction", "ui: reputation: effect on 'Bandits'", 200.0f);

    // --- where they are flying is a system, and leads to its bases
    from = LogEnd();
    Check(ClickReputation("place 'In Alpha'") && LogHasSince(from, "ui: showing tab 'Stations'") && LogHasSince(from, "ui: station tab: asked to list system 'Alpha'"),
          "reputation: a click on the system of a fight lists its bases in Stations");
    from = LogEnd();
    Check(BringUp("Reputation") && LogLastLine("ui: reputation: page: ").find("'Alpha Navy', ") == 0 && FindOnThePage(from, "effect on 'Bandits'"),
          "reputation: back on the page, the way is still unfolded");

    // --- to another faction, by what a way does to it: one the save does not list
    from = LogEnd();
    Check(ClickReputation("effect on 'Bandits'") && LogHasSince(from, "ui: reputation: asked to show 'Bandits'") &&
              LineSince(from, "ui: reputation: page: ").find("'Bandits', 0.00, neutral, not in the save; ") == 0,
          "reputation: a click on what it does to the Bandits shows the Bandits (%s)", LogLastLine("ui: reputation: page: ").c_str());
    Check(LogLastLine("ui: reputation: list: ").find("3 factions, ") == 0, "reputation: the list has them now too");
    const std::string bribe = LogLastLine("ui: reputation: way 'Bribe': ");
    Check(bribe.find("open, +0.60: About 9,000 credits. Makes them friendly (0.60). At Beta Station (Beta), ") == 0, "reputation: Old Ferrin's bribe for the Bandits (%s)", bribe.c_str());
    from = LogEnd();
    Check(ClickReputation("way 'Bribe'") && LogHasSince(from, "ui: reputation: unfolded: 'Bribe', 1 place, 3 effects"), "reputation: the bribe unfolds");
    MovePointerTo(4.0f, 4.0f);
    SaveView(L"2o-reputation-bribe.png");

    // --- the bases lead to Stations
    from = LogEnd();
    Check(ClickReputation("place 'Beta Station'") && LogHasSince(from, "ui: showing tab 'Stations'") && LogHasSince(from, "ui: station tab: asked to show base 'Beta Station'"),
          "reputation: a click on the base shows it in Stations");
    from = LogEnd();
    Check(BringUp("Reputation") && LogLastLine("ui: reputation: page: ").find("'Bandits', ") == 0, "reputation: back on the page, the faction is still picked");

    // --- what the numbers rest on, at the page's end
    // Where the page has no scroll bar all of it is in sight, and it has said by now where its last line is.
    const bool atItsEnd = ScrollReputation(true, from) || LogHasSince(from, "ui: reputation: ground rules centre at ");
    from = LogEnd();
    Check(atItsEnd && ClickReputation("ground rules") && LogHasSince(from, "ui: reputation: ground rules unfolded"), "reputation: at the end the page says what its numbers rest on");
    ScrollReputation(true, from);
    MovePointerTo(4.0f, 4.0f);
    SaveView(L"2o-reputation-ground-rules.png");
    ClickReputation("ground rules");

    // --- sorting and looking for a name
    from = LogEnd();
    Check(ClickReputation("column 'Faction'") && LineSince(from, "ui: reputation: list: ").find("3 factions, sorted by name upwards, filter ''; the first: Alpha Navy") == 0,
          "reputation: a click on a heading sorts by it (%s)", LogLastLine("ui: reputation: list: ").c_str());
    Check(ClickReputation("column 'Change'") && LogLastLine("ui: reputation: list: ").find(exact ? "3 factions, sorted by change downwards, filter ''; the first: Alpha Police" : "3 factions, sorted by change downwards, ") == 0,
          "reputation: by change, the one that rose most comes first");
    Check(ClickReputation("column 'Standing'") && LogLastLine("ui: reputation: list: ").find("3 factions, sorted by standing upwards, ") == 0, "reputation: and back to the lowest first");
    if (LogLastPoint("ui: reputation: column 'Standing' centre at ", &x, &y)) {
        MovePointerTo(x, y);
        RenderFor(500);  // the pointer has to rest there for a while
        SaveView(L"2o-reputation-heading.png");
    }
    const size_t shown = LogEnd();
    Check(FilterFactions("POLICE") == 1 && LogLastLine("ui: reputation: page: ").find(exact ? "'Alpha Police', 0.65, friendly, +0.10 since the save before; " : "'Alpha Police', 0.65, friendly, ") == 0,
          "reputation: typing part of a name leaves that faction, and shows it");
    Check(LogLastLine("ui: reputation: way 'Bribe': ") == "closed: Not needed: a bribe lifts a standing to 0.60, and you are past that.", "reputation: a bribe for a friend is not needed");
    MovePointerTo(4.0f, 4.0f);
    SaveView(L"2o-reputation-friendly.png");
    from = LogEnd();
    ScrollReputation(false);
    const bool found = ScrollReputation(true) ? LogHasSince(from, "ui: reputation: hurdle about 'Alpha Navy' centre at ") : LogHasSince(shown, "ui: reputation: hurdle about 'Alpha Navy' centre at ");
    from = LogEnd();
    Check(found && ClickReputation("hurdle about 'Alpha Navy'") && LineSince(from, "ui: reputation: page: ").find("'Alpha Navy', ") == 0,
          "reputation: a click on what has to come first shows the faction it is about (%s)", LogLastLine("ui: reputation: page: ").c_str());
    Check(FilterFactions("POLICE") == 1, "reputation: and back to the Police");
    from = LogEnd();
    Check(FilterFactions("XYZ") == 0 && LogHasSince(from, "ui: reputation: no faction matches"), "reputation: a name nobody has leaves an empty list, and the page says so");
    SaveView(L"2o-reputation-no-match.png");
    Check(FilterFactions("") == 2, "reputation: emptying the box brings them all back");
}

// On a real install, with a player's own saves or the made-up ones (whose save lists the Navy and the Police).
void CheckReputationOnRealData(const Run& run, bool ownSaves)
{
    const int factions = LogLastNumber("ui: reputation: list: ");
    Check(factions >= (ownSaves ? 40 : 2), "reputation: every faction of the save is listed (%d)", factions);
    SaveView(L"2o-reputation.png");
    Check(!LogLastLine("ui: reputation: page: ").empty() && !LogLastLine("ui: reputation: chart: ").empty(), "reputation: one of them is shown, with its chart (%s)",
          LogLastLine("ui: reputation: page: ").c_str());
    float x = 0, y = 0;
    if (LogLastPoint("ui: reputation: chart's newest point centre at ", &x, &y)) {
        // The newest point is how things stand now, which the page says, after as long as the chart goes.
        const std::string page = LogLastLine("ui: reputation: page: "), chart = LogLastLine("ui: reputation: chart: ");
        const size_t name = page.find("', "), word = page.find(", ", name + 3), ends = page.find(", ", word + 2), over = chart.find(" over "), time = chart.find(", from ", over);
        const std::string expected = name == std::string::npos || ends == std::string::npos || time == std::string::npos
                                         ? std::string("(the page's line is not as it was)")
                                         : page.substr(name + 3, word - name - 3) + " " + page.substr(word + 2, ends - word - 2) + " after " + chart.substr(over + 6, time - over - 6);
        const size_t pointed = LogEnd();
        MovePointerTo(x, y);
        RenderFrames(4);
        const std::string said = LineSince(pointed, "ui: reputation: chart tooltip: ");
        Check(said.size() > expected.size() && said.compare(said.size() - expected.size(), expected.size(), expected) == 0,
              "reputation: pointing at the chart's newest point says how things stand now, and after how long (%s; the page: %s)", said.c_str(), expected.c_str());
        SaveView(L"2o-reputation-chart.png");
    }
    // By name: the Navy; and with the player's own saves somebody a bribe can be had for, and somebody nothing helps with.
    const auto show = [](const char* capitals, const char* name, const wchar_t* picture) {
        const int found = FilterFactions(capitals);
        const std::string page = LogLastLine("ui: reputation: page: ");
        Check(found >= 1 && page.find(name) == 1, "reputation: '%s' is found by name (%s)", name, page.c_str());
        MovePointerTo(4.0f, 4.0f);
        SaveView(picture);
        return page;
    };
    show("LIBERTY NAVY", "Liberty Navy'", L"2o-reputation-navy.png");
    Check(LogLastLine("ui: reputation: way 'Bribe': ") == "closed: Nobody sells a bribe for them.", "reputation: no navy can be bribed");
    if (ScrollReputation(true)) {
        MovePointerTo(4.0f, 4.0f);
        SaveView(L"2o-reputation-navy-below.png");
        ScrollReputation(false);
    }
    if (ownSaves) {
        show("JUNKERS", "Junkers'", L"2o-reputation-junkers.png");
        const size_t from = LogEnd();
        Check(ClickReputation("way 'Bribe'") && LogHasSince(from, "ui: reputation: unfolded: 'Bribe', "), "reputation: the Junkers' bribe unfolds (%s)",
              LogLastLine("ui: reputation: way 'Bribe': ").c_str());
        MovePointerTo(4.0f, 4.0f);
        SaveView(L"2o-reputation-junkers-unfolded.png");
        const std::string none = show("NOMADS", "Nomads'", L"2o-reputation-no-way.png");
        Check(none.find("By the game's files there is no way to raise it.") != std::string::npos, "reputation: where there is no way, the page says so");
        show("ORBITAL", "Orbital Spa and Cruise Lines'", L"2o-reputation-long-name.png");
    }
    Check(FilterFactions("") == factions, "reputation: emptying the box brings them all back");
    SaveView(L"2o-reputation-list.png");
    (void)run;
}

void CheckReputation(const Run& run)
{
    Check(WaitForLogSeconds("data: mentions: ", 20), "reputation: what the new pages need was read in the background");
    if (run.miniData)
        Check(LogHas("data: reputation: rules for 4 of 6 factions, 4 bribes and 3 offers of jobs at 3 bases, read in "),
              "reputation: the rules, the bribes and the jobs of the install were found");
    else
        Check(LogLastNumber("data: reputation: rules for ") > 40, "reputation: the install's rules were found (for %d factions)",
              LogLastNumber("data: reputation: rules for "));

    Check(ClickLogged("ui: tab 'Reputation'") && WaitForLog("ui: showing tab 'Reputation'", 10), "tabs: a click brings up Reputation");
    RenderFrames(6);
    if (run.miniData) {
        CheckReputationOnMiniData(run);
        if (!run.saveFrom.empty())
            CheckWhatIsAtStake(run);
    } else {
        CheckReputationOnRealData(run, LogLastNumber("ui: reputation: list: ") > 2);
    }
}
