#include "made_up_career.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <utility>

#include "fldata/flhash.h"

namespace {

using fl::Snapshot;

class Storyteller {
public:
    Storyteller(const fl::Index& index, const CareerPlan& plan) : index_(index), plan_(plan), dice_(plan.seed)
    {
        for (size_t base = 0; base < index.markets.bases.size(); ++base)
            if (!index.markets.bases[base].goods.empty())
                markets_.push_back(static_cast<int>(base));
    }

    void Tell(const std::function<void(const Snapshot&)>& each)
    {
        each_ = &each;
        clock_ = 134110944000000000ull;  // a Christmas Day
        Snapshot now = NewGame();
        Snapshot otherGame;              // where the game put aside was left
        bool two = false;
        while (made_ < plan_.saves) {
            if (plan_.newGameEvery > 0 && made_ > 0 && One(plan_.newGameEvery)) {
                Snapshot next = two ? otherGame : NewGame();
                otherGame = last_.back();
                now = std::move(next);
                last_.clear();
                two = true;
            } else if (plan_.goesBackEvery > 0 && last_.size() == 4 && One(plan_.goesBackEvery)) {
                now = last_[dice_() % 3];
            }
            const int story = now.pilot.missionNum;
            Fly(&now);
            // Each point of the story saves the game once, under a title of its own.
            Keep(&now, "AutoSave.fl", now.pilot.missionNum == story ? fl::kAutoSaveTitle : 1700u + static_cast<uint32_t>(story));
            if (One(3)) {  // walks about at the base, buys a thing or two, and saves by hand
                now.room = 5000;
                Wait(&now, 60 + dice_() % 200);
                Buy(&now);
                Keep(&now, "Save" + std::to_string(1000 + dice_() % 9000) + ".fl", 0);
            }
        }
    }

private:
    bool One(int in) { return dice_() % static_cast<unsigned>(in) == 0; }
    double Part() { return static_cast<double>(dice_() % 1000) / 1000.0; }
    template <class List> auto& Any(List& list) { return list[dice_() % list.size()]; }

    Snapshot NewGame()
    {
        Snapshot save;
        save.pilot.name = "Trent";
        save.pilot.money = 500.0;
        save.pilot.missionNum = 0;
        save.pilot.mission = "Mission_01a";
        for (size_t i = 0; i < 55; ++i) {
            const std::vector<fl::Faction>& known = index_.factions.factions;
            fl::Pilot::Standing standing;
            standing.faction = i < known.size() ? known[i].nickname : "xx_" + std::to_string(i) + "_grp";
            standing.value = Rounded(Part() - 0.5);
            save.pilot.standing.push_back(standing);
        }
        for (uint32_t gate = 0; gate < 38; ++gate)
            save.pilot.lockedGates.insert(fl::CreateId("gate_" + std::to_string(gate)));
        if (!index_.goods.ships.empty())
            save.pilot.ship = fl::CreateId(index_.goods.ships[0].nickname);
        for (int i = 0; i < 27; ++i) {
            Snapshot::Fitted fitted;
            fitted.item = fl::CreateId("fitted_" + std::to_string(i));
            fitted.hardpoint = i % 4 == 0 ? "" : "HpRunningLight0" + std::to_string(i);
            save.fitted.push_back(fitted);
        }
        for (uint32_t i = 0; i < 60; ++i) {  // the diary of the story
            fl::LogText line;
            line.id = 20000 + i;
            save.log.push_back(line);
        }
        save.worthGoal = -1.0;
        save.affiliation = "li_n_grp";
        save.gameSeconds = 100.0;
        const int home = markets_.empty() ? -1 : markets_[0];
        Land(&save, home);
        Explore(&save, 250);
        return save;
    }

    static double Rounded(double value) { return std::round(std::clamp(value, -0.91, 0.91) * 1e5) / 1e5; }

    void Wait(Snapshot* save, unsigned seconds)
    {
        save->pilot.secondsPlayed += seconds;
        save->gameSeconds += seconds + Part() * 0.5;
        clock_ += (static_cast<uint64_t>(seconds) + 20) * 10000000ull + dice_() % 10000000;
    }

    void Land(Snapshot* save, int base)
    {
        if (base < 0)
            return;
        const fl::Base& at = index_.universe.bases[static_cast<size_t>(base)];
        const std::string& system = index_.universe.systems[static_cast<size_t>(at.system)].nickname;
        save->pilot.base = at.nickname;
        save->pilot.system = system;
        save->visited.bases.insert(fl::CreateId(at.nickname));
        save->visited.systems.insert(fl::CreateId(system));
        save->room = 0;
    }

    void Explore(Snapshot* save, int count)
    {
        for (int i = 0; i < count; ++i) {
            Snapshot::Mark mark;
            mark.what = 0x80000000u | (dice_() >> 2);
            mark.flags = One(3) ? 41 : 1;
            const auto place = std::lower_bound(save->map.begin(), save->map.end(), mark.what, [](const Snapshot::Mark& a, uint32_t b) { return a.what < b; });
            if (place == save->map.end() || place->what != mark.what)
                save->map.insert(place, mark);
        }
    }

    void Buy(Snapshot* save)
    {
        const int base = index_.universe.FindBase(save->pilot.base);
        if (base < 0)
            return;
        for (const fl::MarketGood& offer : index_.markets.bases[static_cast<size_t>(base)].goods) {
            const fl::Good& good = index_.goods.goods[static_cast<size_t>(offer.good)];
            if (!offer.sells || good.category != fl::GoodCategory::Commodity || !One(3))
                continue;
            const double price = index_.PriceAt(base, offer.good);
            const int count = price > 0.0 ? static_cast<int>(std::min(40.0, save->pilot.money / price)) : 0;
            if (count <= 0)
                continue;
            Snapshot::Carried load;
            load.item = fl::CreateId(good.equipment.empty() ? good.nickname : good.equipment);
            load.count = count;
            save->hold.push_back(load);
            save->pilot.cargo.push_back({load.item, load.count});
            save->pilot.money = std::floor(save->pilot.money - price * count);
            return;
        }
    }

    void Fly(Snapshot* save)
    {
        if (save->room != 0 || One(2))
            Buy(save);
        const bool sells = !save->hold.empty();
        if (!markets_.empty())
            Land(save, Any(markets_));
        Wait(save, 300 + dice_() % 900);
        const double room = 1.0 - static_cast<double>(save->map.size()) / 8000.0;
        Explore(save, static_cast<int>(12.0 * room * Part() + 0.5));
        if (One(4)) {
            // A jump hole that was flown through.
            const std::vector<fl::Jump>& jumps = index_.universe.jumps;
            if (!jumps.empty())
                save->visited.holes.insert(fl::CreateId(Any(jumps).nickname));
        }
        if (sells) {
            save->pilot.money += std::floor(400.0 + 4000.0 * Part());
            save->hold.clear();
            save->pilot.cargo.clear();
        }
        if (!index_.goods.ships.empty()) {
            for (unsigned kinds = dice_() % 4; kinds > 0; --kinds) {
                const uint32_t ship = fl::CreateId(Any(index_.goods.ships).nickname);
                const int count = 1 + static_cast<int>(dice_() % 4);
                auto tally = std::find_if(save->killsByShip.begin(), save->killsByShip.end(), [&](const Snapshot::Tally& one) { return one.what == ship; });
                if (tally == save->killsByShip.end())
                    tally = save->killsByShip.insert(tally, Snapshot::Tally{ship, 0});
                tally->count += count;
                save->pilot.kills += count;
                for (int faction = 0; faction < 8; ++faction) {
                    double& value = Any(save->pilot.standing).value;
                    value = Rounded(value + (Part() - 0.5) * 0.06);
                }
            }
        }
        save->parts.clear();
        if (One(3))
            save->parts.push_back({"port_wing_lod1", Rounded(Part())});
        if (One(3)) {  // a mission from the board
            const uint32_t kind = dice_() % 4;
            auto tally = std::find_if(save->missionsDone.begin(), save->missionsDone.end(), [&](const Snapshot::Tally& one) { return one.what == kind; });
            if (tally == save->missionsDone.end())
                tally = save->missionsDone.insert(tally, Snapshot::Tally{kind, 0});
            ++tally->count;
            ++save->pilot.missionsDone;
            save->pilot.money += 2000.0 + dice_() % 9000;
            while (save->log.size() > 60)
                save->log.erase(save->log.begin());
            for (uint32_t i = 0; i < 6; ++i) {
                fl::LogText line;
                line.id = 30000 + i;
                line.values = {{'F', 196846 + dice_() % 50}, {'S', dice_()}, {'d', 1 + dice_() % 9}};
                save->log.insert(save->log.begin(), line);
            }
        }
        save->pilot.rank = std::max(save->pilot.rank, std::min(38, static_cast<int>(std::log2(1.0 + save->pilot.money / 1000.0) * 2.0)));
        save->x = std::round(Part() * 1e6) / 10.0;
        save->z = std::round(Part() * -1e6) / 10.0;
        if (One(60) && save->pilot.missionNum < 41)
            save->pilot.mission = "Mission_" + std::to_string(++save->pilot.missionNum);
    }

    void Keep(Snapshot* now, const std::string& file, uint32_t title)
    {
        if (made_ == plan_.saves)
            return;
        now->file = file;
        now->savedAt = clock_;
        now->pilot.description = title;
        now->pilot.title = title == 0 ? "Before the flight number " + std::to_string(made_) : "";
        now->content = (static_cast<uint64_t>(dice_()) << 32) + static_cast<uint64_t>(made_);
        ++made_;
        if (last_.size() == 4)
            last_.erase(last_.begin());
        last_.push_back(*now);
        (*each_)(*now);
    }

    const fl::Index& index_;
    const CareerPlan plan_;
    std::mt19937 dice_;
    std::vector<int> markets_;
    uint64_t clock_ = 0;
    int made_ = 0;
    std::vector<Snapshot> last_;  // the last four of this game
    const std::function<void(const Snapshot&)>* each_ = nullptr;
};

}  // namespace

void TellCareer(const fl::Index& index, const CareerPlan& plan, const std::function<void(const fl::Snapshot&)>& each)
{
    Storyteller(index, plan).Tell(each);
}

std::vector<fl::Snapshot> MakeUpCareer(const fl::Index& index, const CareerPlan& plan)
{
    std::vector<fl::Snapshot> saves;
    TellCareer(index, plan, [&saves](const fl::Snapshot& save) { saves.push_back(save); });
    return saves;
}
