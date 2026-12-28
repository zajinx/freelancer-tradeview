// c3q-fable: Trade Routes, a route picked in the list one way and 'Round trip' ticked after it. The row with the
// same load out stays lit and now tells the trip there and back; the strip under the table goes on telling the trip
// one way (trade_routes_tab.cpp: SameRoute, l. 436, looks at the load out only; KeepPick, l. 510, keeps the pick
// "as it was picked"). This test FAILS as the page stands: it is there to show the finding.
#include "testing.h"

#include <cstdio>
#include <string>
#include <vector>

#include "page_window.h"
#include "plugin/ui/ui_common.h"

namespace {

using namespace pages;

// The parts of a line "a | b | c".
std::vector<std::string> Parts(const std::string& line)
{
    std::vector<std::string> parts;
    size_t from = 0;
    for (size_t at = line.find(" | "); at != std::string::npos; at = line.find(" | ", from)) {
        parts.push_back(line.substr(from, at - from));
        from = at + 3;
    }
    parts.push_back(line.substr(from));
    return parts;
}

// What the page has last told the log about the picked route: the words of the strip's line of profit.
std::string StripsProfit()
{
    const std::vector<std::string>& lines = stand_ins::Logged();
    for (size_t i = lines.size(); i-- > 0;)
        for (const char* const start : {"ui: route says: Profit ", "ui: route says: Together: profit "})
            if (lines[i].rfind(start, 0) == 0)
                return lines[i].substr(std::string("ui: route says: ").size());
    return "(no such line)";
}

}  // namespace

TEST(c3q_fable_routes_the_strip_tells_the_trip_that_the_lit_row_tells)
{
    const Player player = Now("four-systems.fl");
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.known = window.frame.visited = &player.known;
    window.Draw();
    CHECK(window.Click("ui: route row 1"));
    window.Draw();
    const std::vector<std::string> oneWay = Parts(Said("ui: route listed as picked | "));
    const std::string stripOneWay = StripsProfit();
    CHECK_EQ(oneWay.size(), static_cast<size_t>(9));  // good, from, price, to, price, units, jumps, profit, a jump
    if (oneWay.size() != 9)
        return;
    // One way the strip and the lit row tell the same trip.
    CHECK(Has(stripOneWay, "Profit " + oneWay[7] + " over " + oneWay[6] + " jump"));

    float x = 0.0f, y = 0.0f;
    CHECK(Window::PlaceOf("ui: 'Round trip' box", &x, &y));
    stand_ins::Logged().clear();  // what is said from here on is said of the list of round trips
    window.ClickAt(x, y);
    window.Draw();
    CHECK(Has(Said("ui: trade routes: "), "round trips"));
    struct Untick {  // the page keeps what is ticked, from one window to the next
        Window& window;
        float x, y;
        ~Untick() { window.ClickAt(x, y); }
    } untick{window, x, y};
    CHECK(Said("ui: route kept: ") != "(no such line)");
    const std::vector<std::string> both = Parts(Said("ui: route listed as picked | "));
    // The strip's words are told to the log again only when they change.
    const std::string strip = StripsProfit() == "(no such line)" ? stripOneWay : StripsProfit();
    CHECK_EQ(both.size(), static_cast<size_t>(9));
    if (both.size() != 9)
        return;
    // The same load out is still lit...
    CHECK_EQ(both[0], oneWay[0]);
    CHECK_EQ(both[1], oneWay[1]);
    CHECK_EQ(both[3], oneWay[3]);
    // ...and tells another trip than before: there and back.
    CHECK(both[6] != oneWay[6]);
    std::printf("    the lit row one way: %s jumps, profit %s, %s a jump\n    the lit row with 'Round trip': %s jumps, profit %s, %s a jump\n    the strip under it: %s\n",
                oneWay[6].c_str(), oneWay[7].c_str(), oneWay[8].c_str(), both[6].c_str(), both[7].c_str(), both[8].c_str(), strip.c_str());
    // The finding: the strip does not tell the trip of the row it belongs to, and does not say that it tells another.
    CHECK(Has(strip, " over " + both[6] + " jump"));
}
