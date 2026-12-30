#include "probe.h"

#include "watch.h"

#include "config.h"
#include "data/game_data.h"
#include "fldata/flhash.h"
#include "fldata/index.h"
#include "log.h"

#include <windows.h>

#include <memory>
#include <unordered_map>

namespace tv::live {
namespace {

const ULONGLONG kBetweenReadingsMs = 1000;

std::unique_ptr<Watch> g_watch;  // null until the first frame, and for good without live = probe
ULONGLONG g_nextReading = 0;
std::unordered_map<uint32_t, std::string> g_names;  // made once the index is there

}  // namespace

// The game knows a system, a base, a good or a ship by a number made from its nickname, so the
// index's nicknames give the way back.
std::string NameOfId(uint32_t id)
{
    const fl::Index* const index = data::GetIndex();
    if (g_names.empty() && index != nullptr) {
        for (const auto& system : index->universe.systems) g_names.emplace(fl::CreateId(system.nickname), system.nickname);
        for (const auto& base : index->universe.bases) g_names.emplace(fl::CreateId(base.nickname), base.nickname);
        for (const auto& good : index->goods.goods) g_names.emplace(fl::CreateId(good.nickname), good.nickname);
        for (const auto& ship : index->goods.ships) g_names.emplace(fl::CreateId(ship.nickname), ship.nickname);
    }
    const auto found = g_names.find(id);
    return found != g_names.end() ? found->second : std::string();
}

void OnFrame()
{
    if (!g_cfg.liveProbe)
        return;
    if (g_watch == nullptr) {
        SYSTEMTIME now;
        GetLocalTime(&now);
        Log("live: the probe is on (live = probe in the ini): it reads the pilot once a second and changes nothing");
        Log("live: the date is %04u-%02u-%02u", now.wYear, now.wMonth, now.wDay);
        g_watch = std::make_unique<Watch>(Outside{[](const char* text) { Log("%s", text); }, &NameOfId, &DescribeAddress});
    }
    const ULONGLONG now = GetTickCount64();
    if (g_watch->IsOff() || now < g_nextReading)
        return;
    g_nextReading = now + kBetweenReadingsMs;
    g_watch->Read();
}

}  // namespace tv::live
