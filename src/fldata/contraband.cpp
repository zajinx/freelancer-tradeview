#include "contraband.h"

#include <algorithm>
#include <unordered_map>

#include "ini_reader.h"
#include "landing.h"

namespace fl {
namespace {

const std::string& NameOf(const std::vector<std::string>& names, int i) { return names[static_cast<size_t>(i)]; }

bool Lawful(const Index& index, int faction)
{
    return index.factions.factions[static_cast<size_t>(faction)].legality == Legality::Lawful;
}

bool UsableBase(const Index& index, const TradeRules& rules, int base)
{
    return base >= 0 && static_cast<size_t>(base) < index.universe.bases.size() && (rules.known == nullptr || rules.known->Base(base));
}

// A base to trade at: one the pilot can get into. Some of the game's bases have a market and no dock for their ship.
bool TradingBase(const Index& index, const TradeRules& rules, int base)
{
    return UsableBase(index, rules, base) && CanLand(index, rules.pilot, base);
}
// One to buy at: the pilot may be in it already, however they got there.
bool BuyingBase(const Index& index, const TradeRules& rules, int base)
{
    return TradingBase(index, rules, base) ||
           (UsableBase(index, rules, base) && (base == rules.begunAt || (rules.pilot != nullptr && base == rules.pilot->base)));
}

// How much hold space one unit takes; something that takes none is not cargo.
double SpaceOf(const Index& index, int good) { return index.goodVolumes[static_cast<size_t>(good)]; }

Dealer MakeDealer(const Index& index, const TradeRules& rules, int base, const MarketGood& line)
{
    Dealer dealer;
    dealer.base = base;
    dealer.price = PriceNow(index, rules.asked, base, line.good);
    dealer.sells = line.sells;
    dealer.owner = index.baseOwner[static_cast<size_t>(base)];
    dealer.unlawful = dealer.owner >= 0 &&
                      index.factions.factions[static_cast<size_t>(dealer.owner)].legality == Legality::Unlawful;
    if (rules.pilot != nullptr) {
        StandingAt(index, *rules.pilot, base, &dealer.standing);
        dealer.canDock = LetsIn(index, rules.pilot, base);
        dealer.closed = rules.pilot->Closed(base);
        if (line.sells)
            dealer.refusal = CannotBuy(index, *rules.pilot, base, line);
    }
    return dealer;
}

// The run that brings most for the hold space, among those there is a way for. Owners who are hostile can be
// squared; a base the story has closed lets nobody in, whatever they do.
void PickRun(const Index& index, const TradeRules& rules, const HopTable& hops, Contraband* contraband)
{
    const double space = SpaceOf(index, contraband->good);
    if (space <= 0.0)
        return;
    const std::vector<Base>& bases = index.universe.bases;
    for (const Dealer& seller : contraband->sellers) {
        if (seller.refusal.Any() || ((seller.closed || rules.skipHostile) && !CanBuyAt(index, rules.pilot, seller.base)))
            continue;
        for (const Dealer& buyer : contraband->buyers) {
            const double margin = (buyer.price - seller.price) / space;
            if (buyer.base == seller.base || margin <= 0.0 || buyer.closed || (rules.skipHostile && !buyer.canDock))
                continue;
            const int jumps = hops.Count(bases[static_cast<size_t>(seller.base)].system, bases[static_cast<size_t>(buyer.base)].system);
            // Both lists are in order, so of two runs that are as good the first one stands.
            if (jumps < 0 || (contraband->sellBase >= 0 && (margin < contraband->offer.marginPerSpace ||
                                                            (margin == contraband->offer.marginPerSpace && jumps >= contraband->jumps))))
                continue;
            contraband->buyBase = seller.base;
            contraband->sellBase = buyer.base;
            contraband->jumps = jumps;
            contraband->offer = {contraband->good, seller.price, buyer.price, margin};
        }
    }
    if (contraband->sellBase < 0)
        return;
    const std::vector<CargoOffer> lawful = LawfulCargo(index, rules, contraband->buyBase, contraband->sellBase);
    if (!lawful.empty())
        contraband->lawful = lawful.front();
}

}  // namespace

JumpFilter TradeRules::Travel() const
{
    JumpFilter filter;
    filter.gatesOnly = gatesOnly;
    filter.avoidLocked = avoidLocked;
    filter.known = known;
    filter.closed = closed;
    return filter;
}

bool LetsIn(const Index& index, const Situation* pilot, int base)
{
    double standing = 0.0;
    if (!CanLand(index, pilot, base))
        return false;
    return pilot == nullptr || (!pilot->Closed(base) && (!StandingAt(index, *pilot, base, &standing) || AttitudeAt(standing) != Attitude::Hostile));
}

bool CanBuyAt(const Index& index, const Situation* pilot, int base)
{
    return LetsIn(index, pilot, base) || (base >= 0 && pilot != nullptr && pilot->base == base);
}

bool Outlawed(const Index& index, int good)
{
    if (good < 0 || static_cast<size_t>(good) >= index.goodScans.size())
        return false;
    for (const Index::Scan& scan : index.goodScans[static_cast<size_t>(good)])
        if (Lawful(index, scan.faction))
            return true;
    return false;
}

std::vector<Contraband> FindContraband(const Index& index, const TradeRules& rules)
{
    std::vector<Contraband> list;
    const HopTable hops = CountHops(index.universe, rules.Travel());
    for (size_t g = 0; g < index.goods.goods.size(); ++g) {
        const int good = static_cast<int>(g);
        if (index.goods.goods[g].category != GoodCategory::Commodity || !Outlawed(index, good))
            continue;
        Contraband contraband;
        contraband.good = good;
        for (size_t b = 0; b < index.markets.bases.size(); ++b) {
            const int base = static_cast<int>(b);
            const MarketGood* line = BuyingBase(index, rules, base) ? index.Offer(base, good) : nullptr;
            if (line == nullptr)
                continue;
            const Dealer dealer = MakeDealer(index, rules, base, *line);
            if (TradingBase(index, rules, base))
                contraband.buyers.push_back(dealer);
            if (line->sells)
                contraband.sellers.push_back(dealer);
        }
        if (contraband.buyers.empty())
            continue;

        std::vector<Index::Scan> scans = index.goodScans[g];
        std::sort(scans.begin(), scans.end(), [&](const Index::Scan& a, const Index::Scan& b) {
            if (a.keenness != b.keenness) return a.keenness > b.keenness;
            const std::string& nameA = NameOf(index.factionNames, a.faction);
            const std::string& nameB = NameOf(index.factionNames, b.faction);
            return nameA != nameB ? LessNoCase(nameA, nameB) : a.faction < b.faction;
        });
        for (const Index::Scan& scan : scans)
            (Lawful(index, scan.faction) ? contraband.outlawedBy : contraband.robbedBy).push_back(scan.faction);

        const auto byName = [&](const Dealer& a, const Dealer& b) {
            const std::string& nameA = NameOf(index.baseNames, a.base);
            const std::string& nameB = NameOf(index.baseNames, b.base);
            return nameA != nameB ? LessNoCase(nameA, nameB) : a.base < b.base;
        };
        std::sort(contraband.sellers.begin(), contraband.sellers.end(),
                  [&](const Dealer& a, const Dealer& b) { return a.price != b.price ? a.price < b.price : byName(a, b); });
        std::sort(contraband.buyers.begin(), contraband.buyers.end(),
                  [&](const Dealer& a, const Dealer& b) { return a.price != b.price ? a.price > b.price : byName(a, b); });
        PickRun(index, rules, hops, &contraband);
        const auto cheapest = std::find_if(contraband.sellers.begin(), contraband.sellers.end(), [&](const Dealer& seller) {
            return !seller.refusal.Any() && (!seller.closed || CanBuyAt(index, rules.pilot, seller.base));
        });
        if (!contraband.sellers.empty())
            contraband.cheapest = (cheapest != contraband.sellers.end() ? *cheapest : contraband.sellers.front()).base;
        list.push_back(std::move(contraband));
    }
    std::sort(list.begin(), list.end(), [&](const Contraband& a, const Contraband& b) {
        if (a.offer.marginPerSpace != b.offer.marginPerSpace) return a.offer.marginPerSpace > b.offer.marginPerSpace;
        const std::string& nameA = NameOf(index.goodNames, a.good);
        const std::string& nameB = NameOf(index.goodNames, b.good);
        return nameA != nameB ? LessNoCase(nameA, nameB) : a.good < b.good;
    });
    return list;
}

std::vector<CargoOffer> LawfulCargo(const Index& index, const TradeRules& rules, int buyBase, int sellBase)
{
    std::vector<CargoOffer> offers;
    if (!BuyingBase(index, rules, buyBase) || !TradingBase(index, rules, sellBase))
        return offers;
    for (const MarketGood& line : index.markets.bases[static_cast<size_t>(buyBase)].goods) {
        if (!line.sells || index.goods.goods[static_cast<size_t>(line.good)].category != GoodCategory::Commodity ||
            Outlawed(index, line.good) || index.Offer(sellBase, line.good) == nullptr)
            continue;
        if (rules.pilot != nullptr && CannotBuy(index, *rules.pilot, buyBase, line).Any())
            continue;
        const double space = SpaceOf(index, line.good);
        CargoOffer offer;
        offer.good = line.good;
        offer.buyPrice = PriceNow(index, rules.asked, buyBase, line.good);
        offer.sellPrice = PriceNow(index, rules.asked, sellBase, line.good);
        if (space <= 0.0 || offer.sellPrice <= offer.buyPrice)
            continue;
        offer.marginPerSpace = (offer.sellPrice - offer.buyPrice) / space;
        offers.push_back(offer);
    }
    std::sort(offers.begin(), offers.end(), [&](const CargoOffer& a, const CargoOffer& b) {
        if (a.marginPerSpace != b.marginPerSpace) return a.marginPerSpace > b.marginPerSpace;
        const std::string& nameA = NameOf(index.goodNames, a.good);
        const std::string& nameB = NameOf(index.goodNames, b.good);
        return nameA != nameB ? LessNoCase(nameA, nameB) : a.good < b.good;
    });
    return offers;
}

std::vector<Dealer> Fences(const Contraband& contraband)
{
    std::vector<Dealer> fences;
    for (const Dealer& buyer : contraband.buyers)
        if (buyer.unlawful && !buyer.sells)
            fences.push_back(buyer);
    return fences;
}

// --- talk ----------------------------------------------------------------------------------------------

bool Names(std::string_view text, std::string_view name)
{
    if (name.empty())
        return false;
    const std::string where = ToLower(text), what = ToLower(name);
    const auto partOfWord = [&](size_t i) {
        const unsigned char c = i < where.size() ? static_cast<unsigned char>(where[i]) : 0;
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80;
    };
    const auto find = [&](const std::string& word) {
        for (size_t at = where.find(word); at != std::string::npos; at = where.find(word, at + 1))
            if ((at == 0 || !partOfWord(at - 1)) && !partOfWord(at + word.size()))
                return true;
        return false;
    };
    return find(what) || (what.size() > 3 && what.back() == 's' && find(what.substr(0, what.size() - 1)));
}

std::vector<Mention> FindMentions(const Index& index, const Lore& lore, const std::vector<int>& goods)
{
    std::vector<Mention> mentions;
    if (index.resources == nullptr)
        return mentions;
    std::unordered_map<uint32_t, std::vector<int>> named;  // per text: many people tell the same one
    for (size_t b = 0; b < lore.bases.size(); ++b) {
        const int base = index.universe.FindBase(lore.bases[b].base);
        if (base < 0)
            continue;
        for (size_t r = 0; r < lore.bases[b].rumours.size(); ++r) {
            const Rumour& rumour = lore.bases[b].rumours[r];
            const auto added = named.emplace(rumour.ids, std::vector<int>());
            if (added.second) {
                const std::string text = RumourText(*index.resources, rumour);
                for (const int good : goods)
                    if (good >= 0 && static_cast<size_t>(good) < index.goodNames.size() && Names(text, NameOf(index.goodNames, good)))
                        added.first->second.push_back(good);
            }
            for (const int good : added.first->second)
                mentions.push_back({good, base, b, r});
        }
    }
    return mentions;
}

std::vector<Heard> HeardAbout(const Index& index, const Lore& lore, const std::vector<Mention>& mentions, int good,
                              const TradeRules& rules, int reached)
{
    std::vector<Heard> heard;
    for (const Mention& mention : mentions) {
        if (mention.good != good || !UsableBase(index, rules, mention.base) || mention.loreBase >= lore.bases.size() ||
            mention.rumour >= lore.bases[mention.loreBase].rumours.size())
            continue;
        const Rumour& rumour = lore.bases[mention.loreBase].rumours[mention.rumour];
        if (!OnShow(rumour.from, rumour.to, reached))
            continue;
        Heard one;
        one.base = mention.base;
        one.text = rumour.ids;
        one.faction = index.factions.Find(rumour.faction);
        // The game's table of attitudes; see Rumour::standingNeeded.
        one.standingNeeded = rumour.standingNeeded >= 1 && rumour.standingNeeded <= 3 ? 0.2 * rumour.standingNeeded : 0.0;
        if (rules.pilot != nullptr) {
            one.standing = rules.pilot->Standing(rumour.faction);
            one.told = one.standing >= one.standingNeeded - 1e-9;
        }
        heard.push_back(one);
    }
    std::stable_sort(heard.begin(), heard.end(), [&](const Heard& a, const Heard& b) {
        if (a.told != b.told) return a.told;
        const std::string& nameA = NameOf(index.baseNames, a.base);
        const std::string& nameB = NameOf(index.baseNames, b.base);
        return nameA != nameB ? LessNoCase(nameA, nameB) : a.base < b.base;
    });
    return heard;
}

}  // namespace fl
