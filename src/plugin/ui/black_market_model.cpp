#include "ui/black_market_model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "fldata/format.h"
#include "fldata/landing.h"

namespace tv::ui::smuggling {
namespace {

constexpr double kHullWorthAWord = 100.0;  // less than a tenth of the weakest hull a pilot can fly

const std::string& SystemName(const fl::Index& index, int system) { return index.systemNames[static_cast<size_t>(system)]; }
const std::string& BaseName(const fl::Index& index, int base) { return index.baseNames[static_cast<size_t>(base)]; }
const std::string& GoodName(const fl::Index& index, int good) { return index.goodNames[static_cast<size_t>(good)]; }

bool IsBase(const fl::Index& index, int base) { return base >= 0 && static_cast<size_t>(base) < index.universe.bases.size(); }
int SystemOf(const fl::Index& index, int base) { return index.universe.bases[static_cast<size_t>(base)].system; }

std::string Two(double standing)
{
    char text[32];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "%.2f", standing);
    return text;
}

std::string Jumps(int jumps) { return fl::FormatNumber(jumps) + (jumps == 1 ? " jump" : " jumps"); }
std::string Credits(double credits) { return fl::FormatNumber(credits) + (std::floor(credits) == 1.0 ? " credit" : " credits"); }


std::string LowerFirst(std::string text)
{
    if (!text.empty() && text[0] >= 'A' && text[0] <= 'Z')
        text[0] = static_cast<char>(text[0] - 'A' + 'a');
    return text;
}

// "The Alpha Navy", "An unknown faction": a sentence begins with them.
std::string UpperFirst(std::string text)
{
    if (!text.empty() && text[0] >= 'a' && text[0] <= 'z')
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    return text;
}

// "the Alpha Navy" of whoever owns a base; "" where that is nobody the index knows.
std::string OwnerOf(const fl::Index& index, int base)
{
    const int owner = index.baseOwner[static_cast<size_t>(base)];
    return owner < 0 ? std::string() : fl::TheFaction(index, owner);
}

// "about 8 km"; what is less than one is said so.
std::string AboutKm(double metres)
{
    return metres < 1000.0 ? "less than 1 km" : "about " + fl::FormatNumber(metres / 1000.0) + " km";
}

// As many as fit the hold and can be paid for.
int UnitsOf(const Asker& asker, int good, double price)
{
    return asker.broke ? 0 : fl::UnitsOf(asker.hold, asker.credits, asker.index->goodVolumes[static_cast<size_t>(good)], price);
}

bool Hostile(const Asker& asker, int base, double* standing)
{
    return asker.rules.pilot != nullptr && fl::StandingAt(*asker.index, *asker.rules.pilot, base, standing) && fl::AttitudeAt(*standing) == fl::Attitude::Hostile;
}
bool ClosedByStory(const Asker& asker, int base) { return asker.rules.pilot != nullptr && asker.rules.pilot->Closed(base); }

// An estimate, in as many digits as it is worth: "about 5,400".
std::string Roughly(double number)
{
    double step = 1.0;
    while (number / step >= 100.0)
        step *= 10.0;
    return "about " + fl::FormatNumber(std::floor(number / step + 0.5) * step);
}

// What to set the number of a way against: the hulls of the ships a pilot can own, as this install has them. Nothing if
// it does not say.
std::string HullsThereAre(const fl::GoodsData& goods)
{
    double weakest = 0.0, strongest = 0.0;
    for (const fl::Good& good : goods.goods) {
        const int ship = good.category == fl::GoodCategory::ShipHull ? goods.FindShip(good.ship) : -1;
        const double points = ship >= 0 ? goods.ships[static_cast<size_t>(ship)].hullPoints : 0.0;
        if (points <= 0.0)
            continue;
        weakest = strongest > 0.0 ? std::min(weakest, points) : points;
        strongest = std::max(strongest, points);
    }
    if (strongest <= 0.0)
        return {};
    return " The ships you can fly have hulls of " + fl::FormatNumber(weakest) + (strongest > weakest ? " to " + fl::FormatNumber(strongest) : "") + ".";
}

// What keeps a run between two bases from being flown: a base that is closed or whose owners are hostile.
void AddShutBases(const Asker& asker, int buyBase, int sellBase, std::vector<Phrase>* words)
{
    const fl::Index& index = *asker.index;
    if (asker.rules.pilot == nullptr)
        return;  // nobody is turned away, and where no ship can land no run ends
    for (const bool start : {true, false}) {
        const int base = start ? buyBase : sellBase;
        if (base < 0 || (start ? TakesIn(asker, base) : base == buyBase || TakesLoad(asker, base)))
            continue;
        const bool inside = asker.rules.pilot->base == base;  // and has to leave it to fetch the load
        const std::string noLanding = fl::WhyNoLanding(index, asker.rules.pilot, base, BaseName(index, base));
        if (!noLanding.empty())
            words->push_back({noLanding, Tone::Bad});  // where the run began: they were docked there, and have left
        if (ClosedByStory(asker, base))
            words->push_back({BaseName(index, base) + (inside ? " is closed by the story for now: once you have left, you cannot dock again."
                                                              : " is closed by the story for now: you cannot dock there."),
                              Tone::Bad});
        double standing = 0.0;
        if (Hostile(asker, base, &standing))
            words->push_back({BaseName(index, base) + (inside ? " turns you away once you have left: its owners, " : " turns you away: its owners, ") +
                                  OwnerOf(index, base) + ", are hostile to you (" + Two(standing) + ").",
                              Tone::Bad});
    }
}

const fl::Dealer* FindDealer(const std::vector<fl::Dealer>& dealers, int base)
{
    const auto found = std::find_if(dealers.begin(), dealers.end(), [base](const fl::Dealer& dealer) { return dealer.base == base; });
    return found == dealers.end() ? nullptr : &*found;
}

// Where the page of a good says to buy it: where the run that brings most begins, and without one at the cheapest base
// that sells it to this pilot.
int BuyAt(const fl::Contraband& contraband) { return contraband.sellBase >= 0 ? contraband.buyBase : contraband.cheapest; }

// Whether the owners of a base are outside the law and pay more for the good than it costs there.
bool IsFence(const fl::Contraband& contraband, const fl::Dealer& buyer)
{
    if (!buyer.unlawful || contraband.sellers.empty())
        return buyer.unlawful;
    const fl::Dealer* const seller = FindDealer(contraband.sellers, BuyAt(contraband));
    return buyer.price > (seller != nullptr ? *seller : contraband.sellers.front()).price;
}
size_t ClosedFences(const fl::Contraband& contraband)
{
    return static_cast<size_t>(std::count_if(contraband.buyers.begin(), contraband.buyers.end(), [&](const fl::Dealer& buyer) { return buyer.closed && IsFence(contraband, buyer); }));
}

// "No base you have been to", or "No base" where everything is shown.
std::string NoBase(const Asker& asker) { return asker.rules.known != nullptr ? "No base you have been to" : "No base"; }

// How a run fares by each of its ways. Those of which a part could not be read are neither here nor there.
struct Fares {
    std::vector<fl::WayChoice> pays, loses, unread;
};
Fares FaresOf(const fl::RunOffer& offer)
{
    Fares fares;
    for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest})
        if (const fl::Way& way = offer.run.By(kind); way.Found())
            (way.watch.notKnown > 0 ? fares.unread : fl::PaysBy(offer, kind) ? fares.pays : fares.loses).push_back(kind);
    return fares;
}
// "the shortest and the balanced way"
std::string WaysNamed(const std::vector<fl::WayChoice>& ways)
{
    std::vector<std::string> names;
    for (const fl::WayChoice way : ways)
        names.push_back("the " + LowerFirst(WayName(way)));
    return Listed(names) + " way";
}
std::string NotRead(const std::vector<fl::WayChoice>& ways)
{
    return ways.empty() ? "" : " Who patrols part of " + WaysNamed(ways) + " could not be read.";
}

}  // namespace

// --- who asks ------------------------------------------------------------------------------------------

bool Asker::WaysKnown() const { return patrols != nullptr && fl::PatrolsKnown(*patrols); }

Asker MakeAsker(const fl::Index& index, const fl::PatrolMap* patrols, const fl::Known* known, const fl::Situation* pilot, const fl::AskedPrices* asked)
{
    Asker asker;
    asker.index = &index;
    asker.patrols = patrols;
    asker.rules.known = known;
    asker.rules.asked = asked;
    asker.rules.pilot = pilot;
    if (pilot == nullptr)
        return asker;  // only the locks of a new game are known, long opened for most
    asker.rules.avoidLocked = true;
    asker.rules.closed = &pilot->closedJumps;
    if (pilot->hold > 0) {
        asker.hold = pilot->hold;
        asker.holdKnown = true;
    }
    // To the library 0 credits means that money is no object.
    asker.broke = pilot->money < 1.0;
    asker.credits = asker.broke ? 0.0 : pilot->money;
    if (pilot->system >= 0 && static_cast<size_t>(pilot->system) < index.systemNames.size() && (known == nullptr || known->System(pilot->system)))
        asker.from = pilot->system;
    return asker;
}

bool TakesIn(const Asker& asker, int base) { return fl::CanBuyAt(*asker.index, asker.rules.pilot, base); }
bool TakesLoad(const Asker& asker, int base) { return fl::LetsIn(*asker.index, asker.rules.pilot, base); }

int Carried(const Asker& asker, int good)
{
    if (asker.rules.pilot != nullptr)
        for (const fl::Situation::Load& load : asker.rules.pilot->cargo)
            if (load.good == good)
                return load.count;
    return 0;
}

// --- what there is to pick from ------------------------------------------------------------------------

Offers FindOffers(const Asker& asker)
{
    Offers offers;
    offers.goods = fl::FindContraband(*asker.index, asker.rules);
    if (!asker.WaysKnown() || asker.broke || offers.goods.empty())
        return offers;
    fl::RunQuery query;
    query.hold = asker.hold;
    query.credits = asker.credits;
    query.fromSystem = asker.from;
    query.limit = kMostRuns;
    offers.open = fl::BestRuns(*asker.index, *asker.patrols, asker.rules, query, &offers.closed);
    return offers;
}

const char* const kRunsOrder = "Best first, by estimate: point at one.";
const char* const kRunsOrderTip = "By what they bring for each jump on the average; those that lose come last, the smallest loss first. "
                                  "That is an estimate: point at a run for its own.";

std::string RunTip(const Asker& asker, const fl::RunOffer& offer)
{
    const fl::Way& way = offer.run.By(offer.judgedBy);
    if (!way.Found() || offer.units <= 0)
        return "";
    if (way.watch.notKnown > 0)
        return "What it brings on the average is not known: who patrols part of the way could not be read. In this list it stands as if that part were heavily watched.";
    const std::string by = " credits by " + WaysNamed({offer.judgedBy});
    if (!offer.WorthIt()) {
        const std::string unread = NotRead(FaresOf(offer).unread);
        return "On the average it loses " + Roughly(-offer.expected) + by + ", by estimate" + (unread.empty() ? ", and it pays by neither of the others" : "") +
               ": too many loads would be found." + unread;
    }
    const int approach = std::max(offer.approach, 0), jumps = approach + way.jumps;
    std::string text = "On the average it brings " + Roughly(offer.expected) + by + ", the loads you would lose counted in: an estimate.";
    if (jumps > 1)
        text += " That is " + Roughly(offer.expectedPerJump) + " for each of " + Jumps(jumps) +
                (approach > 0 ? ", " + fl::FormatNumber(approach) + " of them to where it starts." : ".");
    if (asker.from < 0)
        text += " The way to where it starts is not in it: where you are is not known.";
    return text;
}

std::vector<fl::Dealer> Fences(const fl::Contraband& contraband)
{
    std::vector<fl::Dealer> fences;
    for (const fl::Dealer& buyer : contraband.buyers)
        if (!buyer.closed && IsFence(contraband, buyer))
            fences.push_back(buyer);
    return fences;
}

std::string FencesHeading(const Asker& asker, const fl::Contraband& contraband)
{
    if (!smuggling::Fences(contraband).empty())  // the library has another of that name
        return contraband.sellers.empty() ? "Bases outside the law that buy it:" : "Bases outside the law that pay more than it costs:";
    const std::string nobody = asker.rules.known != nullptr ? "No base outside the law that you know" : "No base outside the law";
    if (const size_t closed = ClosedFences(contraband))
        return nobody + " pays for it now: the story has closed " + (closed == 1 ? "the one that would." : "the " + fl::FormatNumber(static_cast<double>(closed)) + " that would.");
    const bool any = std::any_of(contraband.buyers.begin(), contraband.buyers.end(), [](const fl::Dealer& buyer) { return buyer.unlawful; });
    return nobody + (any ? " pays more for it than it costs." : " pays for it.");
}

std::string FencesFoot(const fl::Contraband& contraband, size_t shown)
{
    const size_t all = smuggling::Fences(contraband).size(), closed = ClosedFences(contraband);
    std::string text;
    if (shown < all)
        text = fl::FormatNumber(static_cast<double>(all - shown)) + (all - shown == 1 ? " more pays no more than these." : " more pay no more than these.");
    if (all > 0 && closed > 0)
        text += (text.empty() ? "" : " ") + fl::FormatNumber(static_cast<double>(closed)) + (closed == 1 ? " is closed by the story for now." : " are closed by the story for now.");
    return text;
}

bool FindRun(const Asker& asker, int good, int buyBase, int sellBase, fl::RunOffer* out)
{
    const fl::Index& index = *asker.index;
    *out = fl::RunOffer();
    if (!IsBase(index, buyBase) || !IsBase(index, sellBase) || buyBase == sellBase)
        return false;
    fl::TradeRules rules = asker.rules;
    if (rules.pilot != nullptr)
        rules.begunAt = buyBase;  // they may be on their way with the load, and no longer docked there
    const std::vector<fl::Contraband> goods = fl::FindContraband(index, rules);
    const auto found = std::find_if(goods.begin(), goods.end(), [good](const fl::Contraband& one) { return one.good == good; });
    if (found == goods.end())
        return false;
    const fl::Dealer* const seller = FindDealer(found->sellers, buyBase);
    const fl::Dealer* const buyer = FindDealer(found->buyers, sellBase);
    const double space = index.goodVolumes[static_cast<size_t>(good)];
    if (seller == nullptr || buyer == nullptr || space <= 0.0)
        return false;

    // What follows is what the library does for each of the best runs.
    out->run.good = good;
    out->run.buyBase = buyBase;
    out->run.sellBase = sellBase;
    out->offer = {good, seller->price, buyer->price, (buyer->price - seller->price) / space};
    out->units = UnitsOf(asker, good, seller->price);
    out->cost = out->units * seller->price;
    out->profit = out->units * (buyer->price - seller->price);
    const fl::HopTable hops = fl::CountHops(index.universe, asker.rules.Travel());
    if (asker.from >= 0)
        out->approach = hops.Count(asker.from, SystemOf(index, buyBase));
    if (asker.WaysKnown()) {
        const fl::Exposure exposure(index, *asker.patrols, good, asker.rules.pilot);
        out->run = fl::WayFinder(index, exposure, asker.rules).Plan(buyBase, sellBase);
        fl::Weigh(out);
    }
    Asker after = asker;  // with what the run has brought
    const int carried = Carried(asker, good);
    if (carried > 0 && out->units == 0) {
        after.credits += carried * buyer->price;
        after.broke = false;
    } else if (after.credits > 0.0) {
        after.credits += out->profit;
    }
    if (!after.broke)
        fl::FindBackLoad(index, asker.rules, hops, asker.hold, after.credits, out);
    return true;
}

std::string WhyNotThis(const Asker& asker, const fl::Contraband& contraband)
{
    if (contraband.sellers.empty())
        return NoBase(asker) + " has it for sale.";
    bool willing = false, dearer = false, open = false;
    for (const fl::Dealer& seller : contraband.sellers) {
        if (seller.refusal.Any())
            continue;
        willing = true;
        const bool canStart = !seller.closed || TakesIn(asker, seller.base);
        for (const fl::Dealer& buyer : contraband.buyers) {
            if (buyer.base == seller.base || buyer.price <= seller.price)
                continue;
            dearer = true;
            open = open || (canStart && !buyer.closed);
        }
    }
    if (!willing)
        return "Nobody sells it to you yet: your level or your standing is too low.";
    if (!dearer)
        return NoBase(asker) + " pays more for it than it costs.";
    if (!open)
        return "No run with it can be flown for now: the story has closed a base that each of them needs.";
    if (contraband.sellBase < 0)
        return "You know no open way from where it is sold to where it brings more.";
    return "";
}

Ends WhereItPays(const Asker& asker, const fl::Contraband& contraband)
{
    Ends ends;
    ends.buyBase = BuyAt(contraband);
    // Both lists have the best first. For the end of a run a closed base is none, for its start only where the
    // pilot is not in it already.
    const auto shut = [&](const fl::Dealer& seller) { return seller.closed && !TakesIn(asker, seller.base); };
    const auto buyer = std::find_if(contraband.buyers.begin(), contraband.buyers.end(), [](const fl::Dealer& one) { return !one.closed; });
    if (contraband.sellBase >= 0)
        ends.sellBase = contraband.sellBase;
    else
        ends.sellBase = buyer != contraband.buyers.end() ? buyer->base : contraband.buyers.empty() ? -1 : contraband.buyers.front().base;
    AddShutBases(asker, ends.buyBase, ends.sellBase, &ends.words);

    // A better one that is closed is a reason to wait, if the pilot knows of it.
    const auto closedToo = [&](const fl::Dealer& one, const char* what) {
        ends.words.push_back({BaseName(*asker.index, one.base) + what + fl::FormatNumber(one.price) + ", but the story has closed it for now.", Tone::Dim});
    };
    const auto cheaper = std::find_if(contraband.sellers.begin(), contraband.sellers.end(), [&](const fl::Dealer& one) { return !one.refusal.Any() && shut(one); });
    const fl::Dealer* const buyAt = FindDealer(contraband.sellers, ends.buyBase);
    if (cheaper != contraband.sellers.end() && buyAt != nullptr && cheaper->price < buyAt->price)
        closedToo(*cheaper, " asks only ");
    const fl::Dealer* const sellAt = FindDealer(contraband.buyers, ends.sellBase);
    if (sellAt != nullptr && contraband.buyers.front().closed && contraband.buyers.front().price > sellAt->price)
        closedToo(contraband.buyers.front(), " would pay ");
    return ends;
}

Phrase WhyNoRuns(const Asker& asker, const Offers& offers)
{
    if (offers.goods.empty()) {
        if (asker.rules.known == nullptr)
            return {"No base trades in anything the law scans for.", Tone::Dim};
        if (asker.rules.pilot == nullptr)
            return {"No save game was found, so nothing counts as visited yet.", Tone::Dim};
        return {"No base you have been to trades in anything the law scans for.", Tone::Dim};
    }
    if (asker.patrols == nullptr)
        return {"Where the patrols fly is still being read.", Tone::Dim};
    if (!asker.WaysKnown())
        return {"No way can be judged: " + asker.patrols->warnings.front() + ".", Tone::Warning};
    if (asker.broke)
        return {"You have no credits to buy a load with.", Tone::Warning};
    if (!offers.open.empty()) {
        const auto known = [](const fl::RunOffer& run) { return FaresOf(run).unread.empty(); };
        if (std::any_of(offers.open.begin(), offers.open.end(), [](const fl::RunOffer& run) { return run.WorthIt(); }))
            return {};
        if (!std::all_of(offers.open.begin(), offers.open.end(), known))
            return {"None of these is known to pay: who patrols some of the ways could not be read.", Tone::Warning};
        return {"None of these is likely to pay, by any of the three ways: they are watched too closely for what the load costs.", Tone::Warning};
    }
    if (!offers.closed.empty()) {
        double standing = 0.0;
        const bool story = std::any_of(offers.closed.begin(), offers.closed.end(), [&](const fl::RunOffer& run) {
            return !Hostile(asker, run.run.buyBase, &standing) && !Hostile(asker, run.run.sellBase, &standing);
        });
        return {std::string("None: every run you know of needs a base that turns you away") + (story ? " or that the story has closed for now." : "."), Tone::Warning};
    }

    // No run at all. Each good may have its own reason; for those that have none it is the money, or
    // that there is no way to where it starts.
    std::string why;
    bool anyRun = false, affordable = false;
    for (const fl::Contraband& one : offers.goods) {
        const std::string reason = WhyNotThis(asker, one);
        if (!reason.empty()) {
            why += (why.empty() ? "" : " ") + GoodName(*asker.index, one.good) + ": " + LowerFirst(reason);
            continue;
        }
        anyRun = true;
        for (const fl::Dealer& seller : one.sellers)
            affordable = affordable || (!seller.refusal.Any() && UnitsOf(asker, one.good, seller.price) > 0);
    }
    if (anyRun && !affordable)
        return {"Your " + Credits(std::floor(asker.credits)) + " do not buy any of it.", Tone::Warning};
    if (anyRun)
        return {"You know no open way from where you are to where one starts.", Tone::Warning};
    return {why, Tone::Dim};
}

// --- in words ---------------------------------------------------------------------------------------------

std::string Listed(const std::vector<std::string>& names, size_t most)
{
    const size_t shown = std::min(names.size(), most);
    std::string text;
    for (size_t i = 0; i < shown; ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    if (shown < names.size())
        text += " and " + fl::FormatNumber(static_cast<double>(names.size() - shown)) + " more";
    return text;
}

std::vector<std::string> FactionNames(const fl::Index& index, const std::vector<int>& factions)
{
    std::vector<std::string> names;
    for (const int faction : factions) {
        const std::string name = fl::FactionInWords(index, faction);
        if (std::find(names.begin(), names.end(), name) == names.end())
            names.push_back(name);
    }
    return names;
}

const char* WayName(fl::WayChoice way)
{
    return way == fl::WayChoice::Shortest ? "Shortest" : way == fl::WayChoice::Quietest ? "Quietest" : "Balanced";
}

const char* LevelName(fl::WatchLevel level)
{
    switch (level) {
    case fl::WatchLevel::Quiet: return "quiet";
    case fl::WatchLevel::Watched: return "watched";
    case fl::WatchLevel::HeavilyWatched: return "heavily watched";
    case fl::WatchLevel::NotKnown: break;
    }
    return "not known";
}

Tone LevelTone(fl::WatchLevel level)
{
    return level == fl::WatchLevel::Quiet ? Tone::Good : level == fl::WatchLevel::HeavilyWatched ? Tone::Bad : Tone::Warning;
}

std::string AboutPatrols(double patrols)
{
    if (patrols < 0.05)
        return "none";
    if (patrols < 1.0)
        return "under 1";
    return "about " + fl::FormatNumber(patrols);
}

std::string AboutPatrols(const fl::Watch& watch)
{
    if (watch.notKnown == 0)
        return AboutPatrols(watch.Patrols());
    return watch.Patrols() < 1.0 ? "not known" : AboutPatrols(watch.Patrols()) + " or more";
}

std::string NobodyNear(const fl::Watch& watch)
{
    return watch.notKnown > 0 ? "Who patrols here could not be read." : "No patrol that looks for it comes near.";
}

std::string AboutHull(const fl::Way& way)
{
    const bool known = std::none_of(way.legs.begin(), way.legs.end(), [](const fl::WayLeg& leg) { return leg.flights.empty(); });
    if (way.hullDamage < kHullWorthAWord)
        return known ? "little" : "not known";
    return Roughly(way.hullDamage) + (known ? "" : " or more");
}

std::string WearLine(const fl::Way& way)
{
    const std::string about = AboutHull(way);
    if (about == "not known")
        return "Off the ship: not known.";
    if (way.hullDamage <= 0.0)
        return "";  // through nothing that takes anything
    return "Off the ship: " + about + ", by estimate" + (way.hullDamage < kHullWorthAWord ? "." : "; hull and equipment share it.");
}

std::vector<int> ScannedIn(const fl::Way& way)
{
    std::vector<int> systems;
    for (const fl::WayLeg& leg : way.legs) {
        const bool law = std::any_of(leg.seen.begin(), leg.seen.end(), [](const fl::WayLeg::Seen& seen) { return seen.who.lawful; });
        if (law && std::find(systems.begin(), systems.end(), leg.system) == systems.end())
            systems.push_back(leg.system);
    }
    return systems;
}

std::vector<Phrase> WhoLooks(const fl::Index& index, const fl::Contraband& contraband)
{
    std::vector<int> robbers;
    for (const int faction : contraband.robbedBy)
        if (index.factions.factions[static_cast<size_t>(faction)].legality == fl::Legality::Unlawful)
            robbers.push_back(faction);
    std::vector<Phrase> words;
    if (!contraband.outlawedBy.empty())
        words.push_back({"Scanned for by " + Listed(FactionNames(index, contraband.outlawedBy)) + ".", Tone::Warning});
    if (!robbers.empty())
        words.push_back({"Robbers want it for themselves: " + Listed(FactionNames(index, robbers)) + ".", Tone::Plain});
    return words;
}

std::vector<Phrase> RunWords(const Asker& asker, const fl::RunOffer& offer)
{
    const fl::Index& index = *asker.index;
    const fl::SmugglingRun& run = offer.run;
    const fl::Situation* const pilot = asker.rules.pilot;
    std::vector<Phrase> words;

    // A load that has been bought is what the run is about from then on, whatever is left in the purse.
    const int carried = Carried(asker, run.good);
    if (carried > 0)
        words.push_back({"In your hold: " + fl::FormatNumber(carried) + ". At " + BaseName(index, run.sellBase) + " they bring " +
                             fl::FormatNumber(carried * offer.offer.sellPrice) + ".",
                         Tone::Bright});
    if (offer.units > 0)
        words.push_back({"A load of " + fl::FormatNumber(offer.units) + " costs " + fl::FormatNumber(offer.cost) + ". If it gets through, it brings " +
                             fl::FormatNumber(offer.profit) + " profit.",
                         Tone::Bright});
    else if (carried > 0)
        ;  // no more can be paid for, and none need be
    else if (asker.broke)
        words.push_back({"One costs " + fl::FormatNumber(offer.offer.buyPrice) + ", and you have no credits.", Tone::Warning});
    else if (asker.credits > 0.0 && asker.credits < offer.offer.buyPrice)
        words.push_back({"One costs " + fl::FormatNumber(offer.offer.buyPrice) + ", and you have " + Credits(std::floor(asker.credits)) + ".", Tone::Warning});
    else
        words.push_back({"Your hold has no room for one.", Tone::Warning});
    if (!asker.holdKnown && offer.units > 0)
        words.push_back({"Counted for a hold of " + fl::FormatNumber(asker.hold) +
                             (pilot == nullptr ? " and any amount of money: no save game was read." : ": your ship is not known."),
                         Tone::Dim});

    // What stands in the way, before what is merely good to know.
    AddShutBases(asker, run.buyBase, run.sellBase, &words);
    const fl::MarketGood* const line = index.Offer(run.buyBase, run.good);
    if (pilot != nullptr && line != nullptr) {
        const fl::Refusal refusal = fl::CannotBuy(index, *pilot, run.buyBase, *line);
        if (refusal.level)
            words.push_back({"It is sold from level " + fl::FormatNumber(line->minLevel) + "; you are level " + fl::FormatNumber(pilot->rank) + ".", Tone::Bad});
        if (refusal.standing)
            words.push_back({"It is sold to those " + OwnerOf(index, run.buyBase) + " regard at least " + Two(line->minRep) + ".", Tone::Bad});
    }
    // The ways can cost the ship in different places: each by its own number. In three lines at the most, or what is
    // below drops out of a small window. What takes its share of the number is in the lessons, and where on the way it
    // comes about in LegWords.
    std::vector<std::string> deadly;
    bool same = true;
    size_t found = 0;
    for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest}) {
        const fl::Way& one = run.By(kind);
        found += one.Found() ? 1 : 0;
        if (one.hullDamage < fl::kHullToSpare)
            continue;
        same = same && AboutHull(one) == AboutHull(run.By(fl::WayChoice::Shortest));
        deadly.push_back("the " + LowerFirst(WayName(kind)) + " way (" + AboutHull(one) + ")");
    }
    if (!deadly.empty())
        words.push_back({"Radiation, a minefield or the like takes a lot off the ship on " +
                             (same && deadly.size() == found ? "every way (" + AboutHull(run.By(fl::WayChoice::Shortest)) + ")" : Listed(deadly)) +
                             ", by estimate.",
                         Tone::Warning});
    // Something is said where it does not pay by the balanced way, the one that is shown first: by which ways it loses,
    // and by which it pays after all. "On the average", because a way can be heavily watched and still pay by the sums.
    const Fares fares = FaresOf(offer);
    const bool another = !fares.pays.empty();
    const std::string pays = WaysNamed(fares.pays) + " it pays on the average, by estimate.";
    const fl::Way& way = offer.run.By(fl::WayChoice::Balanced);
    if (way.Found() && way.watch.notKnown > 0)
        words.push_back({std::string("Who patrols part of the ") + (another ? "balanced way" : "way") +
                             " could not be read: nobody can say how likely it is to get through." + (another ? " By " + pays : ""),
                         Tone::Warning});
    else if (offer.units > 0 && way.Found() && !fl::PaysBy(offer, fl::WayChoice::Balanced))
        words.push_back({"Likely to cost more than it brings by " + (!another && fares.unread.empty() ? "any of the three ways" : WaysNamed(fares.loses)) +
                             (another ? "; by " + pays : ": too closely watched for what the load costs.") + NotRead(fares.unread),
                         Tone::Warning});

    return words;
}

Phrase StartWords(const Asker& asker, const fl::RunOffer& offer)
{
    if (asker.rules.pilot != nullptr && asker.rules.pilot->base == offer.run.buyBase)
        return {"you are docked here", Tone::Dim};
    if (asker.from < 0)
        return {};
    if (offer.approach < 0)
        return {"no open way there that you know", Tone::Warning};
    return {offer.approach == 0 ? "in the system you are in" : Jumps(offer.approach) + " from you", Tone::Dim};
}

Phrase BackWords(const Asker& asker, const fl::RunOffer& offer)
{
    if (offer.backUnits <= 0)
        return {};
    return {"On the way back, within the law: " + fl::FormatNumber(offer.backUnits) + " " + GoodName(*asker.index, offer.back.good) + ", " +
                fl::FormatNumber(offer.backProfit) + " profit.",
            Tone::Plain};
}

std::vector<Phrase> LegWords(const Asker& asker, const fl::SmugglingRun& run, fl::WayChoice choice, size_t leg)
{
    std::vector<Phrase> words;
    const fl::Way& way = run.By(choice);
    if (leg >= way.legs.size())
        return words;
    const fl::Index& index = *asker.index;
    const fl::WayLeg& here = way.legs[leg];

    const auto toJump = [&index](int which) {
        const fl::Jump& jump = index.universe.jumps[static_cast<size_t>(which)];
        return std::string(jump.kind == fl::JumpKind::Gate ? "to the jump gate to " : jump.kind == fl::JumpKind::Hole ? "to the jump hole to " : "to the way through to ") +
               SystemName(index, jump.to);
    };
    const std::string end = here.leaveBy >= 0 ? toJump(here.leaveBy) : "down to " + BaseName(index, run.sellBase);
    // Another place of the system, where the way only turns.
    const auto toPlace = [&](int place) {
        const fl::PatrolMap& map = *asker.patrols;
        const fl::Known* const known = asker.rules.known;
        for (size_t j = 0; j < map.leaveAt.size(); ++j)
            if (index.universe.jumps[j].from == here.system && map.leaveAt[j] == place && (known == nullptr || known->Jump(static_cast<int>(j))))
                return toJump(static_cast<int>(j));
        for (size_t b = 0; b < map.baseAt.size(); ++b)
            if (index.universe.bases[b].system == here.system && map.baseAt[b] == place && (known == nullptr || known->Base(static_cast<int>(b))))
                return "to " + BaseName(index, static_cast<int>(b));
        return std::string("to a place on the way");
    };
    for (size_t i = 0; i < here.flights.size(); ++i) {
        const fl::WayLeg::Flight& flight = here.flights[i];
        const std::string open = AboutKm(flight.openMetres);
        std::string text = flight.straight ? "Past the trade lanes, " + open + " across open space, " : flight.laneMetres > 0.0 ? "By trade lane, with " + open + " of open space, "
                                                                                                                                : "No trade lane: " + open + " of open space, ";
        if (i > 0)
            text = "Then " + LowerFirst(text);
        words.push_back({text + (i + 1 < here.flights.size() ? toPlace(flight.to) + ", and turn there." : end + "."), Tone::Plain});
    }
    if (here.flights.empty())
        words.push_back({"On " + end + ". How far, and past whom, is not known: the game's files do not say where one end of it is.", Tone::Warning});
    if (here.danger)
        words.push_back({"The straight line runs through a star or a planet: fly round it.", Tone::Warning});
    // What it costs to get out of a cloud one is in, or into one where the way leads, cannot be flown round.
    const std::string round = here.danger ? ", and close round the star or planet" : "";  // so the number counts it
    if (here.hullAtEnds >= kHullWorthAWord)
        words.push_back({"Radiation, a minefield or the like lies around where the open flight begins or ends. Straight through it" + round +
                             ", that takes " + Roughly(here.hullAtEnds) + " off the ship at cruise speed, by estimate.",
                         here.hullAtEnds >= fl::kHullToSpare ? Tone::Warning : Tone::Plain});
    const double crossed = here.hullDamage - here.hullAtEnds;
    if (crossed >= fl::kHullToSpare)
        words.push_back({std::string(here.danger ? "It runs a long way through radiation, a minefield or the like as well: keep clear of that too."
                                                 : "The straight line runs a long way through radiation, a minefield or the like: fly round it.") +
                             " Straight through" + round + ", that takes " + Roughly(crossed) + " off the ship at cruise speed, by estimate.",
                         Tone::Warning});
    else if (crossed >= kHullWorthAWord)
        words.push_back({"Radiation, a minefield or the like on the way takes something off the ship.", Tone::Plain});

    // Those who do the same in the same places are said in one sentence, and each name once: the game
    // has two factions called Liberty Navy, and to a pilot they are one.
    struct Party {
        fl::Meeting meeting;
        bool lawful, begins, turns, laneEnds, open;
        std::vector<std::string> names;
    };
    std::vector<Party> parties;
    for (const fl::WayLeg::Seen& seen : here.seen) {
        const fl::Watcher& who = seen.who;
        if (seen.meeting == fl::Meeting::LeavesAlone)
            continue;  // of no matter to this pilot
        // An attack is an attack, whoever's it is.
        const bool lawful = seen.meeting == fl::Meeting::Scans && who.lawful;
        auto party = std::find_if(parties.begin(), parties.end(), [&](const Party& one) {
            return one.meeting == seen.meeting && one.lawful == lawful && one.begins == who.whereItBegins && one.turns == who.whereItTurns &&
                   one.laneEnds == who.atLaneEnds && one.open == who.inTheOpen;
        });
        if (party == parties.end())
            party = parties.insert(parties.end(), {seen.meeting, lawful, who.whereItBegins, who.whereItTurns, who.atLaneEnds, who.inTheOpen, {}});
        const std::string name = fl::TheFaction(index, who.faction);
        if (std::find(party->names.begin(), party->names.end(), name) == party->names.end())
            party->names.push_back(name);
    }
    for (const Party& party : parties) {
        std::vector<std::string> places;
        if (party.begins)
            places.push_back(leg == 0 ? "where you set out" : "where you arrive");
        if (party.turns)
            places.push_back("where you turn");
        if (party.laneEnds)
            places.push_back("at the ends of trade lanes");
        if (party.open)
            places.push_back("in open space");
        const std::string where = places.empty() ? std::string() : " " + Listed(places);
        const std::string who = UpperFirst(Listed(party.names));
        if (party.meeting == fl::Meeting::Attacks)
            words.push_back({who + " are hostile and attack" + where + ".", Tone::Bad});
        else if (party.lawful)
            words.push_back({who + " scan holds" + where + ".", Tone::Bad});
        else
            words.push_back({who + " are after it, and scan" + where + ".", Tone::Warning});
    }
    // Those who do not look for the good are on no path that is counted, and shoot all the same where they
    // are hostile: said here as it is said under whom to square.
    std::vector<std::string> enemies;
    for (const fl::ToSquare& one : way.toSquare) {
        if (!one.hostile || std::find(one.systems.begin(), one.systems.end(), here.system) == one.systems.end())
            continue;
        const std::string name = fl::TheFaction(index, one.faction);
        const bool named = std::any_of(parties.begin(), parties.end(), [&name](const Party& party) {
            return party.meeting == fl::Meeting::Attacks && std::find(party.names.begin(), party.names.end(), name) != party.names.end();
        });
        if (!named && std::find(enemies.begin(), enemies.end(), name) == enemies.end())
            enemies.push_back(name);
    }
    if (!enemies.empty()) {
        words.push_back({UpperFirst(Listed(enemies)) + " are hostile and fly in this system: they attack you where they meet you.", Tone::Warning});
    }
    if (here.watch.notKnown > 0 && !parties.empty())
        words.push_back({"Who else patrols here could not be read.", Tone::Warning});
    else if (parties.empty() && !here.flights.empty())
        words.push_back({NobodyNear(here.watch), here.watch.notKnown > 0 ? Tone::Warning : enemies.empty() ? Tone::Good : Tone::Plain});
    return words;
}

const char* const kBribesDoNotStopScans =
    "A bribe never stops the law's scans. It opens bases that turn you away, and keeps patrols from shooting at you.";

std::vector<Phrase> SquareWords(const Asker& asker, const fl::RunOffer& offer, const fl::ToSquare& one)
{
    const fl::Index& index = *asker.index;
    const int here = asker.rules.pilot != nullptr ? asker.rules.pilot->base : -1;
    std::vector<Phrase> words;

    std::vector<std::string> bases;
    if (one.ownsBuyBase)
        bases.push_back(BaseName(index, offer.run.buyBase));
    if (one.ownsSellBase && offer.run.sellBase != offer.run.buyBase)
        bases.push_back(BaseName(index, offer.run.sellBase));
    const bool inside = (one.ownsBuyBase && offer.run.buyBase == here) || (one.ownsSellBase && offer.run.sellBase == here);
    std::vector<std::string> where;
    for (const int system : one.systems)
        where.push_back(SystemName(index, system));
    const std::string in = where.empty() ? std::string() : " in " + Listed(where, 3);

    std::vector<std::string> closed;  // by the story, whatever the owners think
    for (const int base : {offer.run.buyBase, offer.run.sellBase})
        if ((base == offer.run.buyBase ? one.ownsBuyBase : one.ownsSellBase) && ClosedByStory(asker, base))
            closed.push_back(BaseName(index, base));

    std::string text;
    if (!bases.empty()) {
        text = Listed(bases) + (bases.size() == 1 ? " is theirs" : " are theirs");
        if (one.hostile)
            text += inside ? ", and they will not let you dock again once you leave." : ", and they turn you away.";
        else if (closed.empty())
            text += ", and they let you dock.";
        else
            text += ". The story has closed " + (closed.size() < bases.size() ? Listed(closed) : bases.size() == 1 ? "it" : "both") + " for now.";
    }
    const auto add = [&text](const std::string& sentence) { text += (text.empty() ? "" : " ") + sentence; };
    if (one.robs) {
        add((one.hostile ? "Hostile, outside the law, and after this cargo" : "Outside the law, and after this cargo") + in + ".");
        add("Above " + Two(one.needed) + " they leave you alone.");
    } else if (one.hostile) {
        const bool shoot = !where.empty();
        if (shoot)
            add("Their ships attack you" + in + ".");
        add(std::string(!bases.empty() && shoot ? "Both stop" : "That stops") + " above " + Two(one.needed) + ".");
    }
    if (one.wontSell)
        add("They sell it to those they regard at least " + Two(one.neededToBuy) + ".");
    if (one.hostile && !closed.empty())  // or a pilot pays for better terms and stands before a closed door
        add("But the story has closed " + Listed(closed) + " for now, whatever they think of you.");
    words.push_back({text, one.hostile ? Tone::Bad : one.robs || one.wontSell ? Tone::Warning : Tone::Plain});
    if (one.stillScans)
        words.push_back({one.hostile ? "On better terms they still scan for it." : "They scan for it, however well they regard you.", Tone::Dim});
    return words;
}

Phrase BribeWords(const fl::Index& index, const fl::RepPlan& plan)
{
    if (plan.faction < 0 || plan.bribe.state == fl::WayState::NotNeeded)
        return {};
    if (plan.bribe.state == fl::WayState::None)
        return {"Nobody sells a bribe for them.", Tone::Dim};
    if (plan.bribe.state == fl::WayState::NotFound || plan.bribe.places.empty())
        return {"Nobody you have met sells a bribe for them.", Tone::Dim};
    const fl::RepPlace& place = plan.bribe.places.front();
    std::string text = "A bribe for them is sold at " + BaseName(index, place.base) + " (" + SystemName(index, SystemOf(index, place.base)) + "), for about " +
                       fl::FormatNumber(place.cost) + " credits";
    for (const fl::Hurdle& hurdle : place.first)
        switch (hurdle.need) {
        case fl::Need::Credits: text += ", more than you have"; break;
        case fl::Need::OwnerNotHostile: text += ", which turns you away"; break;
        case fl::Need::ClosedByStory: text += ", which the story has closed for now"; break;
        case fl::Need::SellerWilling: text += ", by someone who does not deal with you yet"; break;
        case fl::Need::WayThere: text += ", with no open way there that you know"; break;
        default: break;  // about jobs
        }
    return {text + ".", place.Usable() ? Tone::Good : Tone::Dim};
}

std::vector<Lesson> HowItWorks(const fl::Index* index)
{
    char picks[96], comes[160];
    _snprintf_s(picks, sizeof(picks), _TRUNCATE, "%.1f km", fl::kScanSearchMetres / 1000.0);
    _snprintf_s(comes, sizeof(comes), _TRUNCATE, "%.0f m", fl::kScanMetres);
    return {
        {"What is contraband",
         {"Only what a lawful faction's patrols look for, and only to that faction. The patrols of any other let it pass.",
          "Every base that lists it buys it, whoever owns the base, as long as they let you dock."}},
        {"How a scan goes",
         {"Ships that fly along a patrol path look into holds, if their faction looks for what you carry. Convoys of freighters "
          "on the trade paths do so too. Ships travelling in trade lanes and ships that roam do not.",
          std::string("A patrol takes notice of you within ") + picks + " and has to come within " + comes + " to scan. The law says so first; robbers do not.",
          "Not every patrol that notices you scans you. Once one has let you pass, it does not ask again.",
          "What is found you have to drop, all of it, within " + fl::FormatNumber(fl::kDropSeconds) +
              " seconds. Your standing stays as it was. If you refuse, that patrol turns on you."}},
        {"How to get past",
         {"Nobody is scanned inside a trade lane. It is where you leave one, arrive or set out that patrols are near.",
          "The law patrols at most jump gates, and at few jump holes.",
          "Across open space, far from the lanes, there are fewer patrols, and it takes longer."}},
        {"What a bribe is good for",
         {kBribesDoNotStopScans,
          std::string("Robbers are different: above a standing of ") + Two(fl::kRobbersSpareAbove) + " they leave you and your cargo alone."}},
        {"How sure this is",
         {"It is worked out from the game's own files and has not been tried out in flight.",
          "Quiet, watched and heavily watched are estimates: good for telling one way from another, no promise.",
          "The number of patrols is more likely too high than too low: wherever a patrol can be, one is counted as being there.",
          "Where several groups fly the same path, the game draws one of them each time, each by its weight against the others. "
          "That is how they are counted here.",
          "Where the files could not be read it says so, and such a way is taken for a heavily watched one.",
          "What radiation, minefields and the like take off the ship is an estimate too: the time a straight line spends in them at cruise "
          "speed, by what the files say they do each second. Where a star or a planet is in the way, the way close round it is counted. "
          "A circle wide enough to stay out of the cloud as well costs less.",
          "For the hull alone the number is too high: mounted equipment takes its share, and wears as well. For the whole ship it can be "
          "too low: the time it takes to reach cruise speed, to dock and to jump is not counted." +
              (index != nullptr ? HullsThereAre(index->goods) : std::string()),
          "Nothing was found in the game's code by which a shield keeps any of it off; whether armour or a trade lane does is not known."}},
    };
}

// --- talk --------------------------------------------------------------------------------------------------

std::vector<Talk> TalkAbout(const Asker& asker, const fl::Lore& lore, const std::vector<fl::Mention>& mentions, int good, int reached)
{
    std::vector<Talk> talk;
    if (asker.index->resources == nullptr)
        return talk;
    for (const fl::Heard& heard : fl::HeardAbout(*asker.index, lore, mentions, good, asker.rules, reached)) {
        fl::Rumour rumour;
        rumour.ids = heard.text;
        std::string text = fl::RumourText(*asker.index->resources, rumour);
        const auto same = std::find_if(talk.begin(), talk.end(), [&text](const Talk& one) { return one.text == text; });
        if (same == talk.end()) {
            talk.push_back({std::move(text), {heard.base}, heard.faction, heard.standingNeeded, heard.standing, heard.told});
        } else if (heard.told == same->told && std::find(same->bases.begin(), same->bases.end(), heard.base) == same->bases.end()) {
            same->bases.push_back(heard.base);  // where it is told now, if it is anywhere
        }
    }
    return talk;
}

}  // namespace tv::ui::smuggling
