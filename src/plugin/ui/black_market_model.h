// What the Black Market page works out and says, without anything of how it is drawn, so that it can
// be tested on its own: which goods and runs there are to pick from, why there may be none, and a
// run, its ways, whom to be on better terms with and what people say, in words.
//
// Every number comes from the library (fldata/contraband.h, exposure.h, smuggle.h, repplan.h). How
// watched something is, is an estimate there, and is never given in per cent here.
#pragma once

#include <string>
#include <vector>

#include "fldata/contraband.h"
#include "fldata/repplan.h"
#include "fldata/risk.h"
#include "fldata/smuggle.h"

namespace tv::ui::smuggling {

// How a piece of text is meant; the page has a colour for each.
enum class Tone { Plain, Dim, Bright, Good, Warning, Bad };
struct Phrase {
    std::string text;
    Tone tone = Tone::Plain;
};

// --- who asks ----------------------------------------------------------------------------------------

constexpr int kUsualHold = 100;  // for a pilot whose ship is not known: what Trade Routes starts with too

// Keeps pointers to all it was made from.
struct Asker {
    const fl::Index* index = nullptr;
    const fl::PatrolMap* patrols = nullptr;  // null: not read yet
    fl::TradeRules rules;                    // those Trade Routes starts with; no pilot without a save game
    int hold = kUsualHold;
    bool holdKnown = false;
    double credits = 0.0;  // 0: no limit, because nobody's purse is known
    bool broke = false;    // it is known, and there is nothing in it
    int from = -1;         // the system the pilot is in

    bool WaysKnown() const;  // somebody can say how watched a way is
};
// `asked`: Frame::asked.
Asker MakeAsker(const fl::Index& index, const fl::PatrolMap* patrols, const fl::Known* known, const fl::Situation* pilot,
                const fl::AskedPrices* asked = nullptr);

// Whether a run can begin at a base: it lets this pilot in, or the pilot is docked there now, whatever leads there.
bool TakesIn(const Asker& asker, int base);
// Whether a run can end there. A base that is hostile, or closed by the story, takes nobody back who has left
// it, and the load of a run has to be fetched: that the pilot is docked there now changes nothing.
bool TakesLoad(const Asker& asker, int base);

// How many of a good are in the pilot's hold.
int Carried(const Asker& asker, int good);

// --- what there is to pick from -----------------------------------------------------------------------

constexpr size_t kMostRuns = 10;  // in each of the two lists

struct Offers {
    std::vector<fl::Contraband> goods;
    std::vector<fl::RunOffer> open;    // can be flown as things are, best first
    std::vector<fl::RunOffer> closed;  // need a base that does not let the pilot in now, best first
};
Offers FindOffers(const Asker& asker);
// What the order of those lists goes by, which is not the number that stands out in a row: to be said once
// above them, where there is more than one run to be in any order, in a line; in full at the pointer on that line. And
// what that comes to for one run, by the way it is judged by (fl::RunOffer::judgedBy).
extern const char* const kRunsOrder;
extern const char* const kRunsOrderTip;
std::string RunTip(const Asker& asker, const fl::RunOffer& offer);

// The bases of owners outside the law that pay more for the good than it costs where WhereItPays says to buy
// it, dearest first. (fl::Fences leaves out those that sell it too, but a run may well end at one.) Not those
// the story has closed.
std::vector<fl::Dealer> Fences(const fl::Contraband& contraband);
// What stands above that list, or in its place where it is empty; and below it where only so many of it are
// shown. The foot may be empty.
std::string FencesHeading(const Asker& asker, const fl::Contraband& contraband);
std::string FencesFoot(const fl::Contraband& contraband, size_t shown);

// One particular run, whether or not it is among the best. False if it cannot be: the good is not
// traded that way, no ship can land where it ends, or one of the bases is not known to the pilot. Its ways may
// still be none. Where it begins is not asked for a landing: the pilot may have been docked there, and have left.
bool FindRun(const Asker& asker, int good, int buyBase, int sellBase, fl::RunOffer* out);

// Why there is nothing in Offers::open, or nothing in it that is worth the risk. Empty if there is.
Phrase WhyNoRuns(const Asker& asker, const Offers& offers);
// Why there is no run at all with this good.
std::string WhyNotThis(const Asker& asker, const fl::Contraband& contraband);

// The two bases the page of a good names: the ends of the run that brings most; where there is none the
// cheapest base that sells it to this pilot and the dearest that buys it, of those the story has not closed
// (the cheapest and the dearest of all where there are no such). -1 where nobody deals in it. The words say
// what stands in the way there, and which base would be better if the story had not closed it.
struct Ends {
    int buyBase = -1, sellBase = -1;
    std::vector<Phrase> words;
};
Ends WhereItPays(const Asker& asker, const fl::Contraband& contraband);

// --- in words -----------------------------------------------------------------------------------------

// "A", "A and B", "A, B and C"; `most` names at the most, and then "and 3 more".
std::string Listed(const std::vector<std::string>& names, size_t most = 99);
// The factions' names, each name once: the game has two factions called Liberty Navy.
std::vector<std::string> FactionNames(const fl::Index& index, const std::vector<int>& factions);

const char* WayName(fl::WayChoice way);          // "Shortest"
const char* LevelName(fl::WatchLevel level);     // "heavily watched"
Tone LevelTone(fl::WatchLevel level);
std::string AboutPatrols(double patrols);        // "none", "under 1", "about 5"
std::string AboutPatrols(const fl::Watch& watch);  // the same, and "not known", "about 5 or more"
// For a way, or a part of one, on which nobody who looks for the good is known to be.
std::string NobodyNear(const fl::Watch& watch);
// What radiation and the like take off the ship on a way, flown straight at cruise speed: "little", "about 5,400",
// "about 5,400 or more", "not known". An estimate, and for hull and mounted equipment together: the hull alone loses
// less. So never to be shown as the hull's; WearLine is the same as a line that says what it is, and empty for a way
// known to go through nothing that takes anything.
std::string AboutHull(const fl::Way& way);
std::string WearLine(const fl::Way& way);
// The systems of a way in which the law looks for the good.
std::vector<int> ScannedIn(const fl::Way& way);

// Who looks for the good: by law, and to have it for themselves. Those the files say nothing about
// are left out.
std::vector<Phrase> WhoLooks(const fl::Index& index, const fl::Contraband& contraband);

// "A load of 11 costs 8,910. If it gets through, it brings 7,590 profit." and what stands in the
// way: a base that turns the pilot away or is closed, a way that can cost the ship, a risk that is not worth
// it or not known.
std::vector<Phrase> RunWords(const Asker& asker, const fl::RunOffer& offer);
// How far it is to where the run starts: "3 jumps from you". Empty where nobody knows where the pilot is.
Phrase StartWords(const Asker& asker, const fl::RunOffer& offer);
// What to carry on the way back. Empty if nothing pays.
Phrase BackWords(const Asker& asker, const fl::RunOffer& offer);
// One system of a way: how to fly through it, and who is there and what they do.
std::vector<Phrase> LegWords(const Asker& asker, const fl::SmugglingRun& run, fl::WayChoice choice, size_t leg);

// Said once above those to square things with.
extern const char* const kBribesDoNotStopScans;
// Why it matters what this faction thinks of the pilot, and from which standing on it no longer does.
std::vector<Phrase> SquareWords(const Asker& asker, const fl::RunOffer& offer, const fl::ToSquare& one);
// Whether money helps, as far as the pilot knows. Empty if the plan is.
Phrase BribeWords(const fl::Index& index, const fl::RepPlan& plan);

// How smuggling works: a heading and what there is to say under it.
struct Lesson {
    const char* title;
    std::vector<std::string> points;
};
// With the index the last of them names the hulls of this install's ships, to set the numbers of the ways against.
std::vector<Lesson> HowItWorks(const fl::Index* index = nullptr);

// --- talk -----------------------------------------------------------------------------------------------

// One rumour, with everyone who tells it.
struct Talk {
    std::string text;
    std::vector<int> bases;       // where, each once; of one told now, only where it is
    int faction = -1;             // the first teller's
    double needed = 0.0, standing = 0.0;
    bool told = true;             // the pilot would be told now
};
// What there is to hear about a good, what the pilot would be told now first; nothing from further
// on in the story than `reached`.
std::vector<Talk> TalkAbout(const Asker& asker, const fl::Lore& lore, const std::vector<fl::Mention>& mentions, int good, int reached);

}  // namespace tv::ui::smuggling
