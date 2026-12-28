#include "watch.h"

#include "game_api.h"

#include <cstdarg>
#include <cstdio>

namespace tv::live {
namespace {

// The one player of a single-player game. The game's local connection always hands out this number.
const unsigned int kPilot = 1;

// Whose regard for the pilot is followed: the four navies, the Liberty police, the bounty
// hunters, and two outlaw factions met early on. Nicknames as in the save game's house lines.
const char* const kFactions[] = {"li_n_grp", "li_p_grp", "br_n_grp", "ku_n_grp", "rh_n_grp", "gd_bh_grp", "fc_x_grp", "fc_ou_grp"};

const int kMostGoods = 256;   // room for what a base sells
const int kGoodsPriced = 8;   // of which so many are asked the price of
const int kMostStacks = 512;  // in the hold; far more than the game allows
const DWORD kTooManyStacks = 0xE0545601;  // a code of our own, raised to leave a list that does not end

std::string Text(const char* format, ...)
{
    char text[256];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(text, _TRUNCATE, format, args);
    va_end(args);
    return text;
}

// Called by the game for every stack in the hold. It only writes the numbers down: it runs in the
// middle of the game's own function.
struct Hold final : pub::CargoEnumerator {
    unsigned int goods[kMostStacks];
    int counts[kMostStacks];
    int stacks = 0;

    void Stack(unsigned int const& good, int count, unsigned short) override
    {
        if (stacks == kMostStacks)
            RaiseException(kTooManyStacks, EXCEPTION_NONCONTINUABLE, 0, nullptr);  // caught around the call
        goods[stacks] = good;
        counts[stacks] = count;
        ++stacks;
    }
};

double Milliseconds()
{
    LARGE_INTEGER now, perSecond;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&perSecond);
    return static_cast<double>(now.QuadPart) * 1000.0 / static_cast<double>(perSecond.QuadPart);
}

}  // namespace

// ---------------------------------------------------------------------------------------------
// What gets into the log
// ---------------------------------------------------------------------------------------------

// A value goes into the log as "live: key = value ; note", where key and value are what the save
// game writes for the same thing, and only if it is not what the log says already. `which` tells
// values with the same key apart: the faction, the good.
void Watch::Tell(const char* key, const std::string& value, const std::string& note, const std::string& which)
{
    std::string& said = said_[std::string(key) + ' ' + which];
    if (said == value)
        return;
    said = value;
    std::string line = std::string("live: ") + key + " = " + value;
    if (!note.empty())
        line += " ; " + note;
    outside_.line(line.c_str());
}

void Watch::TellId(const char* key, uint32_t id, const char* whenZero)
{
    Tell(key, Text("%u", id), id == 0 ? std::string(whenZero) : outside_.nameOf(id));
}

void Watch::SwitchOff(const std::string& why)
{
    off_ = true;
    outside_.line(("live: switched off for this session: " + why).c_str());
}

// There is no pilot to read about. Said once for as long as the reason stays the same.
void Watch::Wait(const std::string& why)
{
    if (readings_ != 0) {
        outside_.line(Text("live: the pilot is gone after %u reading%s, the slowest of which took %.2f ms", readings_,
                           readings_ == 1 ? "" : "s", slowestMs_).c_str());
        readings_ = 0;
        slowestMs_ = 0.0;
        said_.clear();  // the next pilot is another one, or the same one from an older save
        held_.clear();
    }
    if (waiting_ == why)
        return;
    waiting_ = why;
    outside_.line(("live: nothing to read: " + why).c_str());
}

// ---------------------------------------------------------------------------------------------
// Asking the game
// ---------------------------------------------------------------------------------------------

template <class Call>
bool Watch::Ask(const char* function, const Call& call)
{
    Fault fault;
    if (Guarded(call, &fault))
        return true;
    if (fault.code == kTooManyStacks) {
        SwitchOff(Text("%s named more than %d stacks", function, kMostStacks));
    } else {
        char place[MAX_PATH + 32];
        SwitchOff(Text("fault 0x%08lX at %s in %s", fault.code, outside_.place(fault.address, place, sizeof(place)), function));
    }
    return false;
}

void Watch::Read()
{
    if (off_)
        return;
    const double started = Milliseconds();

    // Looked up afresh every time: the game loads and unloads this DLL as games start and end, so
    // an address kept from the last reading may be somebody else's by now.
    const HMODULE server = GetModuleHandleW(L"server.dll");
    if (server == nullptr) {
        Wait("server.dll is not loaded");
        return;
    }
    Api api;
    if (const char* const missing = FindFunctions(server, &api)) {
        SwitchOff(std::string("server.dll does not export ") + missing);
        return;
    }

    // Is this single player? The answer is yes at the main menu too, where there is no pilot.
    bool singlePlayer = false;
    if (!Ask("pub::SinglePlayer", [&] { singlePlayer = api.singlePlayer(); }))
        return;
    if (!singlePlayer) {
        Wait("this is not a single-player game");
        return;
    }

    // Is there a pilot? The server knows no player 1 until a game has been started or loaded.
    unsigned int system = 0;
    int result = 0;
    if (!Ask("pub::Player::GetSystem", [&] { result = api.getSystem(kPilot, system); }))
        return;
    if (result != 0 || system == 0) {
        Wait(Text("no pilot is in the game (GetSystem gave %d, system %u)", result, system));
        return;
    }

    if (readings_ == 0) {
        waiting_.clear();
        outside_.line("live: a single-player pilot is in the game; each value is written again only when it changes");
    }
    ReadPilot(api, system);
    if (off_)
        return;
    ++readings_;
    const double took = Milliseconds() - started;
    if (took > slowestMs_)
        slowestMs_ = took;
    if (readings_ == 60)
        outside_.line(Text("live: 60 readings done, the slowest took %.2f ms", slowestMs_).c_str());
}

void Watch::ReadPilot(const Api& api, uint32_t system)
{
    int result = 0;
    const auto refused = [&](const char* function) { return Text("%s gave %d", function, result); };

    TellId("system", system, "");

    unsigned int base = 0;
    if (!Ask("pub::Player::GetBase", [&] { result = api.getBase(kPilot, base); }))
        return;
    if (result == 0)
        TellId("base", base, "not docked");
    else
        Tell("base", "?", refused("GetBase"));

    // The ship as an object of the world, which it is only in space. The save game has nothing to
    // compare it with; it says whether "not docked" means flying.
    unsigned int objectInSpace = 0;
    if (!Ask("pub::Player::GetShip", [&] { result = api.getShip(kPilot, objectInSpace); }))
        return;
    if (result == 0)
        Tell("ship", Text("%u", objectInSpace), objectInSpace == 0 ? "not in space" : "");
    else
        Tell("ship", "?", refused("GetShip"));

    unsigned int archetype = 0;
    if (!Ask("pub::Player::GetShipID", [&] { result = api.getShipId(kPilot, archetype); }))
        return;
    if (result == 0)
        TellId("ship_archetype", archetype, "no ship");
    else
        Tell("ship_archetype", "?", refused("GetShipID"));

    const struct {
        const char* key;
        const char* function;
        int(__cdecl* get)(unsigned int const&, int&);
    } numbers[] = {
        {"money", "pub::Player::InspectCash", api.inspectCash},
        {"rank", "pub::Player::GetRank", api.getRank},
        {"num_kills", "pub::Player::GetNumKills", api.getNumKills},
        {"num_misn_successes", "pub::Player::GetNumMissionSuccesses", api.getNumMissionSuccesses},
        {"num_misn_failures", "pub::Player::GetNumMissionFailures", api.getNumMissionFailures},
    };
    for (const auto& number : numbers) {
        int value = 0;
        if (!Ask(number.function, [&] { result = number.get(kPilot, value); }))
            return;
        if (result == 0)
            Tell(number.key, Text("%d", value));
        else
            Tell(number.key, "?", refused(number.function));
    }

    // The save game writes hull_status only for a damaged ship, and like this (%g).
    float hull = 0.0f;
    if (!Ask("pub::Player::GetRelativeHealth", [&] { result = api.getRelativeHealth(kPilot, hull); }))
        return;
    if (result == 0)
        Tell("hull_status", Text("%g", hull));
    else
        Tell("hull_status", "?", refused("GetRelativeHealth"));

    unsigned int mission = 0;
    if (!Ask("pub::Player::GetMsnID", [&] { result = api.getMsnId(kPilot, mission); }))
        return;
    if (result == 0)
        Tell("mission", Text("%u", mission));
    else
        Tell("mission", "?", refused("GetMsnID"));

    if (!ReadStanding(api))
        return;
    if (base != 0 && !ReadMarket(api, base))
        return;
    // Last, because it is the one call in which the game calls back into the plugin: should it go
    // wrong, everything else has been written down.
    ReadCargo(api);
}

bool Watch::ReadStanding(const Api& api)
{
    int result = 0;
    int standing = 0;
    if (!Ask("pub::Player::GetRep", [&] { result = api.getRep(kPilot, standing); }))
        return false;
    if (result != 0) {
        Tell("house", "?", Text("GetRep gave %d", result));
        return true;
    }
    for (const char* faction : kFactions) {
        unsigned int group = 0;
        if (!Ask("pub::Reputation::GetReputationGroup", [&] { result = api.getReputationGroup(group, faction); }))
            return false;
        if (result != 0) {
            Tell("house", std::string("?, ") + faction, Text("GetReputationGroup gave %d", result), faction);
            continue;
        }
        float feeling = 0.0f;
        if (!Ask("pub::Reputation::GetGroupFeelingsTowards", [&] { result = api.getGroupFeelingsTowards(standing, group, feeling); }))
            return false;
        if (result == 0)
            Tell("house", Text("%g, %s", feeling, faction), Text("%u", group), faction);
        else
            Tell("house", std::string("?, ") + faction, Text("GetGroupFeelingsTowards gave %d", result), faction);
    }
    return true;
}

bool Watch::ReadMarket(const Api& api, uint32_t base)
{
    unsigned int goods[kMostGoods] = {};
    int count = kMostGoods;
    int result = 0;
    if (!Ask("pub::Market::GetCommoditiesForSale", [&] { result = api.getCommoditiesForSale(base, goods, &count); }))
        return false;
    const std::string where = Text("%u", base);
    if (result != 0 || count < 0 || count > kMostGoods) {
        Tell("commodities_for_sale", where + ", ?", Text("GetCommoditiesForSale gave %d, count %d", result, count), where);
        return true;
    }
    Tell("commodities_for_sale", where + Text(", %d", count), outside_.nameOf(base), where);

    // Only goods the base has just named: for any other the game's function looks it up in a list
    // without checking that it is there.
    for (int i = 0; i < count && i < kGoodsPriced; ++i) {
        const unsigned int good = goods[i];
        float price = 0.0f;
        if (!Ask("pub::Market::GetPrice", [&] { result = api.getPrice(base, good, price); }))
            return false;
        const std::string which = where + Text(", %u", good);
        if (result == 0)
            Tell("price", which + Text(", %g", price), outside_.nameOf(good), which);
        else
            Tell("price", which + ", ?", Text("GetPrice gave %d", result), which);
    }
    return true;
}

bool Watch::ReadCargo(const Api& api)
{
    Hold hold;
    int result = 0;
    if (!Ask("pub::Player::EnumerateCargo", [&] { result = api.enumerateCargo(kPilot, hold); }))
        return false;
    if (result != 0) {
        Tell("cargo_stacks", "?", Text("EnumerateCargo gave %d", result));
        return true;
    }
    Tell("cargo_stacks", Text("%d", hold.stacks));

    std::map<uint32_t, long long> aboard;  // a good can lie in several stacks
    for (int i = 0; i < hold.stacks; ++i)
        aboard[hold.goods[i]] += hold.counts[i];
    for (const uint32_t good : held_)
        aboard.emplace(good, 0);           // what was there last time and is not now has come to nothing
    held_.clear();
    for (const auto& [good, count] : aboard) {
        Tell("cargo", Text("%u, %lld", good, count), outside_.nameOf(good), Text("%u", good));
        if (count != 0)
            held_.insert(good);
    }
    return true;
}

}  // namespace tv::live
