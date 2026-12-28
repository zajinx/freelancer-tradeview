// How the bases' owners regard the pilot, and what that keeps the pilot from buying.
#include "testing.h"
#include "fixture_install.h"
#include "fixture_saves.h"

#include "fldata/access.h"

namespace {

const fl::Index& Mini()
{
    static fl::Index index;
    static bool loaded = false;
    if (!loaded) {
        std::string error;
        loaded = fl::BuildIndex(MiniExe(), &index, &error);
        CHECK(loaded);
    }
    return index;
}

// The docked pilot of the fixtures: level 16, -0.87294 with li_n_grp, li_p_grp not listed.
fl::Situation Docked()
{
    fl::Pilot pilot;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / "pilot-docked.fl", &pilot, &error));
    return fl::MakeSituation(Mini(), pilot);
}

fl::MarketGood Line(int level, double standing)
{
    fl::MarketGood line;
    line.good = 0;
    line.minLevel = level;
    line.minRep = standing;
    return line;
}

}  // namespace

TEST(attitude_turns_at_six_tenths_either_way)
{
    CHECK(fl::AttitudeAt(-1.0) == fl::Attitude::Hostile);
    CHECK(fl::AttitudeAt(-0.6) == fl::Attitude::Hostile);
    CHECK(fl::AttitudeAt(-0.59) == fl::Attitude::Neutral);
    CHECK(fl::AttitudeAt(0.0) == fl::Attitude::Neutral);
    CHECK(fl::AttitudeAt(0.59) == fl::Attitude::Neutral);
    CHECK(fl::AttitudeAt(0.6) == fl::Attitude::Friendly);
    CHECK(fl::AttitudeAt(1.0) == fl::Attitude::Friendly);
}

TEST(standing_at_a_base_is_the_standing_with_its_owners)
{
    const fl::Index& index = Mini();
    const fl::Situation pilot = Docked();
    double standing = 9.0;
    CHECK(fl::StandingAt(index, pilot, index.universe.FindBase("Aa01_01_Base"), &standing));  // li_n_grp
    CHECK_EQ(standing, -0.87294);
    CHECK(fl::StandingAt(index, pilot, index.universe.FindBase("Bb01_01_Base"), &standing));  // li_p_grp: not in the save
    CHECK_EQ(standing, 0.0);
}

TEST(standing_at_a_base_nobody_owns_is_not_known)
{
    const fl::Index& index = Mini();
    const fl::Situation pilot = Docked();
    double standing = 9.0;
    CHECK(!fl::StandingAt(index, pilot, index.universe.FindBase("Cc01_01_Base"), &standing));
    CHECK_EQ(standing, 0.0);
    CHECK(!fl::StandingAt(index, pilot, -1, &standing));
    CHECK(!fl::StandingAt(index, pilot, 9999, &standing));
}

TEST(a_market_line_above_the_pilots_level_cannot_be_bought)
{
    const fl::Index& index = Mini();
    const fl::Situation pilot = Docked();
    const int base = index.universe.FindBase("Bb01_01_Base");
    CHECK(!fl::CannotBuy(index, pilot, base, Line(16, -1.0)).Any());
    const fl::Refusal refusal = fl::CannotBuy(index, pilot, base, Line(17, -1.0));
    CHECK(refusal.level);
    CHECK(!refusal.standing);
    CHECK(refusal.Any());
}

TEST(a_market_line_that_asks_for_better_standing_cannot_be_bought)
{
    const fl::Index& index = Mini();
    const fl::Situation pilot = Docked();
    const int hostile = index.universe.FindBase("Aa01_01_Base");  // -0.87294 there
    CHECK(fl::CannotBuy(index, pilot, hostile, Line(0, -0.5)).standing);
    CHECK(!fl::CannotBuy(index, pilot, hostile, Line(0, -0.5)).level);
    CHECK(!fl::CannotBuy(index, pilot, hostile, Line(0, -0.9)).Any());
    // -1 is how the files say "no standing asked for".
    CHECK(!fl::CannotBuy(index, pilot, hostile, Line(0, -1.0)).Any());
    const int neutral = index.universe.FindBase("Bb01_01_Base");  // 0 there
    CHECK(fl::CannotBuy(index, pilot, neutral, Line(0, 0.3)).standing);
    CHECK(!fl::CannotBuy(index, pilot, neutral, Line(0, 0.0)).Any());
}

TEST(where_the_owners_are_not_known_standing_refuses_nothing)
{
    const fl::Index& index = Mini();
    const fl::Situation pilot = Docked();
    const int base = index.universe.FindBase("Cc01_01_Base");
    CHECK(!fl::CannotBuy(index, pilot, base, Line(0, 0.3)).Any());
    CHECK(fl::CannotBuy(index, pilot, base, Line(17, 0.3)).level);
}
