#include "page_data.h"

#include <atomic>
#include <chrono>
#include <memory>

#include "game_data.h"
#include "log.h"

namespace tv::data {
namespace {

// Each is set once and then stays where it is for the rest of the session.
std::atomic<const fl::RepRules*> g_repRules{nullptr};
std::atomic<const fl::PatrolMap*> g_patrols{nullptr};
std::atomic<const std::vector<fl::Mention>*> g_mentions{nullptr};
const std::vector<fl::Mention> g_noMentions;  // stands in when they could not be looked for: "none", as opposed to "not yet"

double MillisecondsSince(std::chrono::steady_clock::time_point started)
{
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
}

unsigned Whole(size_t count) { return static_cast<unsigned>(count); }

void LogNotes(const char* what, const std::vector<std::string>& warnings)
{
    if (!warnings.empty())
        Log("data: %s: %u notes; the first: %s", what, Whole(warnings.size()), warnings.front().c_str());
}

void ReadRepRules()
{
    const fl::Index* index = GetIndex();
    if (index == nullptr || g_repRules.load() != nullptr)
        return;
    const auto started = std::chrono::steady_clock::now();
    auto rules = std::make_unique<fl::RepRules>();
    fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, rules.get());
    size_t known = 0, bribes = 0, jobs = 0;
    for (const fl::RepEffects& effects : rules->effects)
        known += effects.known;
    for (const fl::RepBase& base : rules->bases) {
        jobs += base.board.size();
        for (const fl::RepPerson& person : base.people) {
            bribes += person.bribes.size();
            jobs += person.jobs.size();
        }
    }
    Log("data: reputation: rules for %u of %u factions, %u bribes and %u offers of jobs at %u bases, read in %.0f ms", Whole(known),
        Whole(rules->effects.size()), Whole(bribes), Whole(jobs), Whole(rules->bases.size()), MillisecondsSince(started));
    LogNotes("reputation", rules->warnings);
    g_repRules.store(rules.release());
}

void StandInForRepRules()
{
    const fl::Index* index = GetIndex();
    if (index != nullptr && g_repRules.load() == nullptr)
        g_repRules.store(new fl::RepRules(NoRepRules(*index)));
}

void ReadPatrols()
{
    const fl::Index* index = GetIndex();
    if (index == nullptr || g_patrols.load() != nullptr)
        return;
    const auto started = std::chrono::steady_clock::now();
    auto patrols = std::make_unique<fl::PatrolMap>();
    fl::LoadPatrols(*index, patrols.get());
    size_t stretches = 0, systems = 0;
    for (const fl::SystemPatrols& system : patrols->systems) {
        stretches += system.stretches.size();
        systems += !system.stretches.empty();
    }
    Log("data: patrols: %u stretches flown by patrols that scan, in %u systems, read in %.0f ms", Whole(stretches), Whole(systems),
        MillisecondsSince(started));
    LogNotes("patrols", patrols->warnings);
    g_patrols.store(patrols.release());
}

void StandInForPatrols()
{
    const fl::Index* index = GetIndex();
    if (index != nullptr && g_patrols.load() == nullptr)
        g_patrols.store(new fl::PatrolMap(NoPatrols(*index)));
}

void ReadMentions()
{
    const fl::Index* index = GetIndex();
    const fl::Lore* lore = GetLore();
    if (index == nullptr || lore == nullptr || g_mentions.load() != nullptr)
        return;
    const auto started = std::chrono::steady_clock::now();
    std::vector<int> goods;
    for (size_t good = 0; good < index->goods.goods.size(); ++good)
        if (fl::Outlawed(*index, static_cast<int>(good)))
            goods.push_back(static_cast<int>(good));
    auto mentions = std::make_unique<std::vector<fl::Mention>>(fl::FindMentions(*index, *lore, goods));
    Log("data: mentions: %u times a rumour names one of the %u goods the law scans for, found in %.0f ms", Whole(mentions->size()),
        Whole(goods.size()), MillisecondsSince(started));
    g_mentions.store(mentions.release());
}

void StandInForMentions()
{
    if (g_mentions.load() == nullptr)
        g_mentions.store(&g_noMentions);
}

}  // namespace

const fl::RepRules* GetRepRules() { return g_repRules.load(); }
const fl::PatrolMap* GetPatrols() { return g_patrols.load(); }
const std::vector<fl::Mention>* GetMentions() { return g_mentions.load(); }

void ReadPageData(void (*guarded)(void (*work)(), const char* what))
{
    guarded(ReadRepRules, "reputation");
    guarded(StandInForRepRules, "reputation");
    guarded(ReadPatrols, "patrols");
    guarded(StandInForPatrols, "patrols");
    guarded(ReadMentions, "mentions");
    guarded(StandInForMentions, "mentions");
}

void StandInForPageData(void (*guarded)(void (*work)(), const char* what))
{
    guarded(StandInForRepRules, "reputation");
    guarded(StandInForPatrols, "patrols");
    guarded(StandInForMentions, "mentions");
}

fl::RepRules NoRepRules(const fl::Index& index)
{
    fl::RepRules rules;
    rules.effects.resize(index.factions.factions.size());
    rules.warnings.push_back("the game's rules of reputation could not be read");
    return rules;
}

fl::PatrolMap NoPatrols(const fl::Index& index)
{
    fl::PatrolMap patrols;
    patrols.systems.resize(index.universe.systems.size());
    patrols.leaveAt.assign(index.universe.jumps.size(), -1);
    patrols.arriveAt.assign(index.universe.jumps.size(), -1);
    patrols.baseAt.assign(index.universe.bases.size(), -1);
    patrols.habits.resize(index.factions.factions.size());
    patrols.warnings.push_back("where the patrols fly could not be read");
    return patrols;
}

}  // namespace tv::data
