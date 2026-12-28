#include "repplan.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <tuple>

#include "doubles.h"
#include "ini_reader.h"
#include "lore.h"

namespace fl {
namespace {

// Standings are sums of small steps, so one that should be exactly at a mark can miss it by a
// hair. Within this much of it, it counts as at the mark.
constexpr double kHair = 1e-6;

// The same for putting numbers in order: compared by whole hairs, so that two that differ only by
// what adding up does to them are equal, and three always have one order.
long long Hairs(double value) { return std::llround(value / kHair); }

// Whether the story has set a standing past what the pilot can reach. The first act of any kind then
// brings it back to the limit (ApplyChange), whatever that act is worth by itself; so in each of the
// counts below that act is one, and the rest are counted from where it leaves the standing.
bool PastTheLimit(double standing) { return WithinLimits(standing) != standing; }

// How many steps up from `standing` until the faction is not hostile any more (at the mark it
// still is), and until it is friendly (at the mark it is).
int StepsToNeutral(double standing, double step)
{
    if (AttitudeAt(standing) != Attitude::Hostile)
        return 0;
    if (step <= 0.0)
        return -1;
    if (PastTheLimit(standing))
        return 1 + StepsToNeutral(WithinLimits(standing + step), step);
    return static_cast<int>(std::floor((kHostileStanding - standing) / step + kHair)) + 1;
}

int StepsToFriendly(double standing, double step)
{
    if (AttitudeAt(standing) == Attitude::Friendly)
        return 0;
    if (step <= 0.0)
        return -1;
    if (PastTheLimit(standing))
        return 1 + StepsToFriendly(WithinLimits(standing + step), step);
    return std::max(1, static_cast<int>(std::ceil((kBribedStanding - standing) / step - kHair)));
}

// How many ships of a faction the pilot can destroy until it is hostile.
int ShipsToHostile(double standing, double perShip)
{
    if (AttitudeAt(standing) == Attitude::Hostile)
        return 0;
    if (perShip >= 0.0)
        return -1;
    if (PastTheLimit(standing))
        return 1 + ShipsToHostile(WithinLimits(standing + perShip), perShip);
    return std::max(1, static_cast<int>(std::ceil((standing - kHostileStanding) / -perShip - kHair)));
}

// Ships dock with an object in space. Some bases of the game's list have none; what the files say
// about their people is never of use to anyone.
bool CanBeDockedAt(const Index& index, int base)
{
    return index.baseOwner[static_cast<size_t>(base)] >= 0 || !index.universe.bases[static_cast<size_t>(base)].owner.empty();
}

bool Lacks(const RepPlace& place, Need need)
{
    return std::any_of(place.first.begin(), place.first.end(), [need](const Hurdle& hurdle) { return hurdle.need == need; });
}

class Planner {
public:
    Planner(const Index& index, const RepRules& rules, const RepQuery& query)
        : index_(index), rules_(rules), query_(query), pilot_(*query.pilot), standings_(StandingsOf(index, *query.pilot)),
          stage_(StageDifficulty(rules, StoryReached(query.pilot->mission, query.pilot->missionNum))),
          storyMission_(StoryMissionUnderWay(query.pilot->mission, query.pilot->missionNum))
    {
        JumpFilter filter;
        filter.gatesOnly = query.gatesOnly;
        filter.avoidLocked = query.avoidLocked;
        filter.known = query.known;
        filter.closed = &pilot_.closedJumps;
        hops_ = CountHops(index.universe, filter);
    }

    RepPlan Plan() const
    {
        RepPlan plan;
        plan.faction = query_.faction;
        plan.standing = StandingWith(query_.faction);
        plan.attitude = AttitudeAt(plan.standing);
        plan.bribe = Bribe(query_.faction);
        plan.jobs = Jobs(query_.faction);

        const int factions = static_cast<int>(rules_.effects.size());
        for (int with = 0; with < factions; ++with) {
            if (with == query_.faction)
                continue;
            const RepWay fight = Fight(with);
            if (fight.state != WayState::None && fight.state != WayState::NotNeeded)
                plan.fights.push_back(fight);
            if (EffectsOf(with).ShareOf(query_.faction) <= 0.0)
                continue;
            for (const RepWay& way : {Bribe(with), Jobs(with)})
                if ((way.state == WayState::Open || way.state == WayState::Blocked) && Gains(way))
                    plan.detours.push_back(way);
        }
        std::stable_sort(plan.fights.begin(), plan.fights.end(), [this](const RepWay& a, const RepWay& b) {
            // With those who are hostile already there is the least to lose.
            const bool hostileA = AttitudeAt(StandingWith(a.with)) == Attitude::Hostile;
            const bool hostileB = AttitudeAt(StandingWith(b.with)) == Attitude::Hostile;
            if (a.state == b.state && hostileA != hostileB)
                return hostileA;
            return Better(a, b);
        });
        std::stable_sort(plan.detours.begin(), plan.detours.end(), [this](const RepWay& a, const RepWay& b) { return Better(a, b); });
        plan.moreFights = Cut(&plan.fights, query_.fights);
        plan.moreDetours = Cut(&plan.detours, query_.detours);
        return plan;
    }

private:
    double StandingWith(int faction) const { return standings_[static_cast<size_t>(faction)]; }

    const RepEffects& EffectsOf(int faction) const
    {
        static const RepEffects none;
        return static_cast<size_t>(faction) < rules_.effects.size() ? rules_.effects[static_cast<size_t>(faction)] : none;
    }

    template <class T>
    static int Cut(std::vector<T>* list, size_t limit)
    {
        const size_t more = list->size() > limit ? list->size() - limit : 0;
        list->resize(list->size() - more);
        return static_cast<int>(more);
    }

    // Usable ways first, then by what they gain, then the nearer one (one that no way leads to, or
    // that is nowhere in particular, is the farthest), then by name.
    bool Better(const RepWay& a, const RepWay& b) const
    {
        if (a.state != b.state)
            return a.state < b.state;  // in the order of WayState: open, blocked, not found
        const long long gainA = Hairs(a.Gain()), gainB = Hairs(b.Gain());
        if (gainA != gainB)
            return gainA > gainB;
        const auto jumps = [](const RepWay& way) {
            return way.places.empty() || way.places[0].jumps < 0 ? std::numeric_limits<int>::max() : way.places[0].jumps;
        };
        if (jumps(a) != jumps(b))
            return jumps(a) < jumps(b);
        const std::string &nameA = index_.factionNames[static_cast<size_t>(a.with)], &nameB = index_.factionNames[static_cast<size_t>(b.with)];
        if (LessNoCase(nameA, nameB) || LessNoCase(nameB, nameA))
            return LessNoCase(nameA, nameB);
        return std::tie(a.with, a.kind) < std::tie(b.with, b.kind);
    }

    // --- what a way does ---------------------------------------------------------------------------
    // `change` in the regard of way->with, once or as often as it takes.
    void SetEffect(RepWay* way, double change, bool once) const
    {
        const int asked = query_.faction;
        way->before = way->after = StandingWith(asked);
        way->gain = 0.0;
        way->others = ApplyChange(rules_, way->with, change, standings_);
        const auto own = std::find_if(way->others.begin(), way->others.end(),
                                      [asked](const StandingChange& c) { return c.faction == asked; });
        if (own != way->others.end()) {
            way->after = own->after;
            way->gain = own->each;
            way->others.erase(own);
        }
        // By what the deed itself is worth to them, for the page shows only the first few: any deed brings those whom
        // the story has set past the limit back to it.
        std::stable_sort(way->others.begin(), way->others.end(),
                         [](const StandingChange& a, const StandingChange& b) { return Hairs(std::fabs(a.each)) > Hairs(std::fabs(b.each)); });

        if (once) {
            way->untilNeutral = AttitudeAt(way->before) != Attitude::Hostile ? 0 : AttitudeAt(way->after) != Attitude::Hostile ? 1 : -1;
            way->untilFriendly = AttitudeAt(way->before) == Attitude::Friendly ? 0 : AttitudeAt(way->after) == Attitude::Friendly ? 1 : -1;
            return;
        }
        const double step = way->with == asked ? change : Times(change, EffectsOf(way->with).ShareOf(asked));
        way->untilNeutral = StepsToNeutral(way->before, step);
        way->untilFriendly = StepsToFriendly(way->before, step);
    }

    // A standing can lie a hair below the limit, and that hair is not worth a ship.
    static bool Gains(const RepWay& way) { return Hairs(way.Gain()) > 0; }

    // The way there is no use for: the standing it would raise is as high as it goes.
    static void SetNotNeeded(RepWay* way)
    {
        way->state = WayState::NotNeeded;
        way->after = way->before;
        way->gain = 0.0;
        way->others.clear();
        way->places.clear();
        way->morePlaces = way->unknownPlaces = 0;
    }

    // --- where -------------------------------------------------------------------------------------
    // A place, with what keeps the pilot from getting there and landing. `base` -1: just the system.
    RepPlace PlaceAt(int system, int base) const
    {
        RepPlace place;
        place.system = system;
        place.base = base;
        if (pilot_.system >= 0) {
            place.jumps = hops_.Count(pilot_.system, system);
            if (place.jumps < 0)
                place.first.push_back({Need::WayThere, -1, 0.0, 0.0});
        }
        if (base < 0 || base == pilot_.base)
            return place;
        if (pilot_.Closed(base))
            place.first.push_back({Need::ClosedByStory, -1, 0.0, 0.0});
        double owner = 0.0;
        if (StandingAt(index_, pilot_, base, &owner) && AttitudeAt(owner) == Attitude::Hostile)
            place.first.push_back({Need::OwnerNotHostile, index_.baseOwner[static_cast<size_t>(base)], owner, kHostileStanding});
        return place;
    }

    static void SetPerson(const RepPerson& person, RepPlace* place)
    {
        place->person = true;
        place->staff = person.staff;
        place->idsPerson = person.idsName;
        place->personFaction = person.faction;
        place->room = person.room;
    }

    // Of two sellers or jobs at one base: the one with fewer hurdles, then the one that is always
    // there or needs no one at all, then the cheaper.
    static void Keep(RepPlace&& candidate, bool* any, RepPlace* best)
    {
        const auto rank = [](const RepPlace& p) { return std::make_tuple(p.first.size(), p.person && !p.staff, p.cost); };
        if (!*any || rank(candidate) < rank(*best))
            *best = std::move(candidate);
        *any = true;
    }

    // Takes note of a place, or only of its existence if the pilot has not found it.
    void Add(RepPlace&& place, RepWay* way) const
    {
        const bool known = query_.known == nullptr || (place.base >= 0 ? query_.known->Base(place.base) : query_.known->System(place.system));
        if (known)
            way->places.push_back(std::move(place));
        else
            ++way->unknownPlaces;
    }

    // Puts the places in order and says what they make of the way.
    void Settle(RepWay* way) const
    {
        const auto name = [this](const RepPlace& p) -> const std::string& {
            return p.base >= 0 ? index_.baseNames[static_cast<size_t>(p.base)] : index_.systemNames[static_cast<size_t>(p.system)];
        };
        std::stable_sort(way->places.begin(), way->places.end(), [&](const RepPlace& a, const RepPlace& b) {
            if (a.first.size() != b.first.size())
                return a.first.size() < b.first.size();
            const bool lostA = Lacks(a, Need::WayThere), lostB = Lacks(b, Need::WayThere);
            if (lostA != lostB)
                return lostB;
            if (a.jumps != b.jumps)
                return a.jumps < b.jumps;
            if (LessNoCase(name(a), name(b)) || LessNoCase(name(b), name(a)))
                return LessNoCase(name(a), name(b));
            return std::tie(a.system, a.base) < std::tie(b.system, b.base);
        });
        way->state = way->places.empty() ? (way->unknownPlaces > 0 ? WayState::NotFound : WayState::None)
                     : way->places.front().Usable() ? WayState::Open
                                                    : WayState::Blocked;
        way->morePlaces = Cut(&way->places, query_.places);
    }

    // --- the three kinds ---------------------------------------------------------------------------
    RepWay Bribe(int with) const
    {
        RepWay way;
        way.kind = WayKind::Bribe;
        way.with = with;
        const double standing = StandingWith(with);
        SetEffect(&way, std::max(0.0, kBribedStanding - standing), true);
        // The sum can end a hair beside the mark, which would then read as "not friendly".
        if (standing < kBribedStanding) {
            if (with == query_.faction) {
                way.after = kBribedStanding;
                way.gain = way.after - way.before;
                way.untilFriendly = 1;
            }
            for (StandingChange& change : way.others)
                if (change.faction == with)
                    change.after = kBribedStanding;
        }

        for (const RepBase& at : rules_.bases) {
            if (!CanBeDockedAt(index_, at.base))
                continue;
            bool any = false;
            RepPlace best;
            for (const RepPerson& person : at.people) {
                for (const RepPerson::Bribe& bribe : person.bribes) {
                    if (bribe.faction != with)
                        continue;
                    RepPlace place = PlaceAt(index_.universe.bases[static_cast<size_t>(at.base)].system, at.base);
                    SetPerson(person, &place);
                    place.cost = BribePrice(bribe.price, standing);
                    if (!person.staff && StandingWith(person.faction) < kTalkStanding)
                        place.first.push_back({Need::SellerWilling, person.faction, StandingWith(person.faction), kTalkStanding});
                    if (place.cost > pilot_.money)
                        place.first.push_back({Need::Credits, -1, pilot_.money, place.cost});
                    Keep(std::move(place), &any, &best);
                }
            }
            if (any)
                Add(std::move(best), &way);
        }
        Settle(&way);
        if (standing >= kBribedStanding && way.state != WayState::None)
            SetNotNeeded(&way);
        return way;
    }

    RepWay Jobs(int with) const
    {
        RepWay way;
        way.kind = WayKind::Jobs;
        way.with = with;
        const double standing = StandingWith(with);
        SetEffect(&way, EffectsOf(with).missionDone, false);

        for (const RepBase& at : rules_.bases) {
            if (!CanBeDockedAt(index_, at.base))
                continue;
            bool any = false;
            RepPlace best;
            const auto consider = [&](const JobRange& range, const RepPerson* person) {
                RepPlace place = PlaceAt(index_.universe.bases[static_cast<size_t>(at.base)].system, at.base);
                if (person != nullptr)
                    SetPerson(*person, &place);
                if (person != nullptr ? standing < kTalkStanding : standing <= kBoardStanding)
                    place.first.push_back({Need::JobStanding, with, standing, person != nullptr ? kTalkStanding : kBoardStanding});
                if (!OfferedAt(stage_, range))
                    place.first.push_back({Need::LaterInStory, -1, 0.0, 0.0});
                if (storyMission_)
                    place.first.push_back({Need::StoryMission, -1, 0.0, 0.0});
                Keep(std::move(place), &any, &best);
            };
            if (at.boardMost > 0)
                for (const RepBase::Offer& offer : at.board)
                    if (offer.faction == with)
                        consider(offer.range, nullptr);
            for (const RepPerson& person : at.people)
                if (person.faction == with)
                    for (const JobRange& range : person.jobs)
                        consider(range, &person);
            if (any)
                Add(std::move(best), &way);
        }
        Settle(&way);
        if (!Gains(way) && way.state != WayState::None)
            SetNotNeeded(&way);
        return way;
    }

    RepWay Fight(int with) const
    {
        RepWay way;
        way.kind = WayKind::Fight;
        way.with = with;
        const double change = EffectsOf(with).shipDestroyed;
        if (Times(change, EffectsOf(with).ShareOf(query_.faction)) <= 0.0)
            return way;  // it would not please the one asked about
        SetEffect(&way, change, false);
        for (size_t system = 0; system < index_.systemFactions.size(); ++system) {
            const std::vector<int>& flying = index_.systemFactions[system];
            if (!std::binary_search(flying.begin(), flying.end(), with))
                continue;
            RepPlace place = PlaceAt(static_cast<int>(system), -1);
            if (storyMission_)
                place.first.push_back({Need::StoryMission, -1, 0.0, 0.0});
            Add(std::move(place), &way);
        }
        Settle(&way);
        if (!Gains(way) && way.state != WayState::None)
            SetNotNeeded(&way);
        return way;
    }

    const Index& index_;
    const RepRules& rules_;
    const RepQuery& query_;
    const Situation& pilot_;
    const std::vector<double> standings_;
    const double stage_;
    const bool storyMission_;
    HopTable hops_;
};

}  // namespace

RepPlan PlanStanding(const Index& index, const RepRules& rules, const RepQuery& query)
{
    if (query.pilot == nullptr || query.faction < 0 || static_cast<size_t>(query.faction) >= index.factions.factions.size())
        return RepPlan();
    return Planner(index, rules, query).Plan();
}

std::vector<double> StandingsOf(const Index& index, const Situation& pilot)
{
    std::vector<double> standings;
    standings.reserve(index.factions.factions.size());
    for (const Faction& faction : index.factions.factions)
        standings.push_back(pilot.Standing(faction.nickname));
    return standings;
}

std::vector<Stake> FactionsAtStake(const Index& index, const RepRules& rules, const Situation& pilot, const Known* known)
{
    std::vector<int> cargo;  // what of the hold is cargo that some base trades in
    for (const Situation::Load& load : pilot.cargo) {
        const size_t good = static_cast<size_t>(load.good);
        if (load.good >= 0 && good < index.goodTraded.size() && index.goodTraded[good] != 0 && index.goodVolumes[good] > 0.0)
            cargo.push_back(load.good);
    }

    const std::vector<double> standings = StandingsOf(index, pilot);
    std::vector<Stake> all(standings.size());
    for (size_t i = 0; i < all.size(); ++i) {
        Stake& stake = all[i];
        stake.faction = static_cast<int>(i);
        stake.standing = standings[i];
        stake.attitude = AttitudeAt(stake.standing);
        stake.nearHostile = stake.attitude != Attitude::Hostile && stake.standing <= kBoardStanding;
        if (i < rules.effects.size())
            stake.shipsToHostile = ShipsToHostile(stake.standing, rules.effects[i].shipDestroyed);
    }
    for (size_t i = 0; i < index.baseOwner.size(); ++i) {
        const int base = static_cast<int>(i);
        const int owner = index.baseOwner[i];
        if (owner < 0 || (known != nullptr && !known->Base(base)))
            continue;
        Stake& stake = all[static_cast<size_t>(owner)];
        if (stake.attitude != Attitude::Hostile && base != pilot.base && pilot.Closed(base))
            continue;
        stake.bases.push_back(base);
        bool trades = false;
        for (const int good : cargo) {
            if (index.Offer(base, good) == nullptr)
                continue;
            trades = true;
            if (std::find(stake.goods.begin(), stake.goods.end(), good) == stake.goods.end())
                stake.goods.push_back(good);
        }
        if (trades)
            stake.markets.push_back(base);
    }

    std::vector<Stake> stakes;
    for (Stake& stake : all)
        if (!stake.bases.empty() && (stake.nearHostile || !stake.markets.empty()))
            stakes.push_back(std::move(stake));
    const auto urgency = [](const Stake& stake) {
        const bool cargoAtStake = !stake.markets.empty();
        if (stake.nearHostile)
            return cargoAtStake ? 0 : 2;
        return stake.attitude == Attitude::Hostile ? 1 : 3;
    };
    std::stable_sort(stakes.begin(), stakes.end(), [&](const Stake& a, const Stake& b) {
        if (urgency(a) != urgency(b))
            return urgency(a) < urgency(b);
        return a.standing < b.standing;
    });
    return stakes;
}

}  // namespace fl
