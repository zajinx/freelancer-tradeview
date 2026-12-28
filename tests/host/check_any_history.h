// What must hold for the history of any pilot, however many saves it was made of. Part of host.cpp; used by
// the checks of the Log page (check_map_log.h, check_history.h) and by the second start (check_second_start.h).
//
// With the ship's memory on, every save the test writes over the made-up autosave stays in the history. Its
// numbers then depend on which ones those were and on the order they were written in, so the checks that
// name exact numbers ask Run::ExactHistory first, and give way to these.
#pragma once

// The plugin's last line about it: "4 flights along 9 of 12 saves, 2 gone back on; 2 careers; made of ...".
struct History {
    std::string said;
    int flights = 0, along = 0, saves = 0, back = 0, careers = 0;
    bool parsed = false, fromMemory = false;
};

History LastHistory()
{
    History history;
    history.said = LogLastWord("data: history: ", '\r');
    history.parsed = sscanf(history.said.c_str(), "%d flight%*[s] along %d of %d save%*[s], %d gone back on; %d career", &history.flights, &history.along, &history.saves, &history.back,
                            &history.careers) == 5;
    history.fromMemory = history.said.find(", those remembered among them") != std::string::npos;
    return history;
}

// One line of the Log page's list: where from, where to, and when it was over.
struct Flown {
    std::string from, to, when, all;
};

// The flights the page has listed last, newest first. `which`: "flight" or "back flight".
std::vector<Flown> FlightsListed(const std::string& page, const std::string& which)
{
    std::vector<Flown> flights;
    for (int number = 1;; ++number) {
        const std::string start = "ui: log: " + which + " " + std::to_string(number) + ": ";
        const size_t at = page.find(start);
        if (at == std::string::npos)
            return flights;
        Flown flown;
        flown.all = page.substr(at + start.size(), page.find('\r', at) - at - start.size());
        for (char& letter : flown.all)
            letter = static_cast<char>(tolower(static_cast<unsigned char>(letter)));
        const size_t bar = flown.all.find(" | ");
        const std::string where = flown.all.substr(0, bar);
        flown.when = bar == std::string::npos ? std::string() : flown.all.substr(bar + 3, 16);
        const size_t arrow = where.find(" > ");
        flown.from = where.substr(0, arrow != std::string::npos ? arrow : where.find(" and back") != std::string::npos ? where.find(" and back") : where.find(", still there"));
        flown.to = arrow != std::string::npos ? where.substr(arrow + 3) : flown.from;
        flights.push_back(flown);
    }
}

// Every flight begins where the one before it ended, and none is over before the one before it.
bool IsAChain(const std::vector<Flown>& flights, std::string* problem)
{
    for (size_t i = 0; i + 1 < flights.size(); ++i)
        if (flights[i].from != flights[i + 1].to || flights[i].when < flights[i + 1].when) {
            *problem = "'" + flights[i + 1].all + "', and then '" + flights[i].all + "'";
            return false;
        }
    *problem = std::to_string(flights.size()) + " flights";
    return !flights.empty();
}

// The line at the Log page's foot, which has to be up: where the history comes from, how many saves tell of
// the career being played and since when, and whether there are others.
void CheckTheFoot(const Run& run, const char* part)
{
    const History history = LastHistory();
    const std::string foot = LogLastLine("ui: log: foot: ");
    const char* const words = history.fromMemory ? "From the ship's memory and the save games: %d save%*[s], back to %15[0-9-]." : "From %d save game%*[s], back to %15[0-9-].";
    int saves = 0;
    char since[16] = "";
    const bool told = sscanf(foot.c_str(), words, &saves, since) == 2;
    const std::string others = " There are saves of " + std::to_string(history.careers) + " careers; this is the one being played.";
    Check(told && history.fromMemory == run.remember && strlen(since) == 10 && (!run.miniData || strcmp(since, "2026-12-25") == 0), "%s: the foot says where the history comes from, and since when (%s)",
          part, foot.c_str());
    Check(history.careers == 1 ? saves == history.saves && foot.find("careers") == std::string::npos
                               : saves >= history.along && saves < history.saves && foot.find(others) != std::string::npos,
          "%s: it counts the saves of the career being played, and says whether there are others (%d; %s)", part, saves, history.said.c_str());

    // It is on the screen: the letters are there, all of them inside the window.
    float left = 0, top = 0, right = 0, bottom = 0;
    const bool placed = sscanf(LogLastLine("ui: log: foot from ").c_str(), "%f, %f to %f, %f", &left, &top, &right, &bottom) == 4;
    const RECT window = InsideTheWindow();
    Image shot;
    Capture(&shot);
    int letters = 0;
    for (int y = static_cast<int>(top); placed && y < static_cast<int>(bottom); ++y)
        for (int x = static_cast<int>(left); x < static_cast<int>(right); ++x)
            letters += ChannelDiff(PixelAt(shot, static_cast<float>(x), static_cast<float>(y)), PixelAt(shot, left - 2.0f, top)) > 60;
    Check(placed && left >= static_cast<float>(window.left) && right <= static_cast<float>(window.right) && top > static_cast<float>(window.top) && bottom <= static_cast<float>(window.bottom) &&
              letters > static_cast<int>(foot.size()) * 8,
          "%s: and it is on the screen, inside the window (%.0f, %.0f to %.0f, %.0f; %d pixels of letters for %d of them)", part, left, top, right, bottom, letters,
          static_cast<int>(foot.size()));
}

// The chart's points, one after the other, by pointing at them from the newest back: what it says of each.
std::vector<std::string> PointAtTheChart(int most)
{
    std::vector<std::string> said;
    float x = 0, y = 0, left = 0;
    if (!LogLastPoint("ui: log: chart's newest point centre at ", &x, &y) || sscanf(LogLastLine("ui: log: chart begins at ").c_str(), "%f", &left) != 1)
        return said;
    for (float at = x; at >= left - 2.0f && static_cast<int>(said.size()) < most; at -= 3.0f) {
        const size_t before = LogEnd();
        MovePointerTo(at, y);
        RenderFrames(2);
        if (LogHasSince(before, "ui: log: chart: pointing at "))
            said.push_back(LogLastLine("ui: log: chart: pointing at "));
    }
    return said;
}
