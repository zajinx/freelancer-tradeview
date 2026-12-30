#include "waypoints_run.h"

#include "probe.h"  // NameOfId
#include "waypoints.h"

#include "config.h"
#include "log.h"
#include "stack.h"

#include <windows.h>

#include <memory>
#include <utility>

namespace tv::live {
namespace {

std::unique_ptr<Waypoints> g_waypoints;  // null until the button is first on the screen
bool g_broken = false;                   // the plugin's own code faulted

void Line(const char* text) { Log("%s", text); }

void Run(GameWaypoints* page)
{
    using Wish = GameWaypoints::Wish;
    using Answer = GameWaypoints::Answer;
    const Wish wish = std::exchange(page->wish, Wish::Nothing);
    const bool shown = std::exchange(page->shown, false);
    if (!shown && wish == Wish::Nothing && (g_waypoints == nullptr || !g_waypoints->Ours()))
        return;
    if (g_waypoints == nullptr)
        g_waypoints = std::make_unique<Waypoints>(Outside{&Line, &NameOfId, &DescribeAddress});
    if (wish == Wish::Set) {
        const bool set = g_waypoints->Set(page->list.points, page->list.names) == Waypoints::Answer::Set;
        page->answer = set ? Answer::Set : Answer::NotSet;
        page->count = set ? static_cast<int>(page->list.points.size()) : 0;
    } else if (wish == Wish::Empty) {
        const Waypoints::Answer came = g_waypoints->Empty();
        page->answer = came == Waypoints::Answer::Emptied ? Answer::Emptied : came == Waypoints::Answer::NotSet ? Answer::NotEmptied : Answer::None;
    } else {
        g_waypoints->Look(GetTickCount64());
    }
    page->state = g_waypoints->GetState();
    page->ours = g_waypoints->Ours();
    page->dockedAt = g_waypoints->DockedAt();
    page->system = g_waypoints->System();
}

int Broke(DWORD code)
{
    g_broken = true;
    Log("waypoints: off for this session: fault 0x%08lX in the plugin's own code", code);
    return EXCEPTION_EXECUTE_HANDLER;
}

}  // namespace

void WaypointsFrame(GameWaypoints* page)
{
    if (!g_cfg.waypoints || g_broken)
        return;
    __try {
        Run(page);
    } __except (Broke(GetExceptionCode())) {
        TidyStack(GetExceptionCode());
        page->state = WaypointsState::Off;
        page->ours = false;
        page->answer = GameWaypoints::Answer::None;
    }
}

void WaypointsAsAtTheStart()
{
    g_waypoints.reset();
    g_broken = false;
}

}  // namespace tv::live
