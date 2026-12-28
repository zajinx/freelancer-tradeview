// c3s-fable, check of the second round of fixes to standing and smuggling: the planner at the limits.
// Needs the install (FLHDE_DIR).
//
//   c3s_rep_ways_through_another_at_the_edges   the faction asked about at -1.00, a hair past the limit, at it, a
//                                               hair inside, at the hostile mark and beside it, and at the top;
//                                               the others at 0 and, a second time, at -1.00 as the story leaves
//                                               them. Each bribe through another faction worked out here by plain
//                                               arithmetic and compared; the order of the ways; the page's words
#include "testing.h"
#include "fulldata.h"

#include "fldata/ini_reader.h"
#include "fldata/repplan.h"
#include "fldata/reprules.h"
#include "ui/reputation_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {

namespace rep = tv::ui::rep;

size_t At(int i) { return static_cast<size_t>(i); }

double Clamp(double standing) { return std::min(0.9, std::max(-0.9, standing)); }

}  // namespace

TEST(c3s_rep_ways_through_another_at_the_edges)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    fl::RepRules rules;
    fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, &rules);
    const std::vector<std::string> names = rep::NamesApart(*index);
    const std::vector<fl::Faction>& factions = index->factions.factions;
    const int count = static_cast<int>(factions.size());

    int plans = 0, bribes = 0, wrongAfter = 0, wrongWorth = 0, outOfOrder = 0, worthless = 0, pastTheLeap = 0, leapUnsaid = 0, wrongFigure = 0, lawful = 0, lawUnsaid = 0,
        lawSaidOfOthers = 0, ownWrong = 0, promisedAtTheTop = 0;
    std::string first;
    const auto note = [&](const std::string& text) {
        if (first.empty())
            first = text;
    };
    for (const double others : {0.0, -1.0})
        for (const double standing : {-1.0, -0.9000001, -0.9, -0.8999999, -0.75, -0.6000001, -0.6, -0.5999999, 0.3, 0.8999999, 0.9, 1.0})
            for (int asked = 0; asked < count; ++asked) {
                fl::Situation pilot;
                pilot.closedJumps.assign(index->universe.jumps.size(), 0);
                pilot.closedBases.assign(index->universe.bases.size(), 0);
                pilot.system = index->universe.FindSystem("Li01");
                pilot.money = 1e9;
                if (others != 0.0)
                    for (const fl::Faction& faction : factions)
                        pilot.standing[fl::ToLower(faction.nickname)] = others;
                pilot.standing[fl::ToLower(factions[At(asked)].nickname)] = standing;
                fl::RepQuery query;
                query.faction = asked;
                query.pilot = &pilot;
                query.fights = query.detours = 100000;
                query.places = 1;
                const fl::RepPlan plan = fl::PlanStanding(*index, rules, query);
                const rep::Page page = rep::MakePage(*index, rules, names, pilot, nullptr, asked);
                ++plans;
                const std::string who = index->factionNames[At(asked)] + " at " + std::to_string(standing) + ", the others at " + std::to_string(others) + ": ";

                // At the top nothing is promised.
                if (standing >= 0.9 - 1e-9)
                    promisedAtTheTop += static_cast<int>(plan.detours.size()) + (plan.jobs.state == fl::WayState::Open || plan.jobs.state == fl::WayState::Blocked ? 1 : 0);

                // The faction's own bribe: to 0.60 from wherever it stands below that.
                if (plan.bribe.state == fl::WayState::Open || plan.bribe.state == fl::WayState::Blocked) {
                    if (standing >= 0.6 || plan.bribe.after != 0.6 || std::fabs(plan.bribe.Gain() - (0.6 - standing)) > 1e-12) {
                        ++ownWrong;
                        note(who + "its own bribe: after " + std::to_string(plan.bribe.after) + ", worth " + std::to_string(plan.bribe.Gain()));
                    }
                    const bool law = factions[At(asked)].legality == fl::Legality::Lawful;
                    const bool said = page.bribe.text.find("The law still scans your hold.") != std::string::npos;
                    lawful += law ? 1 : 0;
                    lawUnsaid += law && !said ? 1 : 0;
                    lawSaidOfOthers += !law && said ? 1 : 0;
                }

                for (size_t i = 0; i < plan.detours.size(); ++i) {
                    const fl::RepWay& way = plan.detours[i];
                    // Usable ones first; among equals the one that is worth more.
                    if (i + 1 < plan.detours.size()) {
                        const fl::RepWay& next = plan.detours[i + 1];
                        if (static_cast<int>(way.state) > static_cast<int>(next.state) || (way.state == next.state && way.Gain() < next.Gain() - 1e-7)) {
                            ++outOfOrder;
                            note(who + "way " + std::to_string(i) + " (" + std::to_string(way.Gain()) + ") stands before one worth " + std::to_string(next.Gain()));
                        }
                    }
                    worthless += way.Gain() < 1e-7 ? 1 : 0;
                    if (way.kind != fl::WayKind::Bribe)
                        continue;
                    ++bribes;
                    // By plain arithmetic: the bribe lifts `with` to 0.60; the faction asked about moves by that
                    // times its share, and no deed leaves a standing outside -0.90 to 0.90.
                    const double with = pilot.Standing(factions[At(way.with)].nickname);
                    const double by = std::max(0.0, 0.6 - with) * rules.effects[At(way.with)].ShareOf(asked);
                    const double after = Clamp(standing + by), worth = Clamp(Clamp(standing) + by) - Clamp(standing);
                    if (std::fabs(way.after - after) > 1e-9) {
                        ++wrongAfter;
                        note(who + "the bribe for " + index->factionNames[At(way.with)] + " leaves it at " + std::to_string(way.after) + ", by hand " + std::to_string(after));
                    }
                    if (std::fabs(way.Gain() - worth) > 1e-9) {
                        ++wrongWorth;
                        note(who + "the bribe for " + index->factionNames[At(way.with)] + " is valued " + std::to_string(way.Gain()) + ", by hand " + std::to_string(worth));
                    }
                    // The page's words for it.
                    if (i >= page.detours.size())
                        continue;
                    const rep::Way& words = page.detours[i];
                    if (words.with != way.with || words.kind != fl::WayKind::Bribe)
                        continue;  // the page cut its list elsewhere
                    const bool law = factions[At(way.with)].legality == fl::Legality::Lawful;
                    const bool said = words.text.find("The law still scans your hold.") != std::string::npos;
                    lawful += law ? 1 : 0;
                    lawUnsaid += law && !said ? 1 : 0;
                    lawSaidOfOthers += !law && said ? 1 : 0;
                    if (words.text.find("to " + rep::Points(after)) == std::string::npos) {
                        ++wrongFigure;
                        note(who + "\"" + words.text + "\" where it comes to " + rep::Points(after));
                    }
                    if (after - standing > worth + 1e-6) {
                        // The leap is more than the bribe is worth: the way back to the limit, which any deed brings.
                        ++pastTheLeap;
                        if (words.text.find("Any first deed does that") == std::string::npos || words.gain != rep::Signed(worth)) {
                            ++leapUnsaid;
                            note(who + "\"" + words.gain + "\", \"" + words.text + "\"");
                        }
                    }
                }
            }
    std::printf("    %d plans, %d bribes through another faction: %d leave the standing elsewhere than plain arithmetic does, %d are valued otherwise; %d pairs of ways out of "
                "order; %d ways worth nothing; %d leaps that hold the way back to the limit, %d of them not said; %d figures in the words differ; %d promises at the top; "
                "%d own bribes wrong; of %d bribes for the law %d without \"The law still scans your hold.\", and %d others with it\n",
                plans, bribes, wrongAfter, wrongWorth, outOfOrder, worthless, pastTheLeap, leapUnsaid, wrongFigure, promisedAtTheTop, ownWrong, lawful, lawUnsaid, lawSaidOfOthers);
    if (!first.empty())
        std::printf("      first: %s\n", first.c_str());
    CHECK(bribes > 0);
    CHECK(pastTheLeap > 0);
    CHECK(lawful > 0);
    CHECK_EQ(wrongAfter, 0);
    CHECK_EQ(wrongWorth, 0);
    CHECK_EQ(outOfOrder, 0);
    CHECK_EQ(worthless, 0);
    CHECK_EQ(leapUnsaid, 0);
    CHECK_EQ(wrongFigure, 0);
    CHECK_EQ(promisedAtTheTop, 0);
    CHECK_EQ(ownWrong, 0);
    CHECK_EQ(lawUnsaid, 0);
    CHECK_EQ(lawSaidOfOthers, 0);
}
