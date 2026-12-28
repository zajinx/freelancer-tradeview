// c3y-fable: a trader on the real map who does what the fixer's 4,000-leg trader does not, with the saves the game makes by
// itself (as read in Server.dll: on leaving a base with all that was done there, after a jump in space, and where the story asks
// as they land) and with saves made by hand in a room. Where each thing was really bought and sold is known here, so what the
// events tell can be held against it: a trade told at another base as a fact is a fault, one told there as a guess is not.
// The prices are the plugin's own (Index::PriceAt), so this tries where a trade is put, not what it is worth.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "fldata/events.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "fldata/ini_reader.h"
#include "fldata/ledger.h"
#include "fulldata.h"

namespace {

using fl::CreateId;
using fl::EventKind;

// What the trader does beside flying from base to base, selling all it can and buying one thing.
struct Ways {
    bool part = false;          // sells part of a load, or carries it through a base without trading
    bool sameBase = false;      // comes back to the base it left, and sells there what it bought there
    bool loses = false;         // loses cargo in flight
    bool missions = false;      // takes missions from the job board and is paid for them
    bool repairs = false;       // is damaged and pays for the repair
    bool ships = false;         // buys another ship
    bool gear = false;          // buys and sells guns
    bool byHand = false;        // saves by hand in a room, between the things it does at a base
    bool loads = false;         // loads an older save and goes on from there
    bool loot = false;          // destroys ships and picks up what they leave
    bool skipped = false;       // leaves a base without the game saving (a base where it may not, or after a failed mission)
    bool storyLanding = false;  // a save the story makes as they land
    bool newPlaces = false;     // has been nowhere at first, so bases landed on are new to the save
    uint32_t autosaveTitle = fl::kAutoSaveTitle;  // not part of All(): what a mod might give the game's own saves in its place
    static Ways All()
    {
        Ways all;
        all.part = all.sameBase = all.loses = all.missions = all.repairs = all.ships = all.gear = all.byHand = all.loads = all.loot = all.skipped =
            all.storyLanding = all.newPlaces = true;
        return all;
    }
};

struct World {
    explicit World(const fl::Index& of) : index(of), catalog(of)
    {
        const int bases = static_cast<int>(index.universe.bases.size()), goods = static_cast<int>(index.goods.goods.size());
        sells.resize(static_cast<size_t>(bases));
        guns.resize(static_cast<size_t>(bases));
        ships.resize(static_cast<size_t>(bases));
        const char* builtIn[] = {"Engine", "Power", "Scanner", "Tractor", "CargoPod"};
        for (int base = 0; base < bases; ++base) {
            if (index.universe.bases[static_cast<size_t>(base)].system < 0)
                continue;
            for (int i = 0; i < goods; ++i) {
                const fl::Good& good = index.goods.goods[static_cast<size_t>(i)];
                const fl::MarketGood* line = index.Offer(base, i);
                if (line == nullptr || !line->sells || index.PriceAt(base, i) <= 0.0)
                    continue;
                const uint32_t id = CreateId(good.nickname);
                if (catalog.Good(id).index != i)
                    continue;
                if (good.category == fl::GoodCategory::Commodity && catalog.WareOf(id) == fl::Ware::Commodity)
                    sells[static_cast<size_t>(base)].push_back(i);
                if (good.category == fl::GoodCategory::Equipment && catalog.WareOf(id) == fl::Ware::Equipment) {
                    const int item = index.goods.FindEquipment(good.nickname);
                    bool plain = item >= 0;
                    for (const char* kind : builtIn)
                        plain = plain && !fl::EqualsNoCase(index.goods.equipment[static_cast<size_t>(item)].kind, kind);
                    if (plain)
                        guns[static_cast<size_t>(base)].push_back(i);
                }
            }
            for (int ship = 0; ship < static_cast<int>(index.goods.ships.size()); ++ship)
                if (catalog.SellsShip(base, ship) && catalog.HullOf(ship) >= 0 && index.goods.ships[static_cast<size_t>(ship)].holdSize >= 60)
                    ships[static_cast<size_t>(base)].push_back(ship);
            if (!sells[static_cast<size_t>(base)].empty())
                markets.push_back(base);
        }
    }
    const fl::Good& Good(int i) const { return index.goods.goods[static_cast<size_t>(i)]; }
    const fl::Base& Base(int i) const { return index.universe.bases[static_cast<size_t>(i)]; }
    uint32_t Id(int good) const { return CreateId(Good(good).nickname); }

    const fl::Index& index;
    const fl::Catalog catalog;
    std::vector<int> markets;
    std::vector<std::vector<int>> sells, guns, ships;
};

// One thing really done between two saves.
struct Fact {
    EventKind kind = EventKind::Sold;
    uint32_t item = 0;
    int base = -1;  // -1: in flight
    int count = 0;
};

struct Told {
    int trades = 0;       // Sold and Bought events, and ships changed
    int wrong = 0;        // told at a base where no such trade was made
    int wrongSure = 0;    // and as a fact, although the saves show the base it was made at
    int noTrace = 0;      // and as a fact, where it was made at a base landed on again in between, which no save shows
    int phantom = 0;      // told as a trade where the thing was never traded (it was lost, or picked up)
    int phantomSure = 0;
    int sure = 0;
    int saves = 0;
    std::vector<std::string> examples;
    void operator+=(const Told& more)
    {
        trades += more.trades;
        wrong += more.wrong;
        wrongSure += more.wrongSure;
        noTrace += more.noTrace;
        phantom += more.phantom;
        phantomSure += more.phantomSure;
        sure += more.sure;
        saves += more.saves;
        for (const std::string& example : more.examples)
            if (examples.size() < 12)
                examples.push_back(example);
    }
};

class Trader {
public:
    Trader(const World& world, const Ways& ways, unsigned seed) : w_(world), ways_(ways), dice_(seed)
    {
        at_ = w_.markets[dice_() % w_.markets.size()];
        now_.pilot.money = 3000000;
        now_.pilot.name = "Trent";
        now_.pilot.missionNum = 1;
        for (const int base : w_.markets)
            if (!w_.ships[static_cast<size_t>(base)].empty() && now_.pilot.ship == 0)
                now_.pilot.ship = CreateId(w_.index.goods.ships[static_cast<size_t>(w_.ships[static_cast<size_t>(base)][0])].nickname);
        if (!ways_.newPlaces) {
            for (const fl::Base& base : w_.index.universe.bases)
                now_.visited.bases.insert(CreateId(base.nickname));
            for (const fl::System& system : w_.index.universe.systems)
                now_.visited.systems.insert(CreateId(system.nickname));
        }
        Dock(at_);
        Save(1, 0, "the first");  // in a room, by hand
    }

    void Fly(int legs)
    {
        for (int leg = 0; leg < legs; ++leg) {
            if (ways_.loads && Chance(25))
                LoadOlder();
            if (at_ >= 0) {
                AtBase();
                Leave();
            }
            InFlight();
        }
    }

    const Told& told() const { return told_; }
    const std::vector<fl::Snapshot>& saves() const { return saves_; }
    // The saves from the first to the one the pilot stands on now.
    std::vector<int> Line() const
    {
        std::vector<int> line;
        for (int save = parent_; save >= 0; save = parents_[static_cast<size_t>(save)])
            line.push_back(save);
        std::reverse(line.begin(), line.end());
        return line;
    }
    // What was really done along that line, good by good: bought, sold, lost, picked up.
    struct Counts {
        int bought = 0, sold = 0, lost = 0, pickedUp = 0;
    };
    std::map<uint32_t, Counts> TruthAlong(const std::vector<int>& line) const
    {
        std::map<uint32_t, Counts> counts;
        for (const int save : line)
            for (const Fact& fact : facts_[static_cast<size_t>(save)]) {
                if (w_.catalog.WareOf(fact.item) != fl::Ware::Commodity)
                    continue;
                Counts& of = counts[fact.item];
                (fact.kind == EventKind::Bought ? of.bought : fact.kind == EventKind::Sold ? of.sold : fact.kind == EventKind::Lost ? of.lost : of.pickedUp) +=
                    fact.count;
            }
        return counts;
    }

    // What was really paid at the base docked at in save `line[i]`, after landing there, for what was still aboard on leaving it: for each
    // thing what was bought there less what was sold there, and a ship less what the old one fetched. Below zero, or 0.
    double SpentThere(const std::vector<int>& line, size_t i) const
    {
        std::map<uint32_t, int> more;
        double ship = 0.0;
        uint32_t flown = i > 0 ? saves_[static_cast<size_t>(line[i - 1])].pilot.ship : 0;
        const int base = w_.catalog.Of(saves_[static_cast<size_t>(line[i])]).base;
        const std::vector<Fact>& facts = facts_[static_cast<size_t>(line[i])];
        const std::ptrdiff_t landed = std::find_if(facts.rbegin(), facts.rend(), IsLeaving).base() - facts.begin();
        for (std::ptrdiff_t k = 0; k < static_cast<std::ptrdiff_t>(facts.size()); ++k) {
            const Fact& fact = facts[static_cast<size_t>(k)];
            if (k >= landed && (fact.kind == EventKind::Bought || fact.kind == EventKind::Sold))
                more[fact.item] += fact.kind == EventKind::Bought ? fact.count : -fact.count;
            if (fact.kind == EventKind::ShipChanged) {
                if (k >= landed)
                    ship += std::round(fl::kUsedShipRate * Hull(-1, flown) - Hull(base, fact.item));
                flown = fact.item;
            }
        }
        // And what the saves after that one still have of the same stay.
        for (size_t next = i + 1; next < line.size(); ++next)
            for (const Fact& fact : facts_[static_cast<size_t>(line[next])]) {
                if (IsLeaving(fact))
                    return Paid(more, base, ship);
                if (fact.kind == EventKind::Sold && more[fact.item] > 0)
                    more[fact.item] -= fact.count;
            }
        return Paid(more, base, ship);
    }

private:
    static bool IsLeaving(const Fact& fact) { return fact.kind == EventKind::Left; }
    double Hull(int base, uint32_t ship) const { return w_.index.PriceAt(base, w_.catalog.HullOf(w_.catalog.Ship(ship).index)); }
    double Paid(const std::map<uint32_t, int>& more, int base, double ship) const
    {
        double load = 0.0, refit = ship;
        for (const auto& [item, count] : more)
            if (count > 0)
                (w_.catalog.WareOf(item) == fl::Ware::Equipment ? refit : load) -= std::round(w_.index.PriceAt(base, w_.catalog.Good(item).index) * count);
        return load + std::min(refit, 0.0);
    }
    bool Chance(int oneIn) { return dice_() % static_cast<unsigned>(oneIn) == 0; }
    int Pick(const std::vector<int>& of) { return of[dice_() % of.size()]; }
    int Roll(int from, int to) { return from + static_cast<int>(dice_() % static_cast<unsigned>(to - from + 1)); }

    void Dock(int base)
    {
        at_ = base;
        now_.pilot.base = w_.Base(base).nickname;
        now_.pilot.system = w_.index.universe.systems[static_cast<size_t>(w_.Base(base).system)].nickname;
        now_.visited.bases.insert(CreateId(w_.Base(base).nickname));
        now_.visited.systems.insert(CreateId(now_.pilot.system));
    }

    // Makes a save as the game would write it now, and holds what the events say against what was done since the last.
    void Save(uint32_t room, uint32_t title, const char* typed)
    {
        fl::Snapshot save = now_;
        save.room = room;
        save.pilot.description = title;
        save.pilot.title = typed;
        save.content = 1000 + saves_.size();
        save.file = "s" + std::to_string(saves_.size()) + ".fl";
        if (parent_ >= 0)
            Judge(saves_[static_cast<size_t>(parent_)], save);
        saves_.push_back(save);
        parents_.push_back(parent_);
        facts_.push_back(since_);
        since_.clear();
        parent_ = static_cast<int>(saves_.size()) - 1;
        ++told_.saves;
    }

    void Judge(const fl::Snapshot& before, const fl::Snapshot& after)
    {
        for (const fl::Event& event : fl::EventsBetween(w_.catalog, before, after)) {
            const bool trade = event.kind == EventKind::Sold || event.kind == EventKind::Bought;
            if (!trade && event.kind != EventKind::ShipChanged)
                continue;
            ++told_.trades;
            const bool sure = event.PlaceIsKnown() && event.place.base >= 0;
            told_.sure += sure;
            bool any = false, here = false, shown = false;
            for (const Fact& fact : since_)
                if (fact.kind == event.kind && (fact.item == event.what.id || !trade)) {
                    any = true;
                    here = here || fact.base == event.place.base;
                    // A base the saves show: the one docked at before, the one docked at now, one landed on for the first time.
                    const uint32_t id = CreateId(w_.Base(fact.base).nickname);
                    shown = shown || fact.base == w_.catalog.Of(before).base || fact.base == w_.catalog.Of(after).base ||
                            (after.visited.bases.count(id) != 0 && before.visited.bases.count(id) == 0);
                }
            if (here)
                continue;
            (any ? told_.wrong : told_.phantom) += 1;
            (!any ? told_.phantomSure : shown ? told_.wrongSure : told_.noTrace) += sure;
            if (sure && told_.examples.size() < 12) {
                std::string text = std::string(any ? "at the wrong base" : "never traded") + ": " +
                                   (event.kind == EventKind::Sold ? "Sold " : event.kind == EventKind::Bought ? "Bought " : "Ship ") + std::to_string(event.count) +
                                   " " + event.what.nickname + " at " + event.place.baseName + " " + std::to_string(static_cast<long long>(event.credits)) +
                                   "; before " + before.pilot.base + (fl::MadeOnLeaving(before) ? " (leaving)" : before.room != 0 ? " (room)" : " (space/landing)") +
                                   ", after " + after.pilot.base + (fl::MadeOnLeaving(after) ? " (leaving)" : after.room != 0 ? " (room)" : " (space/landing)") +
                                   "; done:";
                for (const Fact& fact : since_)
                    text += std::string(" ") + (fact.kind == EventKind::Sold ? "sold" : fact.kind == EventKind::Bought ? "bought" : fact.kind == EventKind::Lost ? "lost" : fact.kind == EventKind::PickedUp ? "picked" : "ship") +
                            " " + std::to_string(fact.count) + " " + w_.catalog.Good(fact.item).nickname + "@" + (fact.base >= 0 ? w_.Base(fact.base).nickname : std::string("flight"));
                told_.examples.push_back(text);
            }
        }
    }

    fl::Snapshot::Carried* Lot(uint32_t item)
    {
        for (fl::Snapshot::Carried& load : now_.hold)
            if (load.item == item && !load.mission && load.condition >= 1.0)
                return &load;
        return nullptr;
    }
    void Add(uint32_t item, int count)
    {
        if (fl::Snapshot::Carried* lot = Lot(item)) {
            lot->count += count;
            return;
        }
        fl::Snapshot::Carried load;
        load.item = item;
        load.count = count;
        now_.hold.push_back(load);
    }
    void Take(uint32_t item, int count)
    {
        fl::Snapshot::Carried* lot = Lot(item);
        lot->count -= count;
        if (lot->count <= 0)
            now_.hold.erase(now_.hold.begin() + (lot - now_.hold.data()));
    }
    int CommodityLots() const
    {
        int lots = 0;
        for (const fl::Snapshot::Carried& load : now_.hold)
            lots += w_.catalog.WareOf(load.item) == fl::Ware::Commodity;
        return lots;
    }

    void Sell(int good, int count)
    {
        now_.pilot.money += std::round(w_.index.PriceAt(at_, good) * count);
        Take(w_.Id(good), count);
        since_.push_back({EventKind::Sold, w_.Id(good), at_, count});
    }
    void Buy(int good, int count)
    {
        now_.pilot.money -= std::round(w_.index.PriceAt(at_, good) * count);
        Add(w_.Id(good), count);
        since_.push_back({EventKind::Bought, w_.Id(good), at_, count});
    }

    void AtBase()
    {
        const size_t base = static_cast<size_t>(at_);
        std::vector<int> steps = {0, 1, 2, 3, 4, 5};
        std::shuffle(steps.begin() + 1, steps.end(), dice_);  // what was brought is sold first; the rest in any order
        const int handSaveAfter = ways_.byHand && Chance(3) ? Roll(-1, 5) : -2;
        if (handSaveAfter == -1)
            Save(7, 0, "by hand");  // before anything is done here
        for (int i = 0; i < 6; ++i) {
            switch (steps[static_cast<size_t>(i)]) {
            case 0: {  // sell what the base takes
                const std::vector<fl::Snapshot::Carried> hold = now_.hold;
                for (const fl::Snapshot::Carried& load : hold) {
                    const int good = w_.catalog.Good(load.item).index;
                    if (w_.catalog.WareOf(load.item) != fl::Ware::Commodity || w_.index.Offer(at_, good) == nullptr)
                        continue;
                    const int how = ways_.part ? Roll(0, 3) : 0;
                    if (how == 1 && load.count > 1)
                        Sell(good, Roll(1, load.count - 1));  // part of it
                    else if (how != 2)
                        Sell(good, load.count);
                    // 2: carried on
                }
                break;
            }
            case 1:  // buy one thing
                if (CommodityLots() < 5 && !Chance(6)) {
                    const int good = Pick(w_.sells[base]);
                    Buy(good, Roll(5, 44));
                    if (ways_.part && Chance(6))
                        Sell(good, Roll(1, 4));  // and some of it straight back
                }
                break;
            case 2:  // a gun
                if (ways_.gear && Chance(4)) {
                    if (!w_.guns[base].empty() && Chance(2)) {
                        const int gun = Pick(w_.guns[base]);
                        if (Lot(w_.Id(gun)) == nullptr && w_.index.PriceAt(at_, gun) < now_.pilot.money / 4) {
                            now_.pilot.money -= std::round(w_.index.PriceAt(at_, gun));
                            Add(w_.Id(gun), 1);
                            since_.push_back({EventKind::Bought, w_.Id(gun), at_, 1});
                        }
                    } else if (w_.catalog.HasEquipmentDealer(at_)) {
                        for (const fl::Snapshot::Carried& load : now_.hold)
                            if (w_.catalog.WareOf(load.item) == fl::Ware::Equipment) {
                                const uint32_t item = load.item;
                                const int good = w_.catalog.Good(item).index;
                                now_.pilot.money += std::round(w_.index.PriceAt(at_, good) * fl::kUsedEquipmentRate * 1);
                                since_.push_back({EventKind::Sold, item, at_, 1});
                                Take(item, 1);
                                break;
                            }
                    }
                }
                break;
            case 3:  // repairs
                if (ways_.repairs && !now_.parts.empty()) {
                    now_.parts.clear();
                    now_.pilot.money -= Roll(40, 3000);
                }
                break;
            case 4:  // another ship
                if (ways_.ships && Chance(12) && !w_.ships[base].empty()) {
                    const int ship = Pick(w_.ships[base]);
                    const uint32_t id = CreateId(w_.index.goods.ships[static_cast<size_t>(ship)].nickname);
                    const double price = w_.index.PriceAt(at_, w_.catalog.HullOf(ship));
                    if (id != now_.pilot.ship && price < now_.pilot.money / 2) {
                        const int old = w_.catalog.Ship(now_.pilot.ship).index;
                        now_.pilot.money += std::round(fl::kUsedShipRate * w_.index.PriceAt(-1, w_.catalog.HullOf(old)) - price);
                        now_.pilot.ship = id;
                        since_.push_back({EventKind::ShipChanged, id, at_, 1});
                    }
                }
                break;
            case 5:  // a mission from the job board
                if (ways_.missions && !now_.job.Any() && Chance(3)) {
                    now_.job.type = "DestroyMission";
                    now_.job.offeredBy = fl::FactionId("li_p_grp");
                    now_.job.against = fl::FactionId("fc_lr_grp");
                    now_.job.offeredAt = CreateId(w_.Base(at_).nickname);
                    now_.job.reward = Roll(20, 400) * 50;
                }
                break;
            }
            if (i == handSaveAfter)
                Save(7, 0, "by hand");
        }
    }

    void Leave()
    {
        // The game clears the room, saves with the autosave's title, and then clears the base (Server.dll, BaseExit).
        if (!(ways_.skipped && Chance(12)))
            Save(0, ways_.autosaveTitle, "");
        since_.push_back({EventKind::Left, 0, at_, 0});
        left_ = at_;
        at_ = -1;
        now_.pilot.base.clear();
        now_.pilot.secondsPlayed += 20;
    }

    void InFlight()
    {
        const int system = w_.index.universe.FindSystem(now_.pilot.system);
        std::vector<int> near;
        for (const int base : w_.markets)
            if (base != left_ && w_.Base(base).system == system)
                near.push_back(base);
        int to = !near.empty() && !Chance(3) ? Pick(near) : Pick(w_.markets);
        if (ways_.sameBase && left_ >= 0 && Chance(8))
            to = left_;
        bool fought = false;
        if (ways_.loot && Chance(3)) {
            fought = true;
            const uint32_t wreck = now_.pilot.ship;
            bool counted = false;
            for (fl::Snapshot::Tally& tally : now_.killsByShip)
                if (tally.what == wreck) {
                    tally.count += Roll(1, 4);
                    counted = true;
                }
            if (!counted)
                now_.killsByShip.push_back({wreck, Roll(1, 4)});
            if (Chance(2) && CommodityLots() < 5) {  // what the wrecks leave: a little of something
                const int good = Pick(w_.sells[static_cast<size_t>(Pick(w_.markets))]);
                const int count = Roll(1, 6);
                Add(w_.Id(good), count);
                since_.push_back({EventKind::PickedUp, w_.Id(good), -1, count});
            }
        }
        if (ways_.repairs && (fought || Chance(5)) && now_.parts.empty())
            now_.parts.push_back({"HpWeapon01", Roll(10, 90) / 100.0});
        if (ways_.loses && Chance(6)) {
            for (const fl::Snapshot::Carried& load : now_.hold)
                if (w_.catalog.WareOf(load.item) == fl::Ware::Commodity) {
                    const uint32_t item = load.item;
                    const int count = Roll(1, load.count);
                    Take(item, count);
                    since_.push_back({EventKind::Lost, item, -1, count});
                    break;
                }
        }
        if (now_.job.Any() && Chance(2)) {  // the mission is flown and paid
            bool counted = false;
            for (fl::Snapshot::Tally& tally : now_.missionsDone)
                if (tally.what == 1) {
                    ++tally.count;
                    counted = true;
                }
            if (!counted)
                now_.missionsDone.push_back({1, 1});
            now_.pilot.money += now_.job.reward;
            now_.job = fl::Snapshot::Job();
        }
        now_.pilot.secondsPlayed += Roll(120, 900);
        if (w_.Base(to).system != system) {
            // After a jump the game saves in space, with the autosave's title (Server.dll, SystemSwitchOutComplete).
            now_.pilot.system = w_.index.universe.systems[static_cast<size_t>(w_.Base(to).system)].nickname;
            now_.visited.systems.insert(CreateId(now_.pilot.system));
            Save(0, ways_.autosaveTitle, "");
            now_.pilot.secondsPlayed += Roll(60, 300);
        }
        Dock(to);
        if (ways_.storyLanding && Chance(25))
            Save(0, 32100, "");  // as they land, before anything is done there
    }

    void LoadOlder()
    {
        const int back = Roll(1, std::min<int>(8, static_cast<int>(saves_.size())));
        parent_ = static_cast<int>(saves_.size()) - back;
        now_ = saves_[static_cast<size_t>(parent_)];
        since_.clear();
        at_ = now_.pilot.base.empty() ? -1 : w_.index.universe.FindBase(now_.pilot.base);
        left_ = -1;
    }

    const World& w_;
    const Ways ways_;
    std::mt19937 dice_;
    fl::Snapshot now_;
    int at_ = -1, left_ = -1;
    std::vector<fl::Snapshot> saves_;
    std::vector<int> parents_;
    std::vector<std::vector<Fact>> facts_;  // what was done between a save's parent and it
    std::vector<Fact> since_;
    int parent_ = -1;
    Told told_;
};

const World* TheWorld()
{
    static const World* world = nullptr;
    if (world == nullptr) {
        const fl::Index* index = fulldata::Install();
        if (index == nullptr)
            return nullptr;
        world = new World(*index);
    }
    return world;
}

Told FlyAll(const World& world, const Ways& ways, int traders, int legs)
{
    Told told;
    for (int i = 0; i < traders; ++i) {
        Trader trader(world, ways, 9100u + static_cast<unsigned>(i));
        trader.Fly(legs);
        told += trader.told();
    }
    return told;
}

void Print(const char* name, const Told& told)
{
    std::printf("    %-28s %5d saves, %6d trades told: %5d at a wrong base (as fact: %d, and %d where no save shows the base), %5d never made (%d as fact), %6d as fact\n",
                name, told.saves, told.trades, told.wrong, told.wrongSure, told.noTrace, told.phantom, told.phantomSure, told.sure);
    for (const std::string& example : told.examples)
        std::printf("        %s\n", example.c_str());
}

}  // namespace

// Each thing the trader can do, alone and then all together: where is a trade told at another base than it was made at, and is it
// then told as a guess?
TEST(c3y_trader_no_trade_is_told_at_the_wrong_base_as_fact)
{
    const World* world = TheWorld();
    if (world == nullptr)
        return;
    CHECK(world->markets.size() > 100);
    struct Case {
        const char* name;
        Ways ways;
    };
    std::vector<Case> cases;
    cases.push_back({"plain", Ways()});
    const auto with = [&cases](const char* name, bool Ways::*way) {
        Ways ways;
        ways.*way = true;
        cases.push_back({name, ways});
    };
    with("part sold, carried through", &Ways::part);
    with("back to the same base", &Ways::sameBase);
    with("cargo lost", &Ways::loses);
    with("missions", &Ways::missions);
    with("repairs", &Ways::repairs);
    with("ships", &Ways::ships);
    with("guns", &Ways::gear);
    with("saves by hand", &Ways::byHand);
    with("older saves loaded", &Ways::loads);
    with("loot", &Ways::loot);
    with("no save on leaving", &Ways::skipped);
    with("story saves on landing", &Ways::storyLanding);
    with("new places", &Ways::newPlaces);
    cases.push_back({"everything", Ways::All()});
    for (const Case& one : cases) {
        const Told told = FlyAll(*world, one.ways, 6, 700);
        Print(one.name, told);
        CHECK(told.trades > 2000);
        CHECK_EQ(told.wrongSure, 0);
        CHECK_EQ(told.phantomSure, 0);
    }
}

// The ledger and the flights of such a trader: everything together is the change in credits, no unit of a good is
// counted twice or lost, and the flights' credits are those of the line.
TEST(c3y_trader_ledger_and_flights_add_up)
{
    const World* world = TheWorld();
    if (world == nullptr)
        return;
    for (const bool everything : {false, true}) {
        for (unsigned seed = 1; seed <= 6; ++seed) {
            Ways ways = everything ? Ways::All() : Ways();
            ways.loads = false;  // one line from the first save to the last
            Trader trader(*world, ways, 500u + seed);
            trader.Fly(300);
            const std::vector<int> line = trader.Line();
            const std::vector<fl::Snapshot>& saves = trader.saves();
            CHECK_EQ(line.size(), saves.size());
            const std::vector<fl::Stretch> stretches = fl::StretchesOf(world->catalog, saves, line);
            const fl::Ledger ledger = fl::MakeLedger(world->catalog, saves, stretches);
            const double all = ledger.goodsSpent + ledger.goodsEarned + ledger.ships + ledger.equipment + ledger.supplies + ledger.missions + ledger.otherIncome +
                               ledger.otherCosts;
            CHECK_NEAR(ledger.first + all, ledger.last, 0.5);
            CHECK_NEAR(ledger.last, saves.back().pilot.money, 0.5);

            // Every unit: what came is what went or is still aboard.
            std::map<uint32_t, int> aboard;
            for (const fl::Snapshot::Carried& load : saves.back().hold)
                aboard[load.item] += load.count;
            const auto truth = trader.TruthAlong(line);
            int goodsOff = 0, unitsOff = 0;
            double runsEarned = 0.0, goodsEarned = 0.0;
            std::map<uint32_t, int> inRuns;
            for (const fl::Ledger::Run& run : ledger.runs) {
                runsEarned += run.earned;
                inRuns[run.good.id] += run.units;
            }
            for (const fl::Ledger::GoodRecord& good : ledger.goods) {
                CHECK_EQ(good.bought + good.pickedUp - good.sold - good.lost, good.held);
                CHECK_EQ(good.held, aboard[good.good.id]);
                CHECK_EQ(inRuns[good.good.id], good.sold);
                goodsEarned += good.earned;
                const auto real = truth.find(good.good.id);
                const Trader::Counts counts = real != truth.end() ? real->second : Trader::Counts();
                // What the saves cannot tell apart is told the way that needs least: a thing bought and sold between
                // two saves, or bought and lost. So the ledger may have fewer of each, by the same number.
                const int less = counts.bought + counts.pickedUp - good.bought - good.pickedUp;
                goodsOff += less != 0 || counts.sold + counts.lost - good.sold - good.lost != less;
                unitsOff += std::abs(less);
                CHECK_EQ(counts.sold + counts.lost - good.sold - good.lost, less);
            }
            CHECK_NEAR(runsEarned, goodsEarned, 0.5);
            CHECK_NEAR(goodsEarned, ledger.goodsEarned, 0.5);

            const std::vector<fl::Flight> flights = fl::FlightsOf(world->catalog, saves, stretches);
            double flown = 0.0, seconds = 0.0;
            int offFlights = 0;
            for (const fl::Flight& flight : flights) {
                flown += flight.credits;
                seconds += flight.seconds;
                double events = 0.0;
                for (const fl::Event& event : flight.events)
                    if (event.kind != EventKind::Began)
                        events += event.credits;
                offFlights += std::fabs(events - flight.credits) > 0.5;
            }
            CHECK_NEAR(flown, saves.back().pilot.money - saves.front().pilot.money, 0.5);
            CHECK_NEAR(seconds, saves.back().pilot.secondsPlayed - saves.front().pilot.secondsPlayed, 0.5);
            CHECK_EQ(offFlights, 0);
            if (seed == 1)
                std::printf("    %s: %zu saves, %zu flights, %zu runs, %zu goods (%d told with fewer units than were moved, %d units)\n",
                            everything ? "everything" : "plain", saves.size(), flights.size(), ledger.runs.size(), ledger.goods.size(), goodsOff, unitsOff);
        }
    }
}

// The sign for "made on leaving" is the autosave's title, 1628, which Server.dll has as a number in its code. Should a mod
// give the game's own saves another title (it would have to change that DLL), the saves read as before the fix: printed, to
// know what hangs on it. No check but that it was tried.
TEST(c3y_trader_whose_autosaves_have_another_title)
{
    const World* world = TheWorld();
    if (world == nullptr)
        return;
    for (const uint32_t title : {0u, 1629u}) {
        Ways ways;
        ways.autosaveTitle = title;
        const Told told = FlyAll(*world, ways, 6, 700);
        Print(title == 0 ? "autosaves without a title" : "autosaves titled 1629", told);
        CHECK(told.trades > 2000);
    }
}

// How a flight reads when all its saves are the game's own: what is bought at the base it ends at, for the next flight,
// counts to it. Printed, so that it can be judged; the only check is that the two ways of counting come to the same in the end.
TEST(c3y_trader_what_a_flight_of_autosaves_counts)
{
    const World* world = TheWorld();
    if (world == nullptr)
        return;
    Trader trader(*world, Ways(), 77);
    trader.Fly(40);
    const std::vector<int> line = trader.Line();
    const std::vector<fl::Stretch> stretches = fl::StretchesOf(world->catalog, trader.saves(), line);
    const std::vector<fl::Flight> flights = fl::FlightsOf(world->catalog, trader.saves(), stretches);
    int negative = 0, boughtAtEnd = 0, boughtAtStart = 0;
    for (const fl::Flight& flight : flights) {
        negative += flight.credits < 0.0;
        for (const fl::Event& event : flight.events)
            if (event.kind == EventKind::Bought)
                (event.when == fl::When::AtEnd ? boughtAtEnd : event.when == fl::When::AtStart ? boughtAtStart : boughtAtStart) += 1;
    }
    std::printf("    %zu flights of a trader who sells all and buys one thing at each base: %d show a loss; purchases told at the end of a flight %d, at the start %d\n",
                flights.size(), negative, boughtAtEnd, boughtAtStart);
    const fl::Ledger ledger = fl::MakeLedger(world->catalog, trader.saves(), stretches);
    double runs = 0.0;
    for (const fl::Ledger::Run& run : ledger.runs)
        runs += run.Profit();
    std::printf("    the ledger's runs: %zu, profit %.0f; trade profit by the sums %.0f (the difference is what is still aboard)\n", ledger.runs.size(), runs,
                ledger.TradeProfit());
    CHECK(flights.size() > 20);
    // Since then a flight's line leaves out what was bought where it ended (fix6-history: if something was sold there; e5-ledger: also
    // if nothing was): nobody is shown a loss for having bought the next load.
    const fl::Narrator narrator(world->catalog);
    int split = 0, saysLoss = 0, others = 0;
    for (const fl::Flight& flight : flights) {
        const bool sold = std::any_of(flight.events.begin(), flight.events.end(), [](const fl::Event& event) { return event.kind == EventKind::Sold && event.when == fl::When::AtEnd; });
        const fl::FlightWords words = narrator.Tell(flight);
        CHECK_EQ(words.onward.empty(), flight.boughtToGoOn == 0.0);
        CHECK_EQ(words.credits, (flight.onwardIsKnown ? "" : "about ") + fl::ChangeText(flight.credits - flight.boughtToGoOn));
        split += words.onward.empty() ? 0 : 1;
        saysLoss += sold && words.credits[0] == '-' ? 1 : 0;
        others += !sold && words.credits[0] == '-' ? 1 : 0;
    }
    std::printf("    %d of them name what was bought to go on with by itself; %d that sold something say that they made a loss, %d that sold nothing\n", split, saysLoss, others);
    CHECK(split > 10);
    CHECK_EQ(saysLoss, 0);
    CHECK_EQ(others, 0);
}

// What a flight says was bought at its end to go on with, held against what was really done there. Said as known, it is so to the credit,
// but for what no save shows (a base landed on again that the game made no save at); where the saves do not tell, nothing is said.
TEST(c3y_trader_what_was_bought_to_go_on_is_what_was_bought)
{
    const World* world = TheWorld();
    if (world == nullptr)
        return;
    struct Case {
        const char* name;
        Ways ways;
    };
    Ways gamesOwn = Ways::All(), everything = Ways::All();
    gamesOwn.byHand = gamesOwn.skipped = gamesOwn.loads = false;
    everything.loads = false;
    for (const Case& one : {Case{"trade alone", Ways()}, Case{"the game's own saves", gamesOwn}, Case{"everything", everything}}) {
        int flights = 0, spent = 0, known = 0, about = 0, silent = 0, kept = 0, wrongKnown = 0, wrongAbout = 0, invented = 0, noTrace = 0;
        for (unsigned seed = 1; seed <= 6; ++seed) {
            Trader trader(*world, one.ways, 900u + seed);
            trader.Fly(500);
            const std::vector<int> line = trader.Line();
            for (const fl::Flight& flight : fl::FlightsOf(world->catalog, trader.saves(), fl::StretchesOf(world->catalog, trader.saves(), line))) {
                CHECK(flight.boughtToGoOn <= 0.0);
                if (flight.state != fl::Flight::State::Landed) {
                    CHECK_EQ(flight.boughtToGoOn, 0.0);
                    continue;
                }
                const size_t last = static_cast<size_t>(std::find(line.begin(), line.end(), flight.last) - line.begin());
                // Out and back to the same base with nothing seen or fought on the way cannot be told from a game that was left and gone on with:
                // what was sold then reads as sold back before leaving. So the line may leave out too little there, and never too much.
                const auto save = [&](size_t i) -> const fl::Snapshot& { return trader.saves()[static_cast<size_t>(line[i])]; };
                if (last + 1 < line.size() && fl::MadeOnLeaving(save(last)) && fl::MadeOnLeaving(save(last + 1)) && save(last).pilot.base == save(last + 1).pilot.base) {
                    ++noTrace;
                    if (flight.onwardIsKnown && !one.ways.skipped)
                        CHECK(flight.boughtToGoOn >= trader.SpentThere(line, last) - 1.0);
                    continue;
                }
                const double really = trader.SpentThere(line, last);
                const bool right = std::fabs(really - flight.boughtToGoOn) <= 1.0;
                ++flights;
                spent += really != 0.0;
                invented += really == 0.0 && flight.boughtToGoOn != 0.0;
                silent += really != 0.0 && flight.boughtToGoOn == 0.0;
                // Told as bought there, and left in the amount all the same.
                kept += flight.boughtToGoOn == 0.0 && std::any_of(flight.events.begin(), flight.events.end(), [](const fl::Event& event) {
                    return event.kind == EventKind::Bought && event.ware == fl::Ware::Commodity && event.when == fl::When::AtEnd;
                });
                (flight.onwardIsKnown ? known : about) += flight.boughtToGoOn != 0.0;
                (flight.onwardIsKnown ? wrongKnown : wrongAbout) += flight.boughtToGoOn != 0.0 && !right;
            }
        }
        std::printf("    %-22s %d flights, bought at the end of %d; said as known %d (%d of them off), as an estimate %d (%d off); %d not said (%d of them told as bought there), %d said where nothing was; %d more may have flown without a trace\n",
                    one.name, flights, spent, known, wrongKnown, about, wrongAbout, silent, kept, invented, noTrace);
        CHECK(spent > 1000);
        if (!one.ways.skipped)
            CHECK_EQ(wrongKnown, 0);
        if (!one.ways.byHand)
            CHECK_EQ(kept, 0);  // the rest is told as picked up: after a fight, and the credits do not say otherwise
    }
}
