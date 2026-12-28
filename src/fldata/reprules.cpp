#include "reprules.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <unordered_set>

#include "doubles.h"
#include "ini_reader.h"
#include "lore.h"

namespace fl {
namespace {

namespace fs = std::filesystem;

// Difficulties of jobs go up in steps of this factor, and a job may start this many of them above
// the difficulty of the point the story has reached. Both are in the game's own code, as is the
// most a difficulty can be.
constexpr double kDifficultyStep = 1.3689;
constexpr int kStepsUp = 3;
constexpr double kMostDifficulty = 100.0;

// The number at that place of a line. False if there is none, or it is not a number.
bool Number(const IniEntry& entry, size_t index, double* out)
{
    *out = entry.Num(index, std::numeric_limits<double>::quiet_NaN());
    return std::isfinite(*out);
}

// Factions and bases by name: the files name them thousands of times.
class Names {
public:
    template <class List>
    explicit Names(const List& list)
    {
        for (size_t i = 0; i < list.size(); ++i)
            index_.emplace(ToLower(list[i].nickname), static_cast<int>(i));
    }
    int Find(std::string_view nickname) const
    {
        const auto found = index_.find(ToLower(nickname));
        return found != index_.end() ? found->second : -1;
    }

private:
    std::unordered_map<std::string, int> index_;
};

// --- empathy.ini ---------------------------------------------------------------------------------
void ReadShare(const IniEntry& entry, const Names& factions, int self, const std::string& name, RepEffects* effects,
               std::vector<std::string>* warnings)
{
    const std::string other(entry.Str());
    RepEffects::Share share;
    share.faction = factions.Find(other);
    if (share.faction < 0) {
        warnings->push_back("empathy.ini: unknown faction '" + other + "' in the section of " + name + "; left out");
        return;
    }
    if (share.faction == self) {
        warnings->push_back("empathy.ini: the section of " + name + " names itself among the others; left out");
        return;
    }
    if (!Number(entry, 1, &share.share)) {
        warnings->push_back("empathy.ini: the share of " + other + " in the section of " + name + " is not a number; left out");
        return;
    }
    const bool listed = std::any_of(effects->shares.begin(), effects->shares.end(),
                                    [&](const RepEffects::Share& s) { return s.faction == share.faction; });
    if (listed) {
        warnings->push_back("empathy.ini: the section of " + name + " lists " + other + " more than once; the first line is used");
        return;
    }
    effects->shares.push_back(share);
}

void ReadEffects(const IniFile& ini, const Factions& list, const Names& factions, RepRules* out)
{
    for (const IniSection& section : ini.sections) {
        if (!section.Is("RepChangeEffects"))
            continue;
        const std::string name(section.Str("group"));
        const int faction = factions.Find(name);
        if (faction < 0) {
            out->warnings.push_back("empathy.ini: unknown faction '" + name + "'; its section is left out");
            continue;
        }
        RepEffects& effects = out->effects[static_cast<size_t>(faction)];
        if (effects.known) {
            out->warnings.push_back("empathy.ini describes faction " + name + " more than once; the first section is used");
            continue;
        }
        effects.known = true;
        for (const IniEntry* entry : section.All("event")) {
            const std::string_view event = entry->Str();
            double* effect = EqualsNoCase(event, "object_destruction")        ? &effects.shipDestroyed
                             : EqualsNoCase(event, "random_mission_success")  ? &effects.missionDone
                             : EqualsNoCase(event, "random_mission_failure")  ? &effects.missionFailed
                             : EqualsNoCase(event, "random_mission_abortion") ? &effects.missionAbandoned
                                                                              : nullptr;
            double value = 0.0;
            if (effect == nullptr || !Number(*entry, 1, &value))
                out->warnings.push_back("empathy.ini: the event '" + std::string(event) + "' of " + name +
                                        (effect == nullptr ? " is not one the game has; left out" : " has no number; left out"));
            else
                *effect = value;
        }
        for (const IniEntry* entry : section.All("empathy_rate"))
            ReadShare(*entry, factions, faction, name, &effects, &out->warnings);
    }
    for (size_t i = 0; i < out->effects.size(); ++i)
        if (!out->effects[i].known)
            out->warnings.push_back("empathy.ini has no section for faction " + list.factions[i].nickname + "; nothing is known about it");
}

// --- mbases.ini ----------------------------------------------------------------------------------
// "DestroyMission, least, most, ...". False (after saying why) if the two are not numbers.
bool ReadRange(const IniEntry& entry, const std::string& whose, JobRange* out, std::vector<std::string>* warnings)
{
    if (Number(entry, 1, &out->least) && Number(entry, 2, &out->most))
        return true;
    warnings->push_back("mbases.ini: a job of " + whose + " does not say how hard it is; left out");
    return false;
}

// The sections that follow an [MBase] are about that base. Who is there is known only when all of
// them have been read: the staff are named by the rooms, which come last.
class BaseReader {
public:
    BaseReader(const Names& factions, const Names& bases, RepRules* out) : factions_(factions), bases_(bases), out_(out) {}

    void Read(const IniFile& ini)
    {
        for (const IniSection& section : ini.sections) {
            if (section.Is("MBase"))
                Begin(section);
            else if (section.Is("GF_NPC"))
                Person(section);
            else if (skip_ || base_ < 0)
                continue;
            else if (section.Is("MVendor"))
                Board(section);
            else if (section.Is("BaseFaction"))
                BaseFaction(section);
            else if (section.Is("MRoom")) {
                rooms_.emplace(ToLower(section.Str("nickname")), section.Str("nickname"));
                for (const IniEntry* fixture : section.All("fixture"))
                    staff_.emplace(ToLower(fixture->Str()), section.Str("nickname"));
            }
        }
        Finish();
    }

private:
    RepBase& Current() { return out_->bases[static_cast<size_t>(base_)]; }

    void Begin(const IniSection& section)
    {
        Finish();
        name_ = std::string(section.Str("nickname"));
        const int base = bases_.Find(name_);
        skip_ = base < 0;
        if (skip_) {
            out_->warnings.push_back("mbases.ini describes unknown base '" + name_ + "'; left out");
            return;
        }
        // A base described twice goes on where the first description stopped.
        const auto placed = placed_.emplace(base, static_cast<int>(out_->bases.size()));
        base_ = placed.first->second;
        if (placed.second) {
            out_->bases.emplace_back();
            out_->bases.back().base = base;
        }
    }

    // Keeps those of the people read since Begin who are ever there.
    void Finish()
    {
        for (Found& found : people_) {
            RepPerson& person = found.person;
            const std::string nickname = ToLower(person.nickname);
            const auto post = staff_.find(nickname);
            person.staff = post != staff_.end();
            if (person.staff)
                person.room = post->second;
            // The game goes by whose visitors somebody is listed among, not by what their own
            // section says.
            const auto listed = visitors_.find(nickname);
            if (listed != visitors_.end() && listed->second >= 0)
                person.faction = listed->second;
            // Visitors come by the weight of those who list them, into the rooms their own section
            // names. A base about whose rooms nothing is said is taken to have those.
            const bool comes = person.staff || never_.count(nickname) == 0;
            const bool room = person.staff || rooms_.empty() || found.rooms.empty() || std::any_of(found.rooms.begin(), found.rooms.end(), [&](const std::string& name) {
                const auto here = rooms_.find(ToLower(name));
                if (here != rooms_.end())
                    person.room = here->second;
                return here != rooms_.end();
            });
            if (!person.staff && listed == visitors_.end())
                out_->warnings.push_back("mbases.ini: '" + person.nickname + "' is neither one of the staff of " + name_ +
                                         " nor among its visitors; left out");
            else if (person.faction < 0)
                out_->warnings.push_back("mbases.ini: '" + person.nickname + "' is of no known faction; left out");
            else if (!comes || !room)
                out_->warnings.push_back("mbases.ini: '" + person.nickname + "' never comes to " + name_ +
                                         (comes ? ", which has no such room; left out" : ": those who list them have no weight there; left out"));
            else
                Current().people.push_back(std::move(person));
        }
        people_.clear();
        staff_.clear();
        rooms_.clear();
        visitors_.clear();
        never_.clear();
        base_ = -1;
        skip_ = false;
    }

    void Board(const IniSection& section)
    {
        const IniEntry* offers = section.Find("num_offers");
        if (offers == nullptr)
            return;
        Current().boardLeast = static_cast<int>(offers->Int(0));
        Current().boardMost = static_cast<int>(offers->Int(1));
    }

    void BaseFaction(const IniSection& section)
    {
        const std::string name(section.Str("faction"));
        RepBase::Offer offer;
        offer.faction = factions_.Find(name);
        const bool drawn = section.Find("weight") == nullptr || section.Num("weight") > 0.0;
        for (const IniEntry* npc : section.All("npc")) {
            const std::string visitor = ToLower(npc->Str());
            if (visitors_.emplace(visitor, offer.faction).second && !drawn)
                never_.insert(visitor);
            else if (drawn && never_.erase(visitor) != 0)
                visitors_[visitor] = offer.faction;
        }
        if (offer.faction < 0) {
            out_->warnings.push_back("mbases.ini: unknown faction '" + name + "' at " + name_ + "; left out");
            return;
        }
        if (!drawn)
            return;  // neither its people nor its jobs ever come up
        for (const IniEntry* entry : section.All("mission_type"))
            if (ReadRange(*entry, name + " at " + name_, &offer.range, &out_->warnings))
                Current().board.push_back(offer);
    }

    void Person(const IniSection& section)
    {
        if (skip_)
            return;  // goes with its base
        const std::vector<const IniEntry*> bribes = section.All("bribe");
        const std::vector<const IniEntry*> jobs = section.All("misn");
        if (bribes.empty() && jobs.empty())
            return;

        RepPerson person;
        person.nickname = std::string(section.Str("nickname"));
        const std::string who = "'" + person.nickname + "'";
        if (base_ < 0) {
            out_->warnings.push_back("mbases.ini: " + who + " is at no base; left out");
            return;
        }
        person.faction = factions_.Find(section.Str("affiliation"));  // not the last word: see Finish
        const long long name = section.Int("individual_name");
        person.idsName = name > 0 && name <= 0xFFFFFFFFLL ? static_cast<uint32_t>(name) : 0;
        person.room = std::string(section.Str("room"));
        std::vector<std::string> rooms;
        for (const IniEntry* entry : section.All("room"))
            rooms.emplace_back(entry->Str());
        for (const IniEntry* entry : bribes) {
            RepPerson::Bribe bribe;
            bribe.faction = factions_.Find(entry->Str());
            if (bribe.faction < 0)
                out_->warnings.push_back("mbases.ini: " + who + " sells a bribe for unknown faction '" + std::string(entry->Str()) + "'; left out");
            else if (!Number(*entry, 1, &bribe.price) || bribe.price < 0.0)
                out_->warnings.push_back("mbases.ini: a bribe " + who + " sells has no price; left out");
            else
                person.bribes.push_back(bribe);
        }
        for (const IniEntry* entry : jobs) {
            JobRange range;
            if (ReadRange(*entry, who, &range, &out_->warnings))
                person.jobs.push_back(range);
        }
        if (!person.bribes.empty() || !person.jobs.empty())
            people_.push_back({std::move(person), std::move(rooms)});
    }

    struct Found {
        RepPerson person;
        std::vector<std::string> rooms;  // where they may be, if they are visitors
    };

    const Names& factions_;
    const Names& bases_;
    RepRules* out_;
    std::unordered_map<int, int> placed_;  // a base of the universe to its place in RepRules::bases

    // The base being read.
    std::string name_;
    int base_ = -1;      // index into RepRules::bases; -1 before the first [MBase]
    bool skip_ = false;  // it is not one of the universe's
    std::vector<Found> people_;
    std::unordered_map<std::string, std::string> staff_;  // and the room where each of them is
    std::unordered_map<std::string, std::string> rooms_;  // in small letters, and as written
    std::unordered_map<std::string, int> visitors_;       // and the faction that lists each; -1 if unknown
    std::unordered_set<std::string> never_;               // those of them whose faction never gets a turn
};

// --- rankdiff.ini --------------------------------------------------------------------------------
void ReadStages(const IniFile& ini, RepRules* out)
{
    for (const IniSection& section : ini.sections) {
        if (!section.Is("RankDiffDB"))
            continue;
        for (const IniEntry* entry : section.All("rank_diff")) {
            const std::string name(entry->Str());
            RepRules::Stage stage;
            stage.point = StoryPoint(name);
            if (stage.point < 0 || !Number(*entry, 1, &stage.difficulty)) {
                out->warnings.push_back("rankdiff.ini: '" + name + "' " +
                                        (stage.point < 0 ? "is not a point of the story; left out" : "has no difficulty; left out"));
                continue;
            }
            stage.difficulty = std::min(stage.difficulty, kMostDifficulty);
            out->stages.push_back(stage);
        }
    }
    std::stable_sort(out->stages.begin(), out->stages.end(),
                     [](const RepRules::Stage& a, const RepRules::Stage& b) { return a.point < b.point; });
}

}  // namespace

double WithinLimits(double standing)
{
    return std::max(-kStandingLimit, std::min(kStandingLimit, standing));
}

double RepEffects::ShareOf(int faction) const
{
    for (const Share& share : shares)
        if (share.faction == faction)
            return share.share;
    return 0.0;
}

const RepBase* RepRules::FindBase(int base) const
{
    for (const RepBase& entry : bases)
        if (entry.base == base)
            return &entry;
    return nullptr;
}

void LoadRepRules(const fs::path& dataDir, const Factions& factions, const Universe& universe, RepRules* out)
{
    *out = RepRules();
    out->effects.resize(factions.factions.size());
    const Names factionNames(factions.factions);
    const Names baseNames(universe.bases);

    const fs::path folder = dataDir / "MISSIONS";
    IniFile ini;
    std::string reason;
    if (LoadIni(folder / "empathy.ini", &ini, &reason))
        ReadEffects(ini, factions, factionNames, out);
    else
        out->warnings.push_back(WithoutFolder(reason, folder / "empathy.ini"));
    if (LoadIni(folder / "mbases.ini", &ini, &reason))
        BaseReader(factionNames, baseNames, out).Read(ini);
    else
        out->warnings.push_back(WithoutFolder(reason, folder / "mbases.ini"));
    if (LoadIni(folder / "rankdiff.ini", &ini, &reason))
        ReadStages(ini, out);
    else
        out->warnings.push_back(WithoutFolder(reason, folder / "rankdiff.ini"));
}

std::vector<StandingChange> ApplyChange(const RepRules& rules, int faction, double change, const std::vector<double>& standings)
{
    std::vector<StandingChange> changes;
    if (change == 0.0 || faction < 0 || static_cast<size_t>(faction) >= rules.effects.size() || standings.size() != rules.effects.size())
        return changes;
    const auto move = [&](int whose, double by) {
        const double before = standings[static_cast<size_t>(whose)];
        const double after = WithinLimits(before + by), from = WithinLimits(before);
        if (after != before)
            changes.push_back({whose, before, after, WithinLimits(from + by) - from});
    };
    move(faction, change);
    for (const RepEffects::Share& share : rules.effects[static_cast<size_t>(faction)].shares)
        move(share.faction, change * share.share);
    return changes;
}

double BribePrice(double filePrice, double standing)
{
    if (standing >= kBribedStanding || !(filePrice > 0.0))
        return 0.0;
    // The game does this in single precision. So does this, or -0.9 (a standing many pilots have)
    // would come to 149,999 and be rounded down to 145,000.
    const float missing = static_cast<float>(kBribedStanding) - static_cast<float>(standing);
    const double asked = filePrice * 10.0 * static_cast<double>(missing);
    return RoundedMoney(static_cast<uint32_t>(std::min(asked, 4294967295.0)));
}

uint32_t RoundedMoney(uint32_t credits)
{
    if (credits <= 100)
        return credits;
    uint32_t place = 1;  // of the first digit
    while (credits / place >= 10)
        place *= 10;
    const uint32_t first = credits / place;
    const uint32_t keep = place / 10;  // of the second digit
    uint32_t rounded = credits / keep * keep;
    const uint32_t half = keep / 10 * 5;  // 5 in the place of the third digit
    if (first < 5 && credits - rounded >= half)
        rounded += half;
    return rounded;
}

double StageDifficulty(const RepRules& rules, int reached)
{
    if (reached < 0 || rules.stages.empty())
        return -1.0;
    // The first entry of that very point; without one, the last entry of an earlier point; and
    // before the first of all, that one.
    double difficulty = rules.stages.front().difficulty;
    for (const RepRules::Stage& stage : rules.stages) {
        if (stage.point > reached)
            break;
        difficulty = stage.difficulty;
        if (stage.point == reached)
            break;
    }
    return difficulty;
}

bool OfferedAt(double stageDifficulty, const JobRange& range)
{
    if (stageDifficulty < 0.0)
        return true;
    return std::min(Times(stageDifficulty, std::pow(kDifficultyStep, kStepsUp)), kMostDifficulty) > range.least;
}

bool StoryMissionUnderWay(std::string_view mission, int missionNum)
{
    return missionNum >= 0 && StoryPoint(std::string(mission) + "_accepted") == missionNum;
}

}  // namespace fl
