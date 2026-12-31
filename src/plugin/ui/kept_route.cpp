#include "kept_route.h"

#include <memory>

#include "fldata/index.h"
#include "fldata/pilot.h"
#include "log.h"

namespace tv::ui {
namespace {

using Kind = data::KeptPick::Kind;

const char* const kWayNames[] = {"shortest", "quietest", "balanced"};  // as fl::WayChoice

std::string PilotName(const Frame& frame) { return frame.pilot != nullptr ? frame.pilot->name : std::string(); }

std::string InWords(const Frame& frame, const PickNow& pick)
{
    const fl::Index& index = *frame.index;
    const auto base = [&index](int which) { return index.baseNames[static_cast<size_t>(which)]; };
    return std::string(pick.kind == Kind::Run ? "the run with " : pick.kind == Kind::RoundTrip ? "the round trip with " : pick.kind == Kind::Hold ? "the load of " : "the route with ") +
           index.goodNames[static_cast<size_t>(pick.good)] + (pick.from >= 0 ? " from " + base(pick.from) : "") + " to " + base(pick.to);
}

// False if the game's files do not have one of its names any more: `missing` is that name.
bool Find(const fl::Index& index, const data::KeptPick& kept, PickNow* pick, std::string* missing)
{
    const auto found = [missing](int at, const std::string& name) {
        if (at < 0)
            *missing = name;
        return at >= 0;
    };
    pick->kind = kept.kind;
    pick->units = kept.units;
    pick->unitsBack = kept.unitsBack;
    pick->hold = kept.hold;
    pick->credits = kept.credits;
    pick->gatesOnly = kept.gatesOnly;
    for (int way = 0; way < 3; ++way)
        if (kept.way == kWayNames[way])
            pick->way = static_cast<fl::WayChoice>(way);
    return found(pick->good = index.goods.FindGood(kept.good), kept.good) && found(pick->to = index.universe.FindBase(kept.to), kept.to) &&
           (kept.from.empty() || found(pick->from = index.universe.FindBase(kept.from), kept.from)) &&
           (kept.goodBack.empty() || found(pick->goodBack = index.goods.FindGood(kept.goodBack), kept.goodBack));
}

data::KeptPick ToKeep(const Frame& frame, const PickNow& pick)
{
    data::KeptPick kept;
    if (pick.kind == Kind::None)
        return kept;
    const fl::Index& index = *frame.index;
    kept.kind = pick.kind;
    kept.pilot = PilotName(frame);
    kept.good = index.goods.goods[static_cast<size_t>(pick.good)].nickname;
    kept.from = pick.from >= 0 ? index.universe.bases[static_cast<size_t>(pick.from)].nickname : std::string();
    kept.to = index.universe.bases[static_cast<size_t>(pick.to)].nickname;
    kept.units = pick.units;
    kept.goodBack = pick.goodBack >= 0 ? index.goods.goods[static_cast<size_t>(pick.goodBack)].nickname : std::string();
    kept.unitsBack = pick.unitsBack;
    kept.hold = pick.hold;
    kept.credits = pick.credits;
    kept.gatesOnly = pick.gatesOnly;
    kept.way = pick.kind == Kind::Run ? kWayNames[static_cast<int>(pick.way)] : "";
    return kept;
}

PickNow WhatIsPicked(const Frame& frame)
{
    PickNow now;
    if (!RouteOnTheMap(frame, &now) && !RunOnTheMap(frame, &now))
        return PickNow();
    return now;
}

}  // namespace

void PickKeeper::PickAgain(const Frame& frame)
{
    if (!m_waiting || m_askedFor == frame.knownVersion)
        return;
    const std::shared_ptr<const data::KeptPick> kept = data::GetKeptPick();
    if (kept == nullptr)
        return;
    if (kept->kind == Kind::None) {
        m_waiting = false;
        return;
    }
    if (kept->pilot != PilotName(frame)) {
        if (m_askedFor < 0)
            Log("ui: what was picked before the game was left is another pilot's; it waits for them");
        m_askedFor = frame.knownVersion;
        return;
    }
    m_waiting = false;
    PickNow pick;
    std::string why, missing;
    if (!Find(*frame.index, *kept, &pick, &missing))
        why = "this install has no " + missing;
    else
        why = pick.kind == Kind::Run ? PickRunAgain(frame, pick) : PickRouteAgain(frame, pick);
    if (why.empty()) {
        Log("ui: picked again, as it was before the game was left: %s", InWords(frame, pick).c_str());
        m_known = WhatIsPicked(frame);
        return;
    }
    Log("ui: what was picked before the game was left is let go of: %s", why.c_str());
    data::StoreKeptPick(data::KeptPick());
}

void PickKeeper::KeepWhatIsPicked(const Frame& frame)
{
    const PickNow now = WhatIsPicked(frame);
    if (now == m_known)
        return;
    m_known = now;
    m_waiting = false;  // the player has picked something else before that pilot came up
    data::StoreKeptPick(ToKeep(frame, now));
}

}  // namespace tv::ui
