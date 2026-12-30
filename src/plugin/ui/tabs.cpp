#include "tabs.h"

#include "log.h"
#include "render/style.h"
#include "ui_common.h"

namespace tv::ui {

const TabEntry kTabs[kTabEntries] = {
    {kTabRoutes, "Trade Routes", fl::Module::Trade, DrawTradeRoutes},
    {kTabStations, "Stations", fl::Module::None, DrawStations},
    {kTabItems, "Items", fl::Module::None, DrawItems},
    {kTabMap, "Map", fl::Module::Nav, DrawMap},
    {kTabReputation, "Reputation", fl::Module::Rep, DrawReputation},
    {kTabBlackMarket, "Black Market", fl::Module::Smuggle, DrawBlackMarket},
    {kTabLog, "Log", fl::Module::Log, DrawLog},
    {kTabMarket, "Market", fl::Module::Market, DrawMarket},
    {kTabDiagnostics, "Diagnostics", fl::Module::None, nullptr},
};

const TabEntry* EntryOf(int tab)
{
    for (const TabEntry& entry : kTabs)
        if (entry.tab == tab)
            return &entry;
    return nullptr;
}

bool Locked(const Frame& frame, int tab)
{
    const TabEntry* const entry = EntryOf(tab);
    return entry != nullptr && frame.modules != nullptr && frame.modules->Locked(entry->module);
}

const char* OrHigher(fl::Module module)
{
    return fl::LevelOf(module) < fl::kModuleCount ? " or higher" : "";
}

std::string NeedsLine(const Frame& frame, int tab)
{
    if (!Locked(frame, tab))
        return std::string();
    const TabEntry& entry = *EntryOf(tab);
    return std::string("The ") + entry.name + " page needs the " + fl::ModuleName(*frame.index, *frame.modules, entry.module) + OrHigher(entry.module) + " aboard.";
}

void NeedsTooltip(const Frame& frame, int tab)
{
    ImGui::PushStyleColor(ImGuiCol_Text, style::Text);
    ImGui::SetTooltip("%s", NeedsLine(frame, tab).c_str());
    ImGui::PopStyleColor();
}

std::string LeadTip(const Frame& frame, int tab, const char* usual)
{
    return Locked(frame, tab) ? NeedsLine(frame, tab) + " Press to see where it is sold." : usual;
}

void KeepWithinModules(const Frame& frame)
{
    Shared& shared = *frame.shared;
    if (shared.routeOwner == kTabBlackMarket && (Locked(frame, kTabBlackMarket) || Locked(frame, kTabMap))) {
        TakeOffTheMap(&shared);
        shared.routeOwner = kTabRoutes;  // not at the player's word: a route that is picked there comes up in its place
        if (frame.diagnostics)
            Log("ui: modules: the run on the map is let go of");
    }
    if (Locked(frame, kTabRoutes)) {
        const int owner = shared.routeOwner;
        LetGoOfPickedRoute(frame);
        shared.routeOwner = owner;  // likewise: the next one that is picked goes on the map as ever
    }
}

}  // namespace tv::ui