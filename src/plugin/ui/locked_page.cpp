// What stands in the place of a page that needs a higher level of the ship's computer than is aboard: which level that is and
// what it does, what it costs, and where the pilot can buy it, nearest first.
#include "tabs.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "fldata/access.h"
#include "fldata/format.h"
#include "fldata/pilot.h"
#include "fldata/search.h"
#include "log.h"
#include "render/icons.h"
#include "render/style.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

constexpr float kPageWidth = 760.0f;  // in units: a few short columns and a few lines of text, not stretched over the window

struct Seller {
    fl::Listing listing;
    int jumps = -1;       // from where the pilot is; -1: not known, or no way is
    std::string way;      // "Alpha > Beta"; empty with it
    fl::Refusal shortOf;  // what the pilot lacks to buy it there
    std::string besides;  // for the pointer: whose base it is, and what is in the way there
    bool shut = false;    // the story has closed it
};

struct State {
    const fl::Index* builtFor = nullptr;
    int knownVersion = -1;
    int tab = -1;
    bool everything = false;
    int pageFrames = 0;
    std::string name, text, where;  // where: said in place of the list if that is empty
    double price = 0.0;             // below 0: not known
    std::vector<Seller> sellers;
    bool askLevel = false, askStanding = false;  // some base asks for one to sell it
    float widest[2] = {}, measuredFont = 0.0f;   // the widest name of a base and of a system, in letters of that size
};
State g_state;

// How far it is and by which way, over what the pilot knows and what is open to them.
void FindWay(const Frame& frame, Seller* seller)
{
    if (frame.pilot == nullptr || frame.pilot->system < 0)
        return;
    fl::JumpFilter filter;
    filter.known = frame.known;
    filter.avoidLocked = true;
    filter.closed = &frame.pilot->closedJumps;
    const std::vector<int> way = fl::ShortestPath(frame.index->universe, frame.pilot->system, frame.index->universe.bases[static_cast<size_t>(seller->listing.base)].system, filter);
    seller->jumps = static_cast<int>(way.size()) - 1;
    for (const int system : way)
        seller->way += (seller->way.empty() ? "" : " > ") + frame.index->systemNames[static_cast<size_t>(system)];
}

std::string Besides(const Frame& frame, const Seller& seller)
{
    const int base = seller.listing.base;
    std::string text = BaseAndSystem(*frame.index, base);
    std::string way;
    if (frame.pilot != nullptr && frame.pilot->base == base)
        way = "You are docked here.";
    else if (seller.jumps == 0)
        way = "In the system you are in.";
    else if (seller.jumps > 0)
        way = "The way: " + seller.way + ".";
    else if (frame.pilot != nullptr)
        way = "No way there is known that is open to you.";
    for (const std::string& line : {way, OwnerLine(frame, base), ClosedLine(frame, base), RefusalText(frame, base, *seller.listing.line)})
        if (!line.empty())
            text += "\n" + line;
    return text;
}

void Rebuild(const Frame& frame, int tab)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const fl::Module module = EntryOf(tab)->module;
    const int good = frame.modules->of[static_cast<int>(module)].good;
    s = State();
    s.builtFor = &index;
    s.knownVersion = frame.knownVersion;
    s.tab = tab;
    s.everything = frame.known == nullptr;
    s.name = fl::ModuleName(index, *frame.modules, module);
    s.text = fl::ModuleText(index, *frame.modules, module);
    s.price = good >= 0 ? index.goodPrices[static_cast<size_t>(good)] : -1.0;
    unsigned noWayIn = 0;  // sellers the pilot cannot get to, so none of those to go to

    if (good >= 0)
        for (const fl::Listing& listing : fl::WhoTrades(index, good, frame.known).sellers) {
            if (NoWayIn(frame, listing.base)) {
                ++noWayIn;
                continue;
            }
            Seller seller;
            seller.listing = listing;
            seller.shut = frame.pilot != nullptr && frame.pilot->Closed(listing.base) && frame.pilot->base != listing.base;
            if (frame.pilot != nullptr)
                seller.shortOf = fl::CannotBuy(index, *frame.pilot, listing.base, *listing.line);
            FindWay(frame, &seller);
            seller.besides = Besides(frame, seller);
            s.askLevel = s.askLevel || listing.line->minLevel > 0;
            s.askStanding = s.askStanding || listing.line->minRep > -1.0;
            s.sellers.push_back(std::move(seller));
        }
    std::stable_sort(s.sellers.begin(), s.sellers.end(), [](const Seller& a, const Seller& b) {  // they come cheapest first
        return static_cast<unsigned>(a.jumps) < static_cast<unsigned>(b.jumps);                 // -1 last
    });
    if (s.sellers.empty() && noWayIn > 0)
        s.where = std::string("The computer knows of ") + (noWayIn == 1 ? "a base that sells it, but your ship cannot land there." : "bases that sell it, but your ship cannot land at any of them.") +
                  (frame.known != nullptr ? " There may be another that you have not found yet." : " With modules = all in TradeView.ini the page opens without it.");
    else if (s.sellers.empty())  // some base sells it, or the page were not locked. Where the pilot has landed since the save is not known.
        s.where = frame.visited != nullptr ? "None of the bases the computer knows of sells it. Another base does: one you have not found yet, or one you have landed at since the save game it goes by."
                                           : "Where you have been could not be read. The bases you know that sell it are listed here once the game has saved again.";
    if (!frame.diagnostics)
        return;
    Log("ui: locked: %s: '%s', price %.0f, sold at %u bases that are known%s; aboard: %s; newest save read: %s", EntryOf(tab)->name, s.name.c_str(), s.price,
        static_cast<unsigned>(s.sellers.size()), noWayIn > 0 ? (", and at " + std::to_string(noWayIn) + " where the pilot cannot land").c_str() : "",
        frame.modules->level > 0 ? fl::LevelName(frame.modules->level).c_str() : "none", frame.modules->older ? "no" : "yes");
    for (size_t i = 0; i < s.sellers.size() && i < 8; ++i)
        Log("ui: locked: seller %u: %s, %d jumps, %.0f", static_cast<unsigned>(i + 1), index.baseNames[static_cast<size_t>(s.sellers[i].listing.base)].c_str(), s.sellers[i].jumps,
            s.sellers[i].listing.price);
}

void SellersTable(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (s.measuredFont != ImGui::GetFontSize()) {
        s.measuredFont = ImGui::GetFontSize();
        s.widest[0] = s.widest[1] = 0.0f;
        for (const Seller& seller : s.sellers) {
            s.widest[0] = std::max(s.widest[0], ImGui::CalcTextSize(index.baseNames[static_cast<size_t>(seller.listing.base)].c_str()).x);
            s.widest[1] = std::max(s.widest[1], ImGui::CalcTextSize(SystemOfBase(index, seller.listing.base).c_str()).x);
        }
    }
    double dearest = 0.0;
    for (const Seller& seller : s.sellers)
        dearest = std::max(dearest, seller.listing.price);
    const bool jumps = frame.pilot != nullptr && frame.pilot->system >= 0;
    std::vector<TableColumn> columns = {{"Base", ImGuiTableColumnFlags_WidthStretch, 2.0f, s.widest[0]}, {"System", ImGuiTableColumnFlags_WidthStretch, 1.4f, s.widest[1]}};
    if (jumps)
        columns.push_back({"Jumps", ImGuiTableColumnFlags_WidthFixed, 60.0f * frame.scale, 0.0f});
    columns.push_back({"Price", ImGuiTableColumnFlags_WidthFixed, 96.0f * frame.scale, FigureWidth(dearest)});
    if (s.askLevel)
        columns.push_back({"Level", ImGuiTableColumnFlags_WidthFixed, 56.0f * frame.scale, 0.0f});
    if (s.askStanding)
        columns.push_back({"Standing", ImGuiTableColumnFlags_WidthFixed, 76.0f * frame.scale, 0.0f});
    if (!BeginWholeTable("sellers", columns))
        return;
    SetUpTable(columns, FitTable(columns), frame.diagnostics && s.pageFrames == 3 ? "locked page" : nullptr);
    const ImGuiStyle& style = ImGui::GetStyle();
    for (const Seller& seller : s.sellers) {
        const int base = seller.listing.base;
        const char* const name = index.baseNames[static_cast<size_t>(base)].c_str();
        const bool outOfReach = seller.shut || seller.shortOf.Any();
        ImGui::TableNextRow();
        // As on Items: where the pilot cannot buy it, the row is as faint as a control that is switched off.
        ImGui::PushStyleVar(ImGuiStyleVar_Alpha, outOfReach ? style.Alpha * style.DisabledAlpha : style.Alpha);
        ImGui::TableNextColumn();
        fl::Attitude attitude;
        double standing = 0.0;
        BaseAttitude(frame, base, &attitude, &standing);
        ImGui::PushID(base);
        ImGui::PushStyleColor(ImGuiCol_Text, AttitudeColour(attitude));
        if (RowNameLink(name))
            LeadTo(frame, Leads::Base, base);
        ImGui::PopStyleColor();
        ImGui::PopID();
        const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
        if (frame.diagnostics && s.pageFrames == 3 && ImGui::IsItemVisible())
            LogCentre((std::string("ui: locked: seller '") + name + "'").c_str());
        ImGui::TableNextColumn();
        ImGui::TextUnformatted(SystemOfBase(index, base).c_str());
        if (jumps) {
            ImGui::TableNextColumn();
            if (seller.jumps >= 0)
                NumberCell(seller.jumps);
            else
                TextRight("-");
        }
        ImGui::TableNextColumn();
        NumberCell(seller.listing.price);
        if (s.askLevel) {
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, seller.shortOf.level ? style::Bad : style::Text);
            LevelCell(seller.listing.line->minLevel);
            ImGui::PopStyleColor();
        }
        if (s.askStanding) {
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, seller.shortOf.standing ? style::Bad : style::Text);
            StandingCell(seller.listing.line->minRep);
            ImGui::PopStyleColor();
        }
        ImGui::PopStyleVar();
        if (hovered)
            ImGui::SetTooltip("%s", seller.besides.c_str());
    }
    EndWholeTable();
}

}  // namespace

void DrawLockedPage(const Frame& frame, int tab)
{
    if (!Locked(frame, tab))
        return;
    State& s = g_state;
    if (s.builtFor != frame.index || s.knownVersion != frame.knownVersion || s.tab != tab || s.everything != (frame.known == nullptr))
        Rebuild(frame, tab);
    if (frame.tabFrames == 1)
        s.pageFrames = 0;
    ++s.pageFrames;

    ImGui::BeginChild("locked", ImVec2(std::min(ImGui::GetContentRegionAvail().x, std::floor(kPageWidth * frame.scale)), 0.0f));
    const int good = frame.modules->of[static_cast<int>(EntryOf(tab)->module)].good;
    icons::Picture picture;
    const bool pictured = frame.largeIconSize > 0.0f && good >= 0 && icons::Find(good, true, &picture);
    if (pictured) {
        ImGui::Image(picture.texture, ImVec2(frame.largeIconSize, frame.largeIconSize), picture.uv0, picture.uv1);
        ImGui::SameLine();
        ImGui::BeginGroup();
    }
    HeadingText(s.name.c_str());
    ImGui::PushTextWrapPos(0.0f);
    const fl::Module module = EntryOf(tab)->module;
    const std::string needs = fl::LevelName(module) + OrHigher(module);
    if (frame.modules->level > 0)
        ImGui::Text("You have %s; the %s page needs %s, fitted or in the hold.", fl::LevelName(frame.modules->level).c_str(), EntryOf(tab)->name, needs.c_str());
    else
        ImGui::Text("The %s page needs %s aboard, fitted or in the hold.", EntryOf(tab)->name, needs.c_str());
    if (s.price >= 0.0)
        ImGui::TextDisabled("List price %s", fl::FormatNumber(s.price).c_str());
    if (pictured)
        ImGui::EndGroup();
    if (frame.modules->older)
        ImGui::TextColored(style::Warning, "The newest save game could not be read, so this is as of an older one.");
    ImGui::Spacing();
    ImGui::TextUnformatted(s.text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    SectionText("Where to buy it");
    if (s.sellers.empty())
        DimText(s.where);
    else
        SellersTable(frame);
    ImGui::Spacing();
    DimText("The computer finds out what is aboard from the newest save game. The game makes one as you leave a base.");
    ImGui::EndChild();
}

}  // namespace tv::ui