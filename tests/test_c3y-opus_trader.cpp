// Traders whose true history is known, written by c3y-opus (2026-12-27) to check how a trade is given its place. They do what the
// trader of full_events_a_trader_whose_saves_the_game_made does not: see Doings.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <string>
#include <tuple>

#include "fldata/events.h"
#include "fldata/eventwords.h"
#include "fldata/flhash.h"
#include "fldata/index.h"
#include "fldata/ledger.h"
#include "fldata/lineage.h"
#include "fldata/snapshot.h"
#include "fulldata.h"
#include "plugin/data/memory.h"

namespace {

using fl::CreateId;
using fl::Event;
using fl::EventKind;
using fl::Snapshot;

constexpr uint64_t kSecond = 10000000ull;

struct Doings {
    const char* name;
    bool partial = false, carriesThrough = false, losesCargo = false, loots = false, missions = false, repairs = false, gear = false, ships = false, byHand = false,
         loadsOlder = false, quits = false, forbidden = false, pluginOff = false, story = false, console = false;
};

struct Deed {
    int base = -1;      // -1: in space
    bool gain = false;  // came aboard
    bool traded = false;
    uint32_t item = 0;
    int count = 0;
    double credits = 0.0;
};

struct Told {
    int trades = 0, sure = 0;
    int wrongPlace = 0, wrongPlaceSure = 0;  // traded in that stretch, but at another base
    int never = 0, neverSure = 0;            // it was no trade at all: lost, or found
    int links = 0;
    int ships = 0, shipsWrong = 0, shipsWrongSure = 0, repairs = 0, repairsWrong = 0;
};

class Trader {
public:
    Trader(const fl::Index& index, const fl::Catalog& catalog, const Doings& does, unsigned seed) : index_(index), catalog_(catalog), does_(does), dice_(seed)
    {
        const int bases = static_cast<int>(index.universe.bases.size()), goods = static_cast<int>(index.goods.goods.size());
        sells_.resize(static_cast<size_t>(bases));
        gear_.resize(static_cast<size_t>(bases));
        ships_.resize(static_cast<size_t>(bases));
        for (int base = 0; base < bases; ++base) {
            for (int i = 0; i < goods; ++i) {
                const fl::Good& good = Good(i);
                const fl::MarketGood* offer = index.Offer(base, i);
                if (offer == nullptr || !offer->sells)
                    continue;
                if (good.category == fl::GoodCategory::Commodity)
                    sells_[static_cast<size_t>(base)].push_back(i);
                if (good.category == fl::GoodCategory::Equipment && catalog.WareOf(Item(i)) == fl::Ware::Equipment)
                    gear_[static_cast<size_t>(base)].push_back(i);
                if (good.category == fl::GoodCategory::Ship)
                    ships_[static_cast<size_t>(base)].push_back(i);
            }
            if (!sells_[static_cast<size_t>(base)].empty() && index.universe.bases[static_cast<size_t>(base)].system >= 0)
                markets_.push_back(base);
        }
    }

    void Fly(int legs)
    {
        now_.pilot.name = "Trent";
        now_.pilot.money = 1000000;
        now_.pilot.missionNum = 41;
        now_.pilot.ship = CreateId("ge_fighter");
        at_ = markets_[dice_() % markets_.size()];
        Arrive(at_);
        Room();
        Keep(0, false);
        for (int leg = 0; leg < legs; ++leg) {
            AtBase();
            TakeOff();
            if (does_.quits && One(12)) {  // the game was left there, not flown off: the autosave is loaded, and the pilot is at the base again
                Room();
                AtBase();
                TakeOff();
            }
            if (does_.loadsOlder && One(15) && made_.size() > 12) {
                const int back = static_cast<int>(made_.size()) - 2 - static_cast<int>(dice_() % 9);
                now_ = made_[static_cast<size_t>(back)].save;
                last_ = back;
                deeds_.clear();
                shipAt_.clear();
                repairedAt_.clear();
                at_ = now_.pilot.base.empty() ? -1 : index_.universe.FindBase(now_.pilot.base);
                if (at_ >= 0) {
                    Room();
                    AtBase();
                    TakeOff();
                }
            }
            InSpace();
        }
    }

    struct Made {
        Snapshot save;
        int from = -1;
        std::vector<Deed> deeds;  // since that one
        std::vector<int> shipAt, repairedAt;  // where, since that one
    };
    const std::vector<Made>& All() const { return made_; }

    // What the library says of every link, against what was done.
    Told Judge(std::map<std::string, int>* examples) const
    {
        Told told;
        for (const Made& made : made_) {
            if (made.from < 0)
                continue;
            ++told.links;
            const Snapshot& before = made_[static_cast<size_t>(made.from)].save;
            double sum = 0.0;
            for (const Event& event : fl::EventsBetween(catalog_, before, made.save)) {
                sum += event.credits;
                if (event.kind == EventKind::ShipChanged) {
                    ++told.ships;
                    const bool right = std::count(made.shipAt.begin(), made.shipAt.end(), event.place.base) != 0;
                    told.shipsWrong += !right;
                    told.shipsWrongSure += !right && event.PlaceIsKnown();
                    if (!right && event.PlaceIsKnown() && examples != nullptr && told.shipsWrongSure <= 3) {
                        std::string text = "SHIP " + event.what.name + " @" + event.place.baseName + " (" + before.pilot.base + " > " + made.save.pilot.base + ", credits " +
                                           std::to_string(static_cast<int>(event.credits)) + ", money " + std::to_string(static_cast<int>(event.money)) + ") in truth";
                        for (const int at : made.shipAt)
                            text += " @" + index_.baseNames[static_cast<size_t>(at)];
                        ++(*examples)[text];
                    }
                }
                if (event.kind == EventKind::Repaired && !made.repairedAt.empty()) {
                    ++told.repairs;
                    told.repairsWrong += event.place.base >= 0 && std::count(made.repairedAt.begin(), made.repairedAt.end(), event.place.base) == 0;
                }
                const bool fitted = event.kind == EventKind::Fitted || event.kind == EventKind::Removed;
                const bool trade = event.kind == EventKind::Sold || event.kind == EventKind::Bought || (fitted && event.traded > 0);
                if (!trade)
                    continue;
                const bool gain = event.kind == EventKind::Bought || event.kind == EventKind::Fitted;
                ++told.trades;
                const bool sure = event.PlaceIsKnown();
                told.sure += sure;
                bool traded = false, here = false;
                for (const Deed& deed : made.deeds) {
                    if (deed.item != event.what.id || deed.gain != gain || !deed.traded)
                        continue;
                    traded = true;
                    here = here || deed.base == event.place.base;
                }
                if (here)
                    continue;
                (traded ? told.wrongPlace : told.never) += 1;
                if (sure)
                    (traded ? told.wrongPlaceSure : told.neverSure) += 1;
                if (sure && examples != nullptr) {
                    std::string text = std::string(gain ? "bought " : "sold ") + std::to_string(event.count) + " " + event.what.name + " @" + event.place.baseName + " (" +
                                       (fl::MadeOnLeaving(before) ? "left " : fl::MadeOnLanding(before) ? "landing " : before.pilot.base.empty() ? "space " : "room ") +
                                       before.pilot.base + " > " + (fl::MadeOnLeaving(made.save) ? "left " : made.save.pilot.base.empty() ? "space " : "room ") + made.save.pilot.base +
                                       ") in truth:";
                    for (const Deed& deed : made.deeds)
                        text += std::string(" [") + (deed.gain ? "+" : "-") + std::to_string(deed.count) + " " + catalog_.Good(deed.item).name + (deed.traded ? " traded @" : " @") +
                                (deed.base >= 0 ? index_.baseNames[static_cast<size_t>(deed.base)] : "space") + "]";
                    if (examples->size() < 7)
                        ++(*examples)[text];
                }
            }
            if (std::fabs(sum - (made.save.pilot.money - before.pilot.money)) > 0.01)
                testing::Fail(__FILE__, __LINE__, "the credits of a stretch do not come out");
        }
        return told;
    }

private:
    const fl::Good& Good(int i) const { return index_.goods.goods[static_cast<size_t>(i)]; }
    uint32_t Item(int i) const { return CreateId(Good(i).equipment.empty() ? Good(i).nickname : Good(i).equipment); }
    bool One(unsigned in) { return dice_() % in == 0; }
    int Any(const std::vector<int>& of) { return of[dice_() % of.size()]; }

    void Wait(unsigned seconds)
    {
        now_.pilot.secondsPlayed += seconds;
        now_.gameSeconds += seconds;
        clock_ += (seconds + 5) * kSecond;
    }
    void Room() { now_.room = 5000; }
    void Arrive(int base)
    {
        const fl::Base& to = index_.universe.bases[static_cast<size_t>(base)];
        now_.pilot.base = to.nickname;
        now_.pilot.system = index_.universe.systems[static_cast<size_t>(to.system)].nickname;
        now_.visited.bases.insert(CreateId(to.nickname));
        now_.visited.systems.insert(CreateId(now_.pilot.system));
        at_ = base;
        Room();
    }
    void Keep(uint32_t title, bool leaving)
    {
        Made made;
        made.save = now_;
        made.save.pilot.description = title;
        if (leaving)
            made.save.room = 0;
        made.save.pilot.missionNum = 41 + storySaves_;
        made.save.savedAt = clock_;
        made.save.written = clock_ - 7200 * kSecond;
        made.save.content = made_.size() + 1;
        made.save.file = title == 0 ? "Save" + std::to_string(made_.size()) + ".fl" : "AutoSave.fl";
        made.from = last_;
        made.deeds = std::move(deeds_);
        made.shipAt = std::move(shipAt_);
        made.repairedAt = std::move(repairedAt_);
        shipAt_.clear();
        repairedAt_.clear();
        deeds_.clear();
        last_ = static_cast<int>(made_.size());
        made_.push_back(std::move(made));
    }
    void Do(int base, bool gain, bool traded, uint32_t item, int count, double credits)
    {
        now_.pilot.money += credits;
        deeds_.push_back({base, gain, traded, item, count, credits});
    }
    void Load(uint32_t item, int count, double condition = 1.0)
    {
        for (Snapshot::Carried& load : now_.hold)
            if (load.item == item && load.condition == condition) {
                load.count += count;
                return;
            }
        Snapshot::Carried load;
        load.item = item;
        load.count = count;
        load.condition = condition;
        now_.hold.push_back(load);
    }

    void AtBase()
    {
        const auto maybeSave = [&] {
            if (does_.byHand && One(6)) {
                Wait(20);
                Keep(0, false);
            }
        };
        maybeSave();
        const bool noTrade = does_.carriesThrough && One(3);
        if (!noTrade) {
            for (size_t i = 0; i < now_.hold.size();) {
                Snapshot::Carried& load = now_.hold[i];
                const int good = catalog_.Good(load.item).index;
                const bool gear = catalog_.WareOf(load.item) == fl::Ware::Equipment;
                if (good < 0 || (gear ? !catalog_.HasEquipmentDealer(at_) : index_.Offer(at_, good) == nullptr) || (gear && One(2))) {
                    ++i;
                    continue;
                }
                const int count = does_.partial && load.count > 1 && One(3) ? 1 + static_cast<int>(dice_() % static_cast<unsigned>(load.count)) : load.count;
                const double each = index_.PriceAt(at_, good) * (gear ? fl::kUsedEquipmentRate * load.condition : 1.0);
                Do(at_, false, true, load.item, count, std::round(each * count));
                load.count -= count;
                if (load.count <= 0)
                    now_.hold.erase(now_.hold.begin() + static_cast<std::ptrdiff_t>(i));
                else
                    ++i;
                maybeSave();
            }
            if (!sells_[static_cast<size_t>(at_)].empty() && now_.hold.size() < 5) {
                const int good = Any(sells_[static_cast<size_t>(at_)]);
                const int count = 5 + static_cast<int>(dice_() % 40);
                const double price = std::round(index_.PriceAt(at_, good) * count);
                if (price < now_.pilot.money) {
                    Do(at_, true, true, Item(good), count, -price);
                    Load(Item(good), count);
                }
                maybeSave();
            }
            if (does_.gear && !gear_[static_cast<size_t>(at_)].empty() && One(3)) {
                const int good = Any(gear_[static_cast<size_t>(at_)]);
                const double price = std::round(index_.PriceAt(at_, good));
                if (price < now_.pilot.money) {
                    Do(at_, true, true, Item(good), 1, -price);
                    if (One(2)) {
                        Load(Item(good), 1);
                    } else {
                        Snapshot::Fitted fitted;
                        fitted.item = Item(good);
                        fitted.hardpoint = "HpWeapon0" + std::to_string(dice_() % 9);
                        now_.fitted.push_back(fitted);
                    }
                }
                maybeSave();
            }
            if (does_.gear && !now_.fitted.empty() && catalog_.HasEquipmentDealer(at_) && One(4)) {
                const uint32_t item = now_.fitted.back().item;
                now_.fitted.pop_back();
                Do(at_, false, true, item, 1, std::round(index_.PriceAt(at_, catalog_.Good(item).index) * fl::kUsedEquipmentRate));
                maybeSave();
            }
            if (does_.ships && !ships_[static_cast<size_t>(at_)].empty() && One(6))
                BuyShip();
        }
        if (does_.repairs && !now_.parts.empty() && !One(4)) {
            now_.parts.clear();
            repairedAt_.push_back(at_);
            now_.pilot.money -= 50 + static_cast<double>(dice_() % 3000);
        }
        if (does_.missions && !now_.job.Any() && One(4)) {
            now_.job.type = "DestroyMission";
            now_.job.offeredBy = fl::FactionId("li_p_grp");
            now_.job.against = fl::FactionId("fc_x_grp");
            now_.job.offeredAt = CreateId(now_.pilot.base);
            now_.job.reward = 2000.0 + static_cast<double>(dice_() % 9000);
        }
        if (now_.pilot.money < 200000)
            now_.pilot.money += 900000;  // a cheat, so an income nothing explains
        maybeSave();
    }

    void BuyShip()
    {
        const fl::Good& package = Good(Any(ships_[static_cast<size_t>(at_)]));
        const int hull = index_.goods.FindGood(package.hull);
        const int ship = hull >= 0 ? index_.goods.FindShip(Good(hull).ship) : -1;
        const fl::Thing old = catalog_.Ship(now_.pilot.ship);
        if (ship < 0 || old.index < 0 || old.index == ship)
            return;
        double credits = std::round(fl::kUsedShipRate * index_.PriceAt(-1, catalog_.HullOf(old.index)) - index_.PriceAt(at_, hull));
        if (now_.pilot.money + credits < 100000)
            return;
        now_.pilot.money += credits;
        shipAt_.push_back(at_);
        if (!now_.parts.empty())
            repairedAt_.push_back(at_);
        for (const Snapshot::Fitted& fitted : now_.fitted) {
            const int good = catalog_.Good(fitted.item).index;
            if (good < 0)
                continue;
            const int equipment = index_.goods.FindEquipment(Good(good).equipment.empty() ? Good(good).nickname : Good(good).equipment);
            const std::string kind = equipment >= 0 ? index_.goods.equipment[static_cast<size_t>(equipment)].kind : std::string();
            bool builtIn = false;
            for (const char* one : {"Engine", "Power", "Scanner", "Tractor", "CargoPod"})
                builtIn = builtIn || kind == one;
            Do(at_, false, true, fitted.item, 1, std::round(index_.PriceAt(at_, good) * (builtIn ? fl::kUsedShipRate : fl::kUsedEquipmentRate)));
        }
        now_.fitted.clear();
        now_.pilot.ship = CreateId(index_.goods.ships[static_cast<size_t>(ship)].nickname);
        for (const fl::Good::Addon& addon : package.addons) {
            const int good = index_.goods.FindGood(addon.good);
            if (good < 0 || catalog_.WareOf(Item(good)) != fl::Ware::Equipment)
                continue;
            Do(at_, true, true, Item(good), 1, -std::round(index_.PriceAt(at_, good)));
            Snapshot::Fitted fitted;
            fitted.item = Item(good);
            now_.fitted.push_back(fitted);
        }
        now_.parts.clear();
    }

    void TakeOff()
    {
        Wait(60 + dice_() % 60);
        if (does_.pluginOff)
            return;
        if (does_.forbidden && One(20))
            return;  // after "mission failed" the game leaves the next one out
        if (does_.forbidden)
            for (const char* name : {"Li05_01_Base", "Ku07_02_Base", "Bw01_01_Base", "St03b_01_Base"})
                if (_stricmp(name, now_.pilot.base.c_str()) == 0)
                    return;
        Keep(fl::kAutoSaveTitle, true);
    }

    void Kill(int count)
    {
        const uint32_t ship = CreateId("ge_fighter2");
        for (Snapshot::Tally& tally : now_.killsByShip)
            if (tally.what == ship) {
                tally.count += count;
                now_.pilot.kills += count;
                return;
            }
        now_.killsByShip.push_back({ship, count});
        now_.pilot.kills += count;
    }

    void InSpace()
    {
        const int from = at_ >= 0 ? at_ : -1;
        const std::string system = now_.pilot.system;
        const auto adventures = [&] {
            Wait(100 + dice_() % 400);
            if ((does_.loots || does_.missions) && One(3)) {
                Kill(1 + static_cast<int>(dice_() % 6));
                if (does_.repairs)
                    now_.parts = {{"port_wing", 0.5}};
            }
            if (does_.loots && !now_.killsByShip.empty() && One(3)) {
                if (One(2)) {
                    const int good = Any(sells_[static_cast<size_t>(Any(markets_))]);
                    const int count = 1 + static_cast<int>(dice_() % 8);
                    Load(Item(good), count);
                    Do(-1, true, false, Item(good), count, 0);
                } else {
                    const std::vector<int>& some = gear_[static_cast<size_t>(Any(markets_))];
                    if (!some.empty()) {
                        const int good = Any(some);
                        Load(Item(good), 1, One(4) ? 1.0 : 0.8);
                        Do(-1, true, false, Item(good), 1, 0);
                    }
                }
            }
            if (does_.losesCargo && !now_.hold.empty() && One(5)) {
                const size_t which = dice_() % now_.hold.size();
                const int count = One(2) ? now_.hold[which].count : 1 + static_cast<int>(dice_() % static_cast<unsigned>(now_.hold[which].count));
                Do(-1, false, false, now_.hold[which].item, count, 0);
                now_.hold[which].count -= count;
                if (now_.hold[which].count <= 0)
                    now_.hold.erase(now_.hold.begin() + static_cast<std::ptrdiff_t>(which));
            }
            if (does_.missions && now_.job.Any() && One(2)) {
                now_.pilot.money += now_.job.reward;
                now_.job = Snapshot::Job();
                if (now_.missionsDone.empty())
                    now_.missionsDone.push_back({0, 0});
                ++now_.missionsDone[0].count;
            }
        };
        now_.pilot.base.clear();
        now_.room = 0;
        at_ = -1;
        adventures();
        std::vector<int> near;
        for (const int base : markets_)
            if (base != from && index_.universe.systems[static_cast<size_t>(index_.universe.bases[static_cast<size_t>(base)].system)].nickname == system)
                near.push_back(base);
        const int to = from >= 0 && One(10) ? from : !near.empty() && !One(3) ? Any(near) : Any(markets_);
        const std::string& there = index_.universe.systems[static_cast<size_t>(index_.universe.bases[static_cast<size_t>(to)].system)].nickname;
        if (there != system) {
            now_.pilot.system = there;
            now_.visited.systems.insert(CreateId(there));
            if (!does_.pluginOff)
                Keep(fl::kAutoSaveTitle, true);
            adventures();
        }
        if (does_.console && One(4)) {  // console.dll: "autosave" and "save", in flight
            Keep(One(2) ? fl::kAutoSaveTitle : 0, true);
            Wait(30);
        }
        Arrive(to);
        if (does_.story && One(4)) {  // a mission script saves on Cnd_BaseEnter: no room yet, nothing traded
            Keep(33000 + static_cast<uint32_t>(++storySaves_), true);
            Wait(5);
        }
        if (does_.console && One(4)) {  // the same in a room of the base
            Keep(One(2) ? fl::kAutoSaveTitle : 0, false);
            Wait(5);
        }
    }

    const fl::Index& index_;
    const fl::Catalog& catalog_;
    const Doings does_;
    std::mt19937 dice_;
    std::vector<std::vector<int>> sells_, gear_, ships_;
    std::vector<int> markets_;
    Snapshot now_;
    int at_ = -1;
    int last_ = -1;
    uint64_t clock_ = 134110944000000000ull;
    std::vector<Deed> deeds_;
    std::vector<int> shipAt_, repairedAt_;
    int storySaves_ = 0;
    std::vector<Made> made_;
};

std::vector<Doings> Kinds()
{
    std::vector<Doings> all;
    const auto one = [&all](const char* name) -> Doings& {
        all.push_back(Doings());
        all.back().name = name;
        return all.back();
    };
    one("plain");
    one("sells part of a load").partial = true;
    one("carries through").carriesThrough = true;
    one("loses cargo").losesCargo = true;
    one("loots").loots = true;
    one("missions").missions = true;
    {
        Doings& it = one("repairs");
        it.repairs = it.loots = true;
    }
    one("equipment").gear = true;
    {
        Doings& it = one("ships and equipment");
        it.gear = it.ships = true;
    }
    one("saves by hand").byHand = true;
    one("loads older saves").loadsOlder = true;
    one("quits and loads").quits = true;
    {
        Doings& it = one("bases without autosave");
        it.forbidden = true;
    }
    one("the story saves on landing").story = true;
    one("saves from the console").console = true;
    {
        Doings& it = one("everything");
        it.story = it.console = true;
        it.partial = it.carriesThrough = it.losesCargo = it.loots = it.missions = it.repairs = it.gear = it.ships = it.byHand = it.loadsOlder = it.quits = it.forbidden = true;
    }
    {
        Doings& it = one("everything, without the plugin");
        it.partial = it.carriesThrough = it.losesCargo = it.loots = it.missions = it.repairs = it.gear = it.ships = it.byHand = it.loadsOlder = it.pluginOff = true;
    }
    {
        Doings& it = one("trade alone, without the plugin");
        it.byHand = it.pluginOff = true;
    }
    return all;
}

}  // namespace

TEST(full_c3y_traders_of_every_kind)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Catalog catalog(*index);
    std::printf("    %-34s %6s %6s %6s | wrong base: %4s %6s | no trade at all: %4s %6s\n", "", "links", "trades", "sure", "all", "sure", "all", "sure");
    for (const Doings& does : Kinds()) {
        Trader trader(*index, catalog, does, 4711);
        trader.Fly(2500);
        std::map<std::string, int> examples;
        const Told told = trader.Judge(&examples);
        std::printf("    %-34s %6d %6d %6d | %16d %6d | %21d %6d\n", does.name, told.links, told.trades, told.sure, told.wrongPlace, told.wrongPlaceSure, told.never, told.neverSure);
        if (told.ships + told.repairs > 0)
            std::printf("        ships: %d, %d at the wrong base, %d of them as fact; repairs: %d, %d at the wrong base\n", told.ships, told.shipsWrong, told.shipsWrongSure, told.repairs, told.repairsWrong);
        for (const auto& [text, times] : examples)
            std::printf("        %s\n", text.c_str());
        if (!does.pluginOff && !does.forbidden)
            CHECK_EQ(told.wrongPlaceSure + told.shipsWrongSure + told.neverSure, 0);
    }
}

// The whole way of the plugin: the lineage found from the saves alone, the flights and the ledger along the line.
TEST(full_c3y_nothing_is_counted_twice_or_lost)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Catalog catalog(*index);
    for (const Doings& does : Kinds()) {
        Trader trader(*index, catalog, does, 815);
        trader.Fly(300);
        std::vector<Snapshot> saves;
        int wrongParent = 0;
        for (const Trader::Made& made : trader.All())
            saves.push_back(made.save);
        const fl::Lineage lineage = fl::TraceLineage(saves);
        for (size_t i = 0; i < saves.size(); ++i)
            wrongParent += lineage.parent[i] != trader.All()[i].from;
        int against = static_cast<int>(std::count(lineage.againstClock.begin(), lineage.againstClock.end(), 1));
        const tv::data::History history = tv::data::MakeHistory(catalog, saves);
        double flown = 0.0, events = 0.0;
        std::map<std::pair<uint32_t, bool>, int> toldUnits, trueUnits;
        for (size_t i = 0; i < history.flights.size(); ++i) {
            const fl::Flight& flight = history.flights[i];
            flown += flight.credits;
            if (i > 0)
                CHECK_EQ(flight.first, history.flights[i - 1].last);
            for (const Event& event : flight.events) {
                if (event.kind != EventKind::Began)
                    events += event.credits;
                const bool fitted = event.kind == EventKind::Fitted || event.kind == EventKind::Removed;
                if (event.kind == EventKind::Sold || event.kind == EventKind::Bought)
                    toldUnits[{event.what.id, event.kind == EventKind::Bought}] += event.count;
                else if (fitted)
                    toldUnits[{event.what.id, event.kind == EventKind::Fitted}] += event.traded;
            }
        }
        const fl::Ledger& ledger = history.ledger;
        const double change = saves[static_cast<size_t>(history.line.back())].pilot.money - saves[static_cast<size_t>(history.line.front())].pilot.money;
        CHECK_NEAR(flown, change, 0.01);
        CHECK_NEAR(events, change, 0.01);
        CHECK_NEAR(ledger.first + ledger.goodsSpent + ledger.goodsEarned + ledger.ships + ledger.equipment + ledger.supplies + ledger.missions + ledger.otherIncome + ledger.otherCosts,
                   ledger.last, 0.01);
        int runsSure = 0;
        double earned = 0.0, bookEarned = 0.0;
        for (const fl::Ledger::Run& run : ledger.runs) {
            earned += run.earned;
            runsSure += run.addsUp;
        }
        for (const fl::Ledger::GoodRecord& good : ledger.goods) {
            bookEarned += good.earned;
            CHECK_EQ(good.bought + good.pickedUp - good.sold - good.lost, good.held);
        }
        CHECK_NEAR(bookEarned, ledger.goodsEarned, 0.01);
        std::printf("    %-34s %5zu saves, %4d parents not the true one, %d against the clock; %4zu flights; %4zu runs, %4zu of them sure; earned in runs %.0f of %.0f\n", does.name,
                    saves.size(), wrongParent, against, history.flights.size(), ledger.runs.size(), static_cast<size_t>(runsSure), earned, ledger.goodsEarned);
    }
}

// Only prints: how a flight reads when the game's own saves are all there is.
TEST(full_c3y_how_such_flights_read)
{
    const fl::Index* index = fulldata::Install();
    if (index == nullptr)
        return;
    const fl::Catalog catalog(*index);
    const fl::Narrator narrator(catalog);
    for (const Doings& does : Kinds()) {
        if (std::string(does.name) != "plain" && std::string(does.name) != "saves by hand" && std::string(does.name) != "everything")
            continue;
        Trader trader(*index, catalog, does, 99);
        trader.Fly(12);
        std::vector<Snapshot> saves;
        for (const Trader::Made& made : trader.All())
            saves.push_back(made.save);
        const tv::data::History history = tv::data::MakeHistory(catalog, saves);
        std::printf("    ---- %s\n", does.name);
        for (size_t i = 0; i < history.flights.size() && i < 6; ++i) {
            const fl::Flight& flight = history.flights[i];
            const fl::FlightWords words = narrator.Tell(flight);
            std::printf("    %zu. %s | %s\n", i + 1, words.route.c_str(), fl::ChangeText(flight.credits).c_str());
            for (const fl::Chapter& chapter : words.chapters) {
                std::printf("       %s\n", fl::TextOf(chapter.title).c_str());
                for (const fl::EventLine& line : chapter.lines)
                    std::printf("          %s\n", fl::TextOf(line).c_str());
            }
        }
        for (const fl::Ledger::Run& run : history.ledger.runs)
            std::printf("    run: %d %s, %s > %s: %s, %d trip(s), %s%s\n", run.units, run.good.name.c_str(), run.from.baseName.c_str(), run.to.baseName.c_str(), fl::ChangeText(run.Profit()).c_str(), run.trips,
                        fl::PlayedText(run.seconds).c_str(), run.addsUp ? "" : ", a guess");
    }
}
