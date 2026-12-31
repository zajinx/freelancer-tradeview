#include "ledger.h"

#include <algorithm>
#include <deque>
#include <map>
#include <set>
#include <tuple>
#include <utility>

#include "ini_reader.h"

namespace fl {
namespace {

// Some of a good, loaded at one time and place.
struct Lot {
    Ledger::Run::Origin origin = Ledger::Run::Origin::Bought;
    Place from;
    int units = 0;
    double unitCost = 0.0;
    double loadedAt = 0.0;  // time played
    int stretch = -1;       // which stretch it was loaded in: tells trips apart
    bool addsUp = true;
};

// When in time played an event was, as near as the snapshots tell. What was done before leaving
// was done by the time of the save before; the time of anything in between is not known, so a trip
// is counted as long as it can have been.
double LoadedAt(const Snapshot& before, const Snapshot& after, const Event& event, bool flown)
{
    return event.when == When::AtEnd || !flown ? after.pilot.secondsPlayed : before.pilot.secondsPlayed;
}
double SoldAt(const Snapshot& before, const Snapshot& after, const Event& event, bool flown)
{
    return event.when == When::AtStart && flown ? before.pilot.secondsPlayed : after.pilot.secondsPlayed;
}

class Books {
public:
    Books(const Catalog& catalog, Ledger* ledger) : catalog_(catalog), ledger_(ledger) {}

    void Begin(const Snapshot& first)
    {
        for (const Snapshot::Carried& load : first.hold) {
            if (load.mission || catalog_.WareOf(load.item) != Ware::Commodity)
                continue;
            Lot lot;
            lot.origin = Ledger::Run::Origin::Unknown;
            lot.units = load.count;
            lot.loadedAt = first.pilot.secondsPlayed;
            lots_[load.item].push_back(lot);
            Record(catalog_.Good(load.item));
        }
    }

    void Load(const Event& event, double at, int stretch)
    {
        Ledger::GoodRecord& record = Record(event.what);
        Lot lot;
        lot.origin = event.kind == EventKind::Bought ? Ledger::Run::Origin::Bought : Ledger::Run::Origin::PickedUp;
        lot.from = event.place;
        lot.units = event.count;
        lot.unitCost = event.count > 0 ? -event.credits / event.count : 0.0;
        lot.loadedAt = at;
        lot.stretch = stretch;
        lot.addsUp = (event.money == Money::AddsUp && event.PlaceIsKnown()) || event.kind != EventKind::Bought;
        lots_[event.what.id].push_back(lot);
        (event.kind == EventKind::Bought ? record.bought : record.pickedUp) += event.count;
        record.spent -= event.credits;
    }

    void Sell(const Event& event, double at, int stretch)
    {
        Ledger::GoodRecord& record = Record(event.what);
        record.sold += event.count;
        record.earned += event.credits;
        const double each = event.count > 0 ? event.credits / event.count : 0.0;
        for (const Lot& lot : Take(event.what.id, event.count)) {
            Ledger::Run& run = RunOf(event.what, lot, event.place);
            run.units += lot.units;
            run.spent += lot.unitCost * lot.units;
            run.earned += each * lot.units;
            run.addsUp = run.addsUp && lot.addsUp && event.money == Money::AddsUp && event.PlaceIsKnown();
            // Two lots loaded on one stretch and sold on another made the one trip.
            if (trips_[&run].insert({lot.stretch, stretch}).second) {
                ++run.trips;
                run.seconds += std::max(0.0, at - lot.loadedAt);
            }
        }
    }

    void Lose(const Event& event)
    {
        Record(event.what).lost += event.count;
        Take(event.what.id, event.count);
    }

    void Finish()
    {
        for (auto& [item, record] : records_) {
            for (const Lot& lot : lots_[item]) {
                record.held += lot.units;
                record.heldCost += lot.unitCost * lot.units;
                record.heldFree += lot.origin == Ledger::Run::Origin::Bought ? 0 : lot.units;
            }
            ledger_->goods.push_back(record);
        }
        for (const auto& [key, run] : runs_)
            ledger_->runs.push_back(run);
        std::sort(ledger_->runs.begin(), ledger_->runs.end(), [](const Ledger::Run& a, const Ledger::Run& b) {
            if (a.Profit() != b.Profit())
                return a.Profit() > b.Profit();
            const auto key = [](const Ledger::Run& run) { return std::tie(run.good.name, run.from.baseName, run.to.baseName, run.good.id); };
            return key(a) < key(b);  // so that the order never wobbles
        });
        std::sort(ledger_->goods.begin(), ledger_->goods.end(), [](const Ledger::GoodRecord& a, const Ledger::GoodRecord& b) {
            const double x = a.earned + a.spent, y = b.earned + b.spent;
            return x != y ? x > y : LessNoCase(a.good.name, b.good.name);
        });
    }

private:
    using RunKey = std::tuple<uint32_t, int, int, int>;  // good, origin, from, to

    Ledger::GoodRecord& Record(const Thing& good)
    {
        Ledger::GoodRecord& record = records_[good.id];
        record.good = good;
        return record;
    }

    Ledger::Run& RunOf(const Thing& good, const Lot& lot, const Place& to)
    {
        Ledger::Run& run = runs_[RunKey(good.id, static_cast<int>(lot.origin), lot.from.base, to.base)];
        run.good = good;
        run.origin = lot.origin;
        run.from = lot.from;
        run.to = to;
        return run;
    }

    // Takes units out of the hold, those loaded first before the others, split by where they came from.
    std::vector<Lot> Take(uint32_t item, int units)
    {
        std::vector<Lot> taken;
        std::deque<Lot>& hold = lots_[item];
        while (units > 0 && !hold.empty()) {
            Lot part = hold.front();
            part.units = std::min(part.units, units);
            units -= part.units;
            hold.front().units -= part.units;
            if (hold.front().units <= 0)
                hold.pop_front();
            taken.push_back(part);
        }
        return taken;
    }

    const Catalog& catalog_;
    Ledger* ledger_;
    std::map<uint32_t, std::deque<Lot>> lots_;
    std::map<uint32_t, Ledger::GoodRecord> records_;
    std::map<RunKey, Ledger::Run> runs_;  // a map: what it holds stays where it is
    std::map<const Ledger::Run*, std::set<std::pair<int, int>>> trips_;
};

}  // namespace

Ledger MakeLedger(const Catalog& catalog, const std::vector<Snapshot>& snapshots, const std::vector<Stretch>& stretches)
{
    Ledger ledger;
    if (stretches.empty())
        return ledger;
    const Snapshot& first = snapshots[static_cast<size_t>(stretches.front().after)];
    const Snapshot& last = snapshots[static_cast<size_t>(stretches.back().after)];
    ledger.first = first.pilot.money;
    ledger.last = last.pilot.money;
    ledger.seconds = last.pilot.secondsPlayed - first.pilot.secondsPlayed;

    Books books(catalog, &ledger);
    books.Begin(first);
    for (size_t i = 0; i < stretches.size(); ++i) {
        const Stretch& stretch = stretches[i];
        if (stretch.before < 0)
            continue;
        const Snapshot& before = snapshots[static_cast<size_t>(stretch.before)];
        const Snapshot& after = snapshots[static_cast<size_t>(stretch.after)];
        const bool flown = std::any_of(stretch.events.begin(), stretch.events.end(), [](const Event& event) {
            return event.when == When::Flight || event.when == When::AtEnd || event.kind == EventKind::Left;
        });
        const int number = static_cast<int>(i);
        // What is left over beside an amount that was only worked out is worked out itself.
        const bool guessed = std::any_of(stretch.events.begin(), stretch.events.end(), [](const Event& event) { return event.money == Money::Estimated; });
        const auto add = [](double credits, bool guess, double* sum, bool* about) {
            *sum += credits;
            *about = *about || (guess && credits != 0.0);
        };
        Ledger::Guessed* const about = &ledger.guessed;
        for (const Event& event : stretch.events) {
            const bool guess = event.money == Money::Estimated;
            const bool commodity = event.ware == Ware::Commodity && !event.forMission;
            switch (event.kind) {
            case EventKind::Bought:
            case EventKind::PickedUp:
                if (commodity)
                    books.Load(event, LoadedAt(before, after, event, flown), number);
                break;
            case EventKind::Sold:
                if (commodity)
                    books.Sell(event, SoldAt(before, after, event, flown), number);
                break;
            case EventKind::Lost:
                if (commodity)
                    books.Lose(event);
                break;
            case EventKind::ShipChanged:
                add(event.credits, guess, &ledger.ships, &about->ships);
                break;
            case EventKind::MissionDone:
                ledger.missions += event.credits;
                break;
            case EventKind::OtherMoney:
                if (event.credits > 0.0)
                    add(event.credits, guessed, &ledger.otherIncome, &about->otherIncome);
                else
                    add(event.credits, guessed, &ledger.otherCosts, &about->otherCosts);
                break;
            default:
                break;
            }
            if (event.ware == Ware::Commodity && event.credits > 0.0)
                add(event.credits, guess, &ledger.goodsEarned, &about->goodsEarned);
            if (event.ware == Ware::Commodity && event.credits < 0.0)
                add(event.credits, guess, &ledger.goodsSpent, &about->goodsSpent);
            if (event.ware == Ware::Equipment)
                add(event.credits, guess, &ledger.equipment, &about->equipment);
            if (event.ware == Ware::Supplies)
                add(event.credits, guess, &ledger.supplies, &about->supplies);
        }
    }
    books.Finish();
    return ledger;
}

}  // namespace fl
