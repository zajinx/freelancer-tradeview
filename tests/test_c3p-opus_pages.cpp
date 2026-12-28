// From the last check of Black Market and Reputation: three things that were on the page and that no test would have missed
// had they gone from it, for the checks read them in the log; and a base closed to the pilot that was marked by its colour
// alone. See page_window.h for how a page is drawn here.
#include "testing.h"

#include <cstdio>
#include <string>
#include <vector>

#include "fixtures/smuggle/install.h"
#include "fldata/reprules.h"
#include "page_window.h"

namespace {

using namespace pages;

// What the model knows of spice in the made-up install of the smuggling tests, for that pilot.
fl::Contraband Spice(const fl::Situation& pilot, const fl::PatrolMap& map)
{
    for (const fl::Contraband& one : sm::FindOffers(sm::MakeAsker(smuggle_install::Made(), &map, nullptr, &pilot)).goods)
        if (one.good == smuggle_install::Good("commodity_spice"))
            return one;
    return fl::Contraband();
}

}  // namespace

// What a bribe costs and does, and for the law's side that it does not stop the scans, stands there without anything
// being folded open.
TEST(c3p_opus_reputation_says_that_the_law_still_scans_without_unfolding)
{
    static fl::RepRules rules;
    fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &rules);
    Player player = Now("log-last.fl");
    player.pilot.standing["li_p_grp"] = 0.0;
    Window window(ui::DrawReputation, 800.0f, 900.0f);
    window.frame.pilot = &player.pilot;
    window.frame.repRules = &rules;
    window.Draw();
    window.frame.shared->showFaction = Mini().factions.Find("li_p_grp");
    const std::string text = Flat(window.Draw());
    CHECK(Has(Said("ui: reputation: way 'Bribe': "), "The law still scans your hold."));  // there is one to be had
    CHECK(Has(text, "The law still scans your hold."));
    CHECK(Has(text, " credits. Makes them friendly (0.60)."));
    CHECK(!Has(Said("ui: reputation: unfolded: "), "'Bribe'"));
}

// Part of the way unread and somebody on it hostile: at least so many, and the name of the part says so.
TEST(c3p_opus_black_market_so_many_to_square_and_maybe_more)
{
    const fl::PatrolMap map = Unread(MiniPatrols(), "Bb01");
    const Player player = Now("log-last.fl");
    for (const fl::PatrolMap* const patrols : {&MiniPatrols(), &map}) {
        Window window(ui::DrawBlackMarket, 800.0f, 600.0f);
        window.frame.known = window.frame.visited = &player.known;
        window.frame.pilot = &player.pilot;
        window.frame.patrols = patrols;
        window.Draw();
        CHECK(window.Click("ui: black market: row 'Planet Alpha > Beta Station'"));
        const std::string text = Flat(window.Draw());
        CHECK(Has(text, patrols == &map ? "Whom to square (1+)" : "Whom to square (1)"));
    }
}

// The question mark in the Scan column is drawn, not only written into the log.
TEST(c3p_opus_trade_routes_the_question_mark_is_there)
{
    fl::PatrolMap map = MiniPatrols();
    for (fl::SystemPatrols& system : map.systems)
        for (fl::PatrolStretch& stretch : system.stretches)
            stretch.flownBy.clear();
    map = Unread(map, "Bb01");
    fl::Index index = Mini();
    const int gold = index.goods.FindGood("commodity_gold");
    for (fl::BaseMarket& market : index.markets.bases)
        for (size_t i = market.goods.size(); i-- > 0;)
            if (market.goods[i].good != gold)
                market.goods.erase(market.goods.begin() + static_cast<ptrdiff_t>(i));
    const Player player = Now("four-systems.fl");
    Window window(ui::DrawTradeRoutes, 1000.0f, 600.0f);
    window.frame.index = &index;
    window.frame.known = window.frame.visited = &player.known;
    window.Draw();
    window.frame.patrols = &map;
    window.Draw();
    float x = 0.0f, y = 0.0f;
    CHECK(Window::PlaceOf("ui: first route's scan mark (not known)", &x, &y));
    CHECK_EQ(ColoursIn(x - 8.0f, y - 8.0f, x + 8.0f, y + 8.0f), std::string("dim"));
}

// A base outside the law that would buy and does not let the pilot in: the good's page has to say so in words, not
// only in the colour of its name. Of one the pilot is docked at, it says that this holds once they have left.
TEST(c3p_opus_black_market_a_fence_that_turns_one_away_has_a_word_with_it)
{
    using smuggle_install::Made;
    static fl::PatrolMap map;
    fl::LoadPatrols(Made(), &map);
    const int fence = smuggle_install::Base("Sf01_01_Base");
    const int owner = Made().baseOwner[static_cast<size_t>(fence)];
    fl::Situation pilot;
    pilot.hold = 10;
    pilot.money = 10000.0;
    pilot.rank = 1;
    pilot.closedJumps.assign(Made().universe.jumps.size(), 0);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    const std::string words = "turns you away";
    enum { kNobodyHostile, kHostile, kDockedThere, kCases };
    std::string text[kCases];
    for (int i = 0; i < kCases; ++i) {
        if (i == kHostile)
            pilot.standing[Made().factions.factions[static_cast<size_t>(owner)].nickname] = -0.8;
        if (i == kDockedThere)
            pilot.base = fence;
        Window window(ui::DrawBlackMarket, 800.0f, 1400.0f);
        window.frame.index = &Made();
        window.frame.patrols = &map;
        window.frame.pilot = &pilot;
        window.Draw();
        CHECK(window.Click("ui: black market: row '" + Made().goodNames[static_cast<size_t>(smuggle_install::Good("commodity_spice"))] + "'"));
        text[i] = Flat(window.Draw());
        const size_t at = text[i].find("--- Fences");
        text[i] = text[i].substr(at == std::string::npos ? 0 : at, text[i].find("--- What people say") - at);
        std::printf("    %s: %s\n", i == kHostile ? "its owners hostile" : i == kDockedThere ? "and the pilot docked there" : "nobody hostile", text[i].c_str());
        CHECK(Has(text[i], "outside the law that pay"));  // it is still listed
    }
    const auto times = [&](const std::string& all) {
        int count = 0;
        for (size_t at = all.find(words); at != std::string::npos; at = all.find(words, at + 1))
            ++count;
        return count;
    };
    CHECK_EQ(times(text[kNobodyHostile]), 0);
    int theirs = 0;  // of those listed, how many are that owner's
    for (const fl::Dealer& one : sm::Fences(Spice(pilot, map)))
        theirs += Made().baseOwner[static_cast<size_t>(one.base)] == owner;
    CHECK(theirs > 0);
    CHECK_EQ(times(text[kHostile]), theirs);
    CHECK(!Has(text[kHostile], "once you have left"));
    CHECK_EQ(times(text[kDockedThere]), theirs);
    CHECK(Has(text[kDockedThere], words + " once you have left"));
}
