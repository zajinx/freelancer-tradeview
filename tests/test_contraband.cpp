// Which goods the law forbids, who deals in them, and what is said about them. On the made-up
// install under tests/fixtures/smuggle; the talk is the mini install's, which has texts.
#include "testing.h"
#include "fixture_install.h"
#include "fixtures/smuggle/install.h"

#include "fldata/contraband.h"

using namespace smuggle_install;

namespace {

const fl::Contraband* Find(const std::vector<fl::Contraband>& list, const char* good)
{
    for (const fl::Contraband& one : list)
        if (one.good == Good(good))
            return &one;
    return nullptr;
}

const fl::Dealer* At(const std::vector<fl::Dealer>& dealers, const char* base)
{
    for (const fl::Dealer& dealer : dealers)
        if (dealer.base == Base(base))
            return &dealer;
    return nullptr;
}

fl::Situation Pilot(int rank)
{
    fl::Situation pilot;
    pilot.rank = rank;
    return pilot;
}

// The spice of the made-up install under these rules; an empty one if it is not in the list.
fl::Contraband Spice(const fl::TradeRules& rules = {})
{
    const std::vector<fl::Contraband> list = fl::FindContraband(Made(), rules);
    const fl::Contraband* spice = Find(list, "commodity_spice");
    CHECK(spice != nullptr);
    return spice != nullptr ? *spice : fl::Contraband();
}

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        built = fl::BuildIndex(MiniExe(), &index, &error);
        CHECK(built);
    }
    return index;
}

const fl::Lore& MiniLore()
{
    static fl::Lore lore;
    static bool loaded = false;
    if (!loaded) {
        fl::LoadLore(Mini().files.dataDir, &lore);
        loaded = true;
    }
    return lore;
}

}  // namespace

TEST(contraband_is_what_a_lawful_faction_scans_for)
{
    CHECK(fl::Outlawed(Made(), Good("commodity_spice")));
    CHECK(fl::Outlawed(Made(), Good("commodity_relics")));
    CHECK(!fl::Outlawed(Made(), Good("commodity_ore")));  // only robbers want it
    CHECK(!fl::Outlawed(Made(), Good("commodity_grain")));
    CHECK(!fl::Outlawed(Made(), -1));
    CHECK(!fl::Outlawed(Made(), 9999));

    const std::vector<fl::Contraband> list = fl::FindContraband(Made(), {});
    CHECK_EQ(list.size(), size_t(2));
    if (list.size() == 2) {  // spice brings 420 for a unit of hold space, relics 150
        CHECK_EQ(list[0].good, Good("commodity_spice"));
        CHECK_EQ(list[1].good, Good("commodity_relics"));
    }
}

TEST(contraband_names_who_outlaws_it_and_who_robs_it)
{
    const fl::Contraband spice = Spice();
    CHECK_EQ(spice.outlawedBy.size(), size_t(2));
    if (spice.outlawedBy.size() == 2) {
        CHECK_EQ(spice.outlawedBy[0], Faction("law_n_grp"));  // the keener one
        CHECK_EQ(spice.outlawedBy[1], Faction("law_p_grp"));
    }
    CHECK(spice.robbedBy.size() == 1 && spice.robbedBy[0] == Faction("fc_rob_grp"));
}

TEST(contraband_lists_dealers_by_price)
{
    const fl::Contraband spice = Spice();
    CHECK_EQ(spice.sellers.size(), size_t(2));
    CHECK_EQ(spice.buyers.size(), size_t(4));
    if (spice.sellers.size() != 2 || spice.buyers.size() != 4)
        return;
    CHECK_EQ(spice.sellers[0].base, Base("Sa01_02_Base"));
    CHECK_NEAR(spice.sellers[0].price, 80.0, 1e-9);
    CHECK_EQ(spice.sellers[1].base, Base("Sa01_01_Base"));
    CHECK_EQ(spice.buyers[0].base, Base("Sd01_01_Base"));
    CHECK_NEAR(spice.buyers[0].price, 500.0, 1e-9);
    CHECK_EQ(spice.buyers[0].owner, Faction("law_n_grp"));
    CHECK(!spice.buyers[0].unlawful && !spice.buyers[0].sells);
    CHECK_EQ(spice.buyers[1].base, Base("Sf01_01_Base"));
    CHECK(spice.buyers[1].unlawful);
    CHECK(spice.buyers[2].sells && spice.buyers[3].sells);
}

TEST(contraband_compares_with_the_best_lawful_good_on_the_same_run)
{
    // For a pilot who may not buy at the cheaper base.
    const fl::Situation pilot = Pilot(1);
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::Contraband spice = Spice(rules);
    CHECK_EQ(spice.buyBase, Base("Sa01_01_Base"));
    CHECK_EQ(spice.sellBase, Base("Sd01_01_Base"));
    CHECK_EQ(spice.jumps, 2);
    CHECK_NEAR(spice.offer.marginPerSpace, 400.0, 1e-9);
    CHECK_EQ(spice.lawful.good, Good("commodity_grain"));
    CHECK_NEAR(spice.lawful.marginPerSpace, 30.0, 1e-9);

    const std::vector<fl::Contraband> list = fl::FindContraband(Made(), rules);
    const fl::Contraband* relics = Find(list, "commodity_relics");
    CHECK(relics != nullptr);
    if (relics == nullptr)
        return;
    CHECK_NEAR(relics->offer.buyPrice, 100.0, 1e-9);
    CHECK_NEAR(relics->offer.sellPrice, 400.0, 1e-9);
    CHECK_NEAR(relics->offer.marginPerSpace, 150.0, 1e-9);  // each takes two units
    CHECK_EQ(relics->lawful.good, -1);  // nothing lawful is for sale there
}

TEST(contraband_says_what_a_pilot_is_short_of)
{
    fl::Situation pilot = Pilot(5);
    pilot.standing["fc_den_grp"] = 0.1;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::Contraband refused = Spice(rules);
    const fl::Dealer* seller = At(refused.sellers, "Sa01_02_Base");
    CHECK(seller != nullptr && !seller->refusal.level && seller->refusal.standing && seller->canDock);
    CHECK_EQ(refused.buyBase, Base("Sa01_01_Base"));

    pilot.standing["fc_den_grp"] = 0.4;
    const fl::Contraband allowed = Spice(rules);
    CHECK_EQ(allowed.buyBase, Base("Sa01_02_Base"));
    CHECK_NEAR(allowed.offer.marginPerSpace, 420.0, 1e-9);
}

TEST(contraband_skips_hostile_bases_only_when_told_to)
{
    fl::Situation pilot = Pilot(1);
    pilot.standing["law_n_grp"] = -0.8;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::Contraband all = Spice(rules);
    CHECK_EQ(all.sellBase, Base("Sd01_01_Base"));
    const fl::Dealer* buyer = At(all.buyers, "Sd01_01_Base");
    CHECK(buyer != nullptr && !buyer->canDock);
    CHECK(buyer != nullptr && buyer->standing == -0.8);

    rules.skipHostile = true;
    const fl::Contraband skipped = Spice(rules);
    CHECK_EQ(skipped.sellBase, Base("Sf01_01_Base"));
    CHECK(At(skipped.buyers, "Sd01_01_Base") != nullptr);  // still listed, with what is wrong with it
}

TEST(contraband_a_base_the_story_has_closed_lets_nobody_in)
{
    fl::Situation pilot = Pilot(1);
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    pilot.closedBases[static_cast<size_t>(Base("Sd01_01_Base"))] = 1;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    const fl::Contraband all = Spice(rules);
    const fl::Dealer* buyer = At(all.buyers, "Sd01_01_Base");
    CHECK(buyer != nullptr && buyer->closed && !buyer->canDock);
    const fl::Dealer* other = At(all.buyers, "Sf01_01_Base");
    CHECK(other != nullptr && !other->closed && other->canDock);
    // So the run that brings most does not go there, whatever is to be left out: nobody could fly it.
    CHECK_EQ(all.sellBase, Base("Sf01_01_Base"));
    rules.skipHostile = true;
    CHECK_EQ(Spice(rules).sellBase, Base("Sf01_01_Base"));

    // Nor does it begin at a closed one, unless the pilot is docked there now.
    rules.skipHostile = false;
    const int first = Spice(rules).buyBase;
    pilot.closedBases[static_cast<size_t>(first)] = 1;
    CHECK(Spice(rules).buyBase != first);
    pilot.base = first;
    CHECK_EQ(Spice(rules).buyBase, first);
}

TEST(contraband_the_base_one_is_docked_at_takes_back_nobody_it_would_turn_away)
{
    const int here = Base("Sd01_01_Base"), other = Base("Sf01_01_Base"), spice = Good("commodity_spice");
    fl::Situation pilot = Pilot(1);
    pilot.base = here;
    pilot.closedBases.assign(Made().universe.bases.size(), 0);
    for (const bool story : {false, true}) {
        pilot.standing.clear();
        pilot.closedBases[static_cast<size_t>(here)] = 0;
        CHECK(fl::LetsIn(Made(), &pilot, here) && fl::CanBuyAt(Made(), &pilot, here));
        if (story)
            pilot.closedBases[static_cast<size_t>(here)] = 1;
        else
            pilot.standing["law_n_grp"] = -0.7;  // theirs
        pilot.cargo = {{spice, 3}};  // they can sell these here; the next load has to be fetched all the same
        CHECK(!fl::LetsIn(Made(), &pilot, here));
        CHECK(fl::CanBuyAt(Made(), &pilot, here));
        pilot.cargo.clear();
        CHECK(fl::LetsIn(Made(), &pilot, other));
    }
    CHECK(fl::LetsIn(Made(), nullptr, here) && fl::CanBuyAt(Made(), nullptr, here));
}

TEST(contraband_keeps_to_what_the_pilot_knows)
{
    fl::Known known;
    known.systems.assign(Made().universe.systems.size(), 1);
    known.bases.assign(Made().universe.bases.size(), 1);
    known.jumps.assign(Made().universe.jumps.size(), 1);
    known.bases[static_cast<size_t>(Base("Sd01_01_Base"))] = 0;
    known.bases[static_cast<size_t>(Base("Sa01_02_Base"))] = 0;
    fl::TradeRules rules;
    rules.known = &known;
    const std::vector<fl::Contraband> list = fl::FindContraband(Made(), rules);
    CHECK_EQ(list.size(), size_t(1));  // nobody they know deals in relics
    CHECK_EQ(Spice(rules).sellBase, Base("Sf01_01_Base"));

    // Everything known but no connection: dealers, and no run between systems.
    known.jumps.assign(Made().universe.jumps.size(), 0);
    const fl::Contraband stuck = Spice(rules);
    CHECK_EQ(stuck.sellBase, -1);
    CHECK_EQ(stuck.offer.good, -1);
    CHECK_EQ(stuck.buyers.size(), size_t(2));
}

TEST(contraband_leaves_out_bases_that_are_nowhere)
{
    // Sf01_09_Base pays nine times the price and has no object in space.
    CHECK(At(Spice().buyers, "Sf01_09_Base") == nullptr);
    CHECK_EQ(Spice().sellBase, Base("Sd01_01_Base"));
    CHECK(fl::LawfulCargo(Made(), {}, Base("Sd01_01_Base"), Base("Sf01_09_Base")).empty());
}

TEST(contraband_offers_lawful_cargo_for_the_way_back)
{
    const std::vector<fl::CargoOffer> back = fl::LawfulCargo(Made(), {}, Base("Sd01_01_Base"), Base("Sa01_01_Base"));
    CHECK_EQ(back.size(), size_t(1));
    if (!back.empty()) {
        CHECK_EQ(back[0].good, Good("commodity_ore"));
        CHECK_NEAR(back[0].buyPrice, 50.0, 1e-9);
        CHECK_NEAR(back[0].sellPrice, 100.0, 1e-9);
        CHECK_NEAR(back[0].marginPerSpace, 50.0, 1e-9);
    }
    // Never the contraband itself.
    for (const fl::CargoOffer& offer : fl::LawfulCargo(Made(), {}, Base("Sa01_01_Base"), Base("Sd01_01_Base")))
        CHECK(!fl::Outlawed(Made(), offer.good));
    CHECK(fl::LawfulCargo(Made(), {}, -1, Base("Sa01_01_Base")).empty());
}

TEST(contraband_fences_are_outside_the_law_and_only_buy)
{
    const std::vector<fl::Dealer> fences = fl::Fences(Spice());
    CHECK_EQ(fences.size(), size_t(1));
    if (!fences.empty())
        CHECK_EQ(fences[0].base, Base("Sf01_01_Base"));
}

TEST(contraband_names_are_matched_as_words)
{
    CHECK(fl::Names("They found cardamine aboard.", "Cardamine"));
    CHECK(fl::Names("CARDAMINE", "Cardamine"));
    CHECK(fl::Names("Alien artifacts, they say", "Artifacts"));
    CHECK(fl::Names("He sold me an artifact.", "Artifacts"));
    CHECK(!fl::Names("artifactual evidence", "Artifacts"));
    CHECK(!fl::Names("the goldsmith of Golden", "Gold"));
    CHECK(fl::Names("no, gold", "Gold"));
    CHECK(fl::Names("goldsmiths want gold", "Gold"));  // the first hit is no word, the second is
    CHECK(!fl::Names("gold", ""));
    CHECK(!fl::Names("", "Gold"));
}

TEST(contraband_talk_is_what_is_on_show_at_bases_the_pilot_knows)
{
    const fl::Index& index = Mini();
    const int gold = index.goods.FindGood("commodity_gold");
    const std::vector<fl::Mention> mentions = fl::FindMentions(index, MiniLore(), {gold});
    CHECK(!mentions.empty());
    for (const fl::Mention& mention : mentions) {
        CHECK_EQ(mention.good, gold);
        CHECK(mention.base >= 0);
    }

    // The rumour about gold is told at Aa01_01_Base throughout the story.
    fl::TradeRules rules;
    const std::vector<fl::Heard> heard = fl::HeardAbout(index, MiniLore(), mentions, gold, rules, -1);
    CHECK_EQ(heard.size(), size_t(1));
    if (heard.size() == 1) {
        CHECK_EQ(heard[0].base, index.universe.FindBase("Aa01_01_Base"));
        CHECK(heard[0].told);
    }
    fl::Known nowhere;
    nowhere.systems.assign(index.universe.systems.size(), 0);
    nowhere.bases.assign(index.universe.bases.size(), 0);
    nowhere.jumps.assign(index.universe.jumps.size(), 0);
    rules.known = &nowhere;
    CHECK(fl::HeardAbout(index, MiniLore(), mentions, gold, rules, -1).empty());
    CHECK(fl::HeardAbout(index, MiniLore(), mentions, index.goods.FindGood("commodity_water"), {}, -1).empty());
}

TEST(contraband_talk_depends_on_the_story_and_on_standing)
{
    // A base of the made-up install where somebody tells the mini install's text about gold in one
    // stretch of the story only, and only to those his faction likes.
    const fl::Index& index = Mini();
    const int gold = index.goods.FindGood("commodity_gold");
    fl::Lore lore;
    lore.bases.resize(1);
    lore.bases[0].base = "Aa01_01_Base";
    fl::Rumour rumour;
    rumour.ids = 131092;
    rumour.faction = "li_n_grp";
    rumour.standingNeeded = 2;
    rumour.from = "mission_02_loaded";
    rumour.to = "mission_04_loaded";
    lore.bases[0].rumours.push_back(rumour);
    const std::vector<fl::Mention> mentions = fl::FindMentions(index, lore, {gold});
    CHECK_EQ(mentions.size(), size_t(1));

    fl::Situation pilot;
    pilot.standing["li_n_grp"] = 0.39;
    fl::TradeRules rules;
    rules.pilot = &pilot;
    CHECK(fl::HeardAbout(index, lore, mentions, gold, rules, fl::StoryPoint("mission_01a_loaded")).empty());
    const std::vector<fl::Heard> cool = fl::HeardAbout(index, lore, mentions, gold, rules, fl::StoryPoint("mission_03_loaded"));
    CHECK_EQ(cool.size(), size_t(1));
    if (cool.size() == 1) {
        CHECK_NEAR(cool[0].standingNeeded, 0.4, 1e-9);
        CHECK_NEAR(cool[0].standing, 0.39, 1e-9);
        CHECK_EQ(cool[0].faction, index.factions.Find("li_n_grp"));
        CHECK(!cool[0].told);
    }
    pilot.standing["li_n_grp"] = 0.4;
    const std::vector<fl::Heard> warm = fl::HeardAbout(index, lore, mentions, gold, rules, fl::StoryPoint("mission_03_loaded"));
    CHECK(warm.size() == 1 && warm[0].told);
}
