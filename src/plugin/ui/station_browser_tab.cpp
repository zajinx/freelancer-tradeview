// Stations: pick a base; see whose it is, what it sells and buys, and what there is to read there.
#include "ui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fldata/basepage.h"
#include "fldata/format.h"
#include "fldata/landing.h"
#include "fldata/search.h"
#include "log.h"
#include "render/style.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

// The parts of a base's page, in the order of their tabs.
enum Part { kMarket, kDescription, kNews, kRumours, kParts };

// One good of the base's market, with what its row shows worked out.
struct Line {
    const fl::MarketGood* line = nullptr;
    double price = 0.0;
    fl::Refusal shortOf;  // what the pilot lacks to buy it; nothing where the base only buys it
    std::string refusal;  // the same in words; empty if there is nothing in the way
    std::string usually;  // the price here by the game's files, in words, where the trader asks something else now; else empty
};

struct State {
    // --- the list
    const fl::Index* builtFor = nullptr;
    int knownVersion = -1;
    int askedVersion = -1;  // the prices on the page
    int system = -1;
    char filter[64] = "";
    bool listStale = true;
    bool scrollToSelected = false;  // the base was picked for the player: bring its row into view
    std::vector<int> bases;         // what the list shows, in name order
    int selected = -1;

    // --- the page, made when another base is picked or a newer save has been read, and kept
    int shown = -1;                       // the base it is about
    const fl::Lore* shownLore = nullptr;  // the rumours and news it was made from: they are read later than the rest
    std::vector<Line> commodities, ships, equipment;  // in name order
    bool moved = false;                   // one of the prices at least is not that of the game's files
    float widestCargo = 0.0f, widestShip = 0.0f, widestItem = 0.0f;  // of their names...
    float measuredFont = 0.0f;            // ...in letters of this size; 0 when they are to be measured again
    fl::BasePage page;
    fl::Words owner;                      // the line about its owners
    std::string closed;                   // that the story has closed it; empty if it has not
    std::string noLanding;                // why no ship can land there; empty if one can
    fl::Attitude attitude = fl::Attitude::Neutral;
    bool docked = false;                  // the pilot is docked here
    int part = kMarket;                   // the part of it that is up
    bool toMarket = false;                // open the page at its market, whichever part was up before
    int scrolledFor[kParts] = {-1, -1, -1, -1};  // the base each part was last drawn for: another one starts at the top
    // Each text's height as it was last drawn, 0 until then, for a page that wide in letters that tall.
    std::vector<float> newsHeights, rumourHeights;
    float heightsWidth = 0.0f, heightsFont = 0.0f;

    // --- for the log
    int pageFrames = 0;                   // frames the page has been drawn since it was made
    bool logged[kParts] = {};             // what this part shows has been written down since the page was made
    bool tooltipLogged = false;
    int rowsLogged[2] = {};               // market rows whose places have been: within the pilot's reach, and out of it
};

State g_state;

bool Docked(const Frame& frame, int base)
{
    return base >= 0 && frame.pilot != nullptr && frame.pilot->base == base;
}

bool Contains(const std::vector<int>& list, int value)
{
    for (const int entry : list)
        if (entry == value)
            return true;
    return false;
}

const char* NameOf(const fl::Index& index, int base)
{
    return index.baseNames[static_cast<size_t>(base)].c_str();
}

void RebuildList(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (frame.known != nullptr && s.system >= 0 && !frame.known->System(s.system))
        s.system = -1;
    s.bases.clear();
    for (const int base : fl::SearchBases(index, s.filter, frame.known))
        if (s.system < 0 || index.universe.bases[static_cast<size_t>(base)].system == s.system)
            s.bases.push_back(base);
    if (!Contains(s.bases, s.selected)) {
        // Where the pilot is docked is the base they are most likely to want to know about.
        const int here = frame.pilot != nullptr ? frame.pilot->base : -1;
        s.selected = s.bases.empty() ? -1 : Contains(s.bases, here) ? here : s.bases[0];
        s.scrollToSelected = true;
    }
    s.builtFor = &index;
    s.knownVersion = frame.knownVersion;
    s.listStale = false;
    if (frame.diagnostics)
        Log("ui: stations: %u bases listed (system %d, filter '%s')", static_cast<unsigned>(s.bases.size()), s.system, s.filter);
}

// Another tab has asked for a base or a system. Whatever filter would hide it goes.
void TakeRequests(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const int system = frame.shared->showSystem, base = frame.shared->showBase;
    frame.shared->showSystem = frame.shared->showBase = -1;

    if (system >= 0 && static_cast<size_t>(system) < index.universe.systems.size()) {
        const bool known = frame.known == nullptr || frame.known->System(system);
        if (known) {
            s.system = system;
            s.filter[0] = '\0';
            s.listStale = true;
        }
        if (frame.diagnostics)
            Log("ui: station tab: asked to list system '%s'%s", index.systemNames[static_cast<size_t>(system)].c_str(), known ? "" : ", which has not been visited");
    }

    if (base >= 0 && static_cast<size_t>(base) < index.universe.bases.size()) {
        const bool known = frame.known == nullptr || frame.known->Base(base);
        if (known) {
            if (index.universe.bases[static_cast<size_t>(base)].system != s.system)
                s.system = -1;
            if (!Contains(fl::SearchBases(index, s.filter, frame.known), base))
                s.filter[0] = '\0';
            s.selected = base;
            s.shown = -1;
            s.listStale = s.scrollToSelected = s.toMarket = true;
        }
        if (frame.diagnostics)
            Log("ui: station tab: asked to show base '%s'%s", NameOf(index, base), known ? "" : ", which has not been visited");
    }
}

// --- making the page ------------------------------------------------------------------------------
void LogPage(double milliseconds, int storyReached)
{
    const State& s = g_state;
    const char* name = NameOf(*s.builtFor, s.shown);
    Log("ui: station '%s': %u market lines (%u commodities, %u ships, %u equipment)", name,
        static_cast<unsigned>(s.commodities.size() + s.ships.size() + s.equipment.size()), static_cast<unsigned>(s.commodities.size()),
        static_cast<unsigned>(s.ships.size()), static_cast<unsigned>(s.equipment.size()));

    unsigned sold = 0, refused = 0;
    const Line* first = nullptr;
    for (const std::vector<Line>* lines : {&s.commodities, &s.ships, &s.equipment})
        for (const Line& line : *lines) {
            sold += line.line->sells;
            refused += line.shortOf.Any();
            if (first == nullptr && line.shortOf.Any())
                first = &line;
        }
    Log("ui: station '%s' market: %u for sale, %u out of reach%s%s%s%s", name, sold, refused, first != nullptr ? "; the first: " : "",
        first != nullptr ? s.builtFor->goodNames[static_cast<size_t>(first->line->good)].c_str() : "", first != nullptr ? ": " : "",
        first != nullptr ? first->refusal.c_str() : "");

    std::string moved;
    for (const Line& line : s.commodities)
        if (!line.usually.empty())
            moved += (moved.empty() ? "" : ", ") + s.builtFor->goodNames[static_cast<size_t>(line.line->good)] + " " + fl::FormatNumber(line.price) + " instead of " +
                     fl::FormatNumber(s.builtFor->PriceAt(s.shown, line.line->good));
    if (s.moved)
        Log("ui: station '%s' prices that have moved: %s", name, moved.c_str());

    Log("ui: station '%s' header: %s%s%s%s%s%s%s", name, s.owner.empty() ? "(no owner named)" : fl::TextOf(s.owner).c_str(),
        s.page.storyOwner >= 0 ? " (by its mission)" : "", s.docked ? " You are docked here." : "", s.noLanding.empty() ? "" : " ", s.noLanding.c_str(),
        s.closed.empty() ? "" : " ", s.closed.c_str());

    char description[64] = "none";
    size_t bytes = 0;
    for (const std::string& part : s.page.description)
        bytes += part.size();
    if (!s.page.description.empty())
        _snprintf_s(description, sizeof(description), _TRUNCATE, "%u part%s, %u bytes", static_cast<unsigned>(s.page.description.size()),
                    s.page.description.size() == 1 ? "" : "s", static_cast<unsigned>(bytes));
    Log("ui: station '%s' page: description %s; news %u on show, %d not; rumours %u on show, %d not; latest from story point %d, the pilot is at %d; made in %.2f ms",
        name, description, static_cast<unsigned>(s.page.news.size()), s.page.newsHeldBack, static_cast<unsigned>(s.page.rumours.size()),
        s.page.rumoursHeldBack, s.page.latestStart, storyReached, milliseconds);
}

// The line about its owners. A base of the story has them from its mission, which says itself how they take the pilot.
// Nothing where the game names nobody: only what could not be read is not known.
fl::Words OwnerOnThePage(const Frame& frame)
{
    const State& s = g_state;
    fl::Words words = OwnerWords(frame, s.selected);
    if (!words.empty())
        return words;
    if (s.page.storyOwner >= 0) {
        const std::string name = FactionName(*frame.index, s.page.storyOwner);
        // The factions that are only the story's have no place in the list of Reputation: no way leads there.
        const bool listed = !frame.index->factions.factions[static_cast<size_t>(s.page.storyOwner)].story;
        words = {{"Owned by "}, {name, listed ? Leads::Faction : Leads::Nowhere, listed ? s.page.storyOwner : -1}};
        if (const std::string rest = fl::EndSentence(name).substr(name.size()); !rest.empty())
            words.push_back({rest});
    } else if (s.page.ownerUnread) {
        words = {{"Owner unknown."}};
    }
    return words;
}

void RebuildPage(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const auto started = std::chrono::steady_clock::now();
    s.commodities.clear();
    s.ships.clear();
    s.equipment.clear();
    s.shown = s.selected;
    s.askedVersion = frame.askedVersion;
    s.moved = false;
    s.shownLore = frame.lore;
    s.page = fl::MakeBasePage(index, frame.lore, s.selected, frame.storyReached);
    s.newsHeights.assign(s.page.news.size(), 0.0f);
    s.rumourHeights.assign(s.page.rumours.size(), 0.0f);
    s.docked = Docked(frame, s.selected);
    s.owner = OwnerOnThePage(frame);
    s.closed = ClosedLine(frame, s.selected);
    s.noLanding = fl::WhyNoLanding(index, frame.pilot, s.selected);
    double standing = 0.0;
    BaseAttitude(frame, s.selected, &s.attitude, &standing);
    s.pageFrames = 0;
    s.measuredFont = 0.0f;
    s.tooltipLogged = false;
    s.rowsLogged[0] = s.rowsLogged[1] = 0;
    for (bool& logged : s.logged)
        logged = false;
    if (s.selected < 0)
        return;

    // SearchGoods("") is every good in name order; keep the ones this base lists.
    std::vector<const fl::MarketGood*> byGood(index.goods.goods.size(), nullptr);
    for (const fl::MarketGood& line : index.markets.bases[static_cast<size_t>(s.selected)].goods)
        byGood[static_cast<size_t>(line.good)] = &line;
    for (const int good : fl::SearchGoods(index, "")) {
        Line line;
        line.line = byGood[static_cast<size_t>(good)];
        if (line.line == nullptr)
            continue;
        line.price = fl::PriceNow(index, frame.asked, s.selected, good);
        line.usually = UsuallyLine(frame, s.selected, good);
        s.moved = s.moved || !line.usually.empty();
        // Only what is for sale can be refused: a base buys from anyone.
        if (line.line->sells && frame.pilot != nullptr) {
            line.shortOf = fl::CannotBuy(index, *frame.pilot, s.selected, *line.line);
            line.refusal = RefusalText(frame, s.selected, *line.line);
        }
        switch (index.goods.goods[static_cast<size_t>(good)].category) {
        case fl::GoodCategory::Commodity: s.commodities.push_back(std::move(line)); break;
        case fl::GoodCategory::Ship: s.ships.push_back(std::move(line)); break;
        default: s.equipment.push_back(std::move(line)); break;
        }
    }
    if (frame.diagnostics)
        LogPage(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count(), frame.storyReached);
}

// --- the market -------------------------------------------------------------------------------------
// The first cell of a good's row: its picture and its name. A press anywhere on the row opens the
// good's own page. True while the pointer rests on the row.
bool GoodCell(const Frame& frame, const Line& line)
{
    State& s = g_state;
    const int good = line.line->good;
    const char* name = frame.index->goodNames[static_cast<size_t>(good)].c_str();
    ImGui::PushID(good);
    const ImVec2 spot = IconSpot(frame);
    if (RowNameLink(name))
        LeadTo(frame, Leads::Good, good);
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
    if (frame.diagnostics && s.pageFrames == 3 && s.rowsLogged[line.shortOf.Any()] < 4 && ImGui::IsItemVisible()) {
        ++s.rowsLogged[line.shortOf.Any()];
        char what[160];
        _snprintf_s(what, sizeof(what), _TRUNCATE, "ui: market row '%s'%s", name, line.shortOf.Any() ? " (out of reach)" : "");
        LogCentre(what);
    }
    DrawIcon(frame, good, spot);
    ImGui::PopID();
    return hovered;
}

// What the pilot cannot buy is drawn at the strength Dear ImGui gives a control that is switched off.
void PushRow(const Line& line)
{
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, line.shortOf.Any() ? style.Alpha * style.DisabledAlpha : style.Alpha);
}

// Ends the row, and says why the pilot cannot buy the thing, and what it usually costs, if the pointer rests on it.
void PopRow(const Frame& frame, const Line& line, bool hovered)
{
    State& s = g_state;
    ImGui::PopStyleVar();
    if (!hovered || (line.refusal.empty() && line.usually.empty()))
        return;
    ImGui::SetTooltip("%s%s%s", line.refusal.c_str(), line.refusal.empty() || line.usually.empty() ? "" : "\n", line.usually.c_str());
    if (frame.diagnostics && !s.tooltipLogged) {
        s.tooltipLogged = true;
        Log("ui: market tooltip: %s%s%s", line.refusal.c_str(), line.refusal.empty() || line.usually.empty() ? "" : " ", line.usually.c_str());
    }
}

// The picture in front of a name and the name, for how wide a column of them has to be.
float WithIcon(const Frame& frame, float name)
{
    return (frame.iconSize > 0.0f ? frame.iconSize + std::floor(6.0f * frame.scale) : 0.0f) + name;
}

void CommodityTable(const Frame& frame)
{
    const State& s = g_state;
    char title[64];
    _snprintf_s(title, sizeof(title), _TRUNCATE, "Commodities (%u)", static_cast<unsigned>(s.commodities.size()));
    SectionText(title);
    double price = 0.0;
    for (const Line& line : s.commodities)
        price = std::max(price, line.price);
    const std::vector<TableColumn> columns = {{"Commodity", ImGuiTableColumnFlags_WidthStretch, 3.0f, WithIcon(frame, s.widestCargo)},
                                              {"The base", ImGuiTableColumnFlags_WidthFixed, 96.0f * frame.scale, ImGui::CalcTextSize("only buys").x},
                                              {"Price", ImGuiTableColumnFlags_WidthFixed, 84.0f * frame.scale, PriceWidth(price, s.moved)}};
    if (!BeginWholeTable("commodities", columns))
        return;
    SetUpTable(columns, FitTable(columns), frame.diagnostics && s.pageFrames == 3 ? "commodities" : nullptr);
    PushTallRows(frame);
    ImGuiListClipper clipper;  // a base can list a hundred things, a dozen of them on screen
    clipper.Begin(static_cast<int>(s.commodities.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const Line& line = s.commodities[static_cast<size_t>(row)];
            ImGui::TableNextRow();
            PushRow(line);
            ImGui::TableNextColumn();
            const bool hovered = GoodCell(frame, line);
            ImGui::TableNextColumn();
            if (line.line->sells)
                ImGui::TextUnformatted("sells");
            else
                ImGui::TextDisabled("only buys");
            ImGui::TableNextColumn();
            PriceCell(frame, s.shown, line.line->good, line.price);
            PopRow(frame, line, hovered);
        }
    }
    PopTallRows(frame);
    EndWholeTable();
}

void GoodsTable(const Frame& frame, const char* id, const char* what, const std::vector<Line>& lines, float widest)
{
    char title[64];
    _snprintf_s(title, sizeof(title), _TRUNCATE, "%s (%u)", what, static_cast<unsigned>(lines.size()));
    SectionText(title);
    double price = 0.0;
    for (const Line& line : lines)
        price = std::max(price, line.price);
    const std::vector<TableColumn> columns = {
        {what, ImGuiTableColumnFlags_WidthStretch, 3.0f, WithIcon(frame, widest)},
        {"Price", ImGuiTableColumnFlags_WidthFixed, 96.0f * frame.scale, FigureWidth(price)},
        {"Level", ImGuiTableColumnFlags_WidthFixed, 56.0f * frame.scale, 0.0f},
        {"Standing", ImGuiTableColumnFlags_WidthFixed, 76.0f * frame.scale, 0.0f}};
    if (!BeginWholeTable(id, columns))
        return;
    SetUpTable(columns, FitTable(columns), frame.diagnostics && g_state.pageFrames == 3 ? id : nullptr);
    PushTallRows(frame);
    ImGuiListClipper clipper;  // a base can list a hundred things, a dozen of them on screen
    clipper.Begin(static_cast<int>(lines.size()));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const Line& line = lines[static_cast<size_t>(row)];
            ImGui::TableNextRow();
            PushRow(line);
            ImGui::TableNextColumn();
            const bool hovered = GoodCell(frame, line);
            ImGui::TableNextColumn();
            NumberCell(line.price);
            // Whichever of the two the pilot falls short of stands out.
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, line.shortOf.level ? style::Bad : style::Text);
            LevelCell(line.line->minLevel);
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, line.shortOf.standing ? style::Bad : style::Text);
            StandingCell(line.line->minRep);
            ImGui::PopStyleColor();
            PopRow(frame, line, hovered);
        }
    }
    PopTallRows(frame);
    EndWholeTable();
}

void DrawMarketOf(const Frame& frame)
{
    State& s = g_state;
    if (s.measuredFont != ImGui::GetFontSize()) {
        s.measuredFont = ImGui::GetFontSize();
        const auto widest = [&](const std::vector<Line>& lines) {
            float width = 0.0f;
            for (const Line& line : lines)
                width = std::max(width, ImGui::CalcTextSize(frame.index->goodNames[static_cast<size_t>(line.line->good)].c_str()).x);
            return width;
        };
        s.widestCargo = widest(s.commodities);
        s.widestShip = widest(s.ships);
        s.widestItem = widest(s.equipment);
    }
    if (s.commodities.empty() && s.ships.empty() && s.equipment.empty())
        ImGui::TextDisabled("Nothing is traded here.");
    if (s.moved)
        PricesHaveMoved(frame, false, frame.diagnostics && s.pageFrames == 3);
    if (!s.commodities.empty())
        CommodityTable(frame);
    if (!s.ships.empty())
        GoodsTable(frame, "ships", "Ships", s.ships, s.widestShip);
    if (!s.equipment.empty())
        GoodsTable(frame, "equipment", "Equipment", s.equipment, s.widestItem);
}

// --- what there is to read ----------------------------------------------------------------------------
void Gap(const Frame& frame)
{
    ImGui::Dummy(ImVec2(0.0f, std::floor(4.0f * frame.scale)));
}

void DrawDescription(const Frame& frame)
{
    const State& s = g_state;
    if (s.page.description.empty())
        ImGui::TextDisabled("Nothing is on record about this base.");
    for (size_t i = 0; i < s.page.description.size(); ++i) {
        if (i > 0) {
            Gap(frame);
            ImGui::Separator();
            Gap(frame);
        }
        ImGui::TextUnformatted(s.page.description[i].c_str());
    }
}

// Most of a long page is out of sight, and finding out where the lines of a text break is the
// slow part of drawing it. So a text's height is kept from when it was last drawn, and while it
// is out of sight only its room is taken. True if it is to be drawn; EndText then follows.
bool BeginText(float height)
{
    if (height > 0.0f && !ImGui::IsRectVisible(ImVec2(1.0f, height))) {
        ImGui::Dummy(ImVec2(0.0f, height));
        return false;
    }
    ImGui::BeginGroup();
    return true;
}

void EndText(float* height)
{
    ImGui::EndGroup();
    *height = ImGui::GetItemRectSize().y;
}

void DrawNews(const Frame& frame)
{
    State& s = g_state;
    if (s.page.news.empty())
        ImGui::TextDisabled(frame.lore == nullptr ? "The news has not come in yet." : "Nothing on the news screen.");
    for (size_t i = 0; i < s.page.news.size(); ++i) {
        const fl::BasePage::News& item = s.page.news[i];
        if (!BeginText(s.newsHeights[i]))
            continue;
        if (!item.headline.empty())
            HeadingText(item.headline.c_str());
        if (!item.text.empty())
            ImGui::TextUnformatted(item.text.c_str());
        Gap(frame);
        EndText(&s.newsHeights[i]);
    }
}

void DrawRumours(const Frame& frame)
{
    State& s = g_state;
    if (s.page.rumours.empty())
        ImGui::TextDisabled(frame.lore == nullptr ? "Nothing heard yet." : "Nobody in the bar has anything to tell.");
    for (size_t i = 0; i < s.page.rumours.size(); ++i) {
        const fl::BasePage::Rumour& rumour = s.page.rumours[i];
        if (!BeginText(s.rumourHeights[i]))
            continue;
        // People of one faction mostly come one after the other: said once for all of theirs.
        if (i == 0 || rumour.teller != s.page.rumours[i - 1].teller) {
            const std::string& teller = FactionName(*frame.index, rumour.teller);
            ImGui::PushID(static_cast<int>(i));
            ImGui::PushFont(style::HeadingFont());
            TextWithNames(frame, teller.empty() ? fl::Words{{"Heard in the bar"}} : fl::Words{{"Heard from "}, {teller, Leads::Faction, rumour.teller}}, style::Bright,
                          frame.diagnostics && !s.logged[kRumours] ? "ui: station rumour from" : nullptr);
            ImGui::PopFont();
            ImGui::PopID();
        }
        ImGui::Bullet();
        ImGui::TextUnformatted(rumour.text.c_str());
        EndText(&s.rumourHeights[i]);
    }
}

// --- the page -----------------------------------------------------------------------------------------
void LogPart(int part)
{
    State& s = g_state;
    if (s.logged[part])
        return;
    s.logged[part] = true;
    const char* name = NameOf(*s.builtFor, s.shown);
    // The first few of what is on it, each by its first line.
    const auto starts = [](const std::vector<const std::string*>& texts) {
        std::string all;
        for (size_t i = 0; i < texts.size() && i < 3; ++i)
            all += ", '" + texts[i]->substr(0, texts[i]->find('\n')).substr(0, 60) + "'";
        return all;
    };
    std::vector<const std::string*> texts;
    if (part == kDescription) {
        for (const std::string& text : s.page.description)
            texts.push_back(&text);
        Log("ui: station '%s' shows its description: %u parts%s", name, static_cast<unsigned>(texts.size()), starts(texts).c_str());
    } else if (part == kNews) {
        for (const fl::BasePage::News& item : s.page.news)
            texts.push_back(&item.headline);
        Log("ui: station '%s' shows its news: %u%s", name, static_cast<unsigned>(texts.size()), starts(texts).c_str());
    } else if (part == kRumours) {
        for (const fl::BasePage::Rumour& rumour : s.page.rumours)
            texts.push_back(&rumour.text);
        Log("ui: station '%s' shows its rumours: %u%s", name, static_cast<unsigned>(texts.size()), starts(texts).c_str());
    } else {
        Log("ui: station '%s' shows its market", name);
    }
}

// What a pilot wants to know at a glance.
void DrawHeader(const Frame& frame)
{
    const State& s = g_state;
    const bool log = frame.diagnostics && s.pageFrames == 3;
    HeadingText(NameOf(*frame.index, s.shown));
    ImGui::SameLine();
    NameLink(frame, Leads::System, frame.index->universe.bases[static_cast<size_t>(s.shown)].system, SystemOfBase(*frame.index, s.shown).c_str(), style::Dim);
    if (log)
        LogCentre("ui: station header: its system");

    if (!s.owner.empty())
        TextWithNames(frame, s.owner, AttitudeColour(s.attitude), log ? "ui: station header: owner" : nullptr);
    if (s.docked) {
        // Beside the owners where there is room, under them where there is not.
        const char* const docked = "You are docked here.";
        const float room = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x - ImGui::GetItemRectMax().x;
        if (!s.owner.empty() && room > ImGui::CalcTextSize(docked).x + ImGui::GetStyle().ItemSpacing.x)
            ImGui::SameLine();
        ImGui::TextColored(style::Accent, "%s", docked);
    }
    // In the colours the Map has for them: that no ship can land here is a fact about the place, that the story has closed it is news.
    const struct { const std::string& line; const ImVec4& colour; } words[] = {{s.noLanding, style::Dim}, {s.closed, style::Bad}};
    for (const auto& [line, colour] : words)
        if (!line.empty()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(colour, "%s", line.c_str());
            ImGui::PopTextWrapPos();
        }
}

void DrawPage(const Frame& frame)
{
    State& s = g_state;
    ++s.pageFrames;
    DrawHeader(frame);

    // What follows ### is the tab's identity, so that it stays the same tab whatever its count.
    char labels[kParts][40] = {"Market", "Description", "News###news", "Rumours###rumours"};
    if (frame.lore != nullptr) {
        _snprintf_s(labels[kNews], sizeof(labels[kNews]), _TRUNCATE, "News (%u)###news", static_cast<unsigned>(s.page.news.size()));
        _snprintf_s(labels[kRumours], sizeof(labels[kRumours]), _TRUNCATE, "Rumours (%u)###rumours", static_cast<unsigned>(s.page.rumours.size()));
    }
    static const char* const kNames[kParts] = {"Market", "Description", "News", "Rumours"};
    int part = -1;
    if (ImGui::BeginTabBar("parts")) {
        for (int i = 0; i < kParts; ++i) {
            const bool lit = i == s.part;  // its label is in the colour of what is selected
            if (lit)
                ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
            const bool up = ImGui::BeginTabItem(labels[i], nullptr, i == kMarket && s.toMarket ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None);
            if (lit)
                ImGui::PopStyleColor();
            if (frame.diagnostics && s.pageFrames == 3) {
                char what[64];
                _snprintf_s(what, sizeof(what), _TRUNCATE, "ui: station part '%s'", kNames[i]);
                LogCentre(what);
            }
            if (up) {
                part = i;
                ImGui::EndTabItem();
            }
        }
        ImGui::EndTabBar();
    }
    // Dear ImGui brings the tab up a frame after it is asked to; the market is there at once.
    if (s.toMarket)
        part = kMarket;
    s.toMarket = false;
    if (part < 0)
        return;
    s.part = part;

    if (s.scrolledFor[part] != s.shown) {
        s.scrolledFor[part] = s.shown;
        ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
    }
    ImGui::BeginChild(kNames[part], ImVec2(0.0f, 0.0f));
    const float width = ImGui::GetContentRegionAvail().x, font = ImGui::GetFontSize();
    if (width != s.heightsWidth || font != s.heightsFont) {
        s.heightsWidth = width;
        s.heightsFont = font;
        s.newsHeights.assign(s.page.news.size(), 0.0f);
        s.rumourHeights.assign(s.page.rumours.size(), 0.0f);
    }
    if (part == kMarket) {
        DrawMarketOf(frame);
    } else {
        ImGui::PushTextWrapPos(0.0f);
        if (part == kDescription)
            DrawDescription(frame);
        else if (part == kNews)
            DrawNews(frame);
        else
            DrawRumours(frame);
        ImGui::PopTextWrapPos();
    }
    ImGui::EndChild();
    if (frame.diagnostics)
        LogPart(part);
}

// --- the list -----------------------------------------------------------------------------------------
// A small filled diamond at the right-hand end of the row drawn last.
void DrawDockedMark(const Frame& frame)
{
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const float side = std::floor(5.0f * frame.scale);
    const ImVec2 centre(std::floor(b.x - side * 2.0f), std::floor((a.y + b.y) * 0.5f));
    ImGui::GetWindowDrawList()->AddNgonFilled(centre, side, ImGui::GetColorU32(style::Accent), 4);
    if (frame.diagnostics && frame.tabFrames == 3 && InSight(centre.y, centre.y))
        Log("ui: station tab: docked mark centre at %.0f, %.0f", centre.x, centre.y);
}

void BaseRow(const Frame& frame, int base, bool logPlace)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    fl::Attitude attitude;
    double standing = 0.0;
    BaseAttitude(frame, base, &attitude, &standing);
    ImGui::PushID(base);
    ImGui::PushStyleColor(ImGuiCol_Text, AttitudeColour(attitude));
    if (ListSelectable(NameOf(index, base), base == s.selected))
        s.selected = base;
    ImGui::PopStyleColor();
    const bool docked = Docked(frame, base);
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        std::string text = OwnerLine(frame, base);
        for (const std::string& line : {std::string(docked ? "You are docked here." : ""), fl::WhyNoLanding(index, frame.pilot, base), ClosedLine(frame, base)})
            if (!line.empty())
                text += (text.empty() ? "" : "\n") + line;
        if (!text.empty())
            ImGui::SetTooltip("%s", text.c_str());
    }
    if (logPlace) {
        char what[160];
        _snprintf_s(what, sizeof(what), _TRUNCATE, "ui: station row '%s'", NameOf(index, base));
        LogCentre(what);
    }
    if (docked)
        DrawDockedMark(frame);
    if (s.system < 0) {
        ImGui::SameLine();
        ImGui::TextDisabled("%s", SystemOfBase(index, base).c_str());
    }
    ImGui::PopID();
}

void DrawList(const Frame& frame)
{
    State& s = g_state;
    int rowsLogged = 0;
    ImGui::BeginChild("list", ImVec2(0.0f, 0.0f));
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(s.bases.size()));
    if (s.scrollToSelected)
        for (size_t row = 0; row < s.bases.size(); ++row)
            if (s.bases[row] == s.selected)
                clipper.IncludeItemByIndex(static_cast<int>(row));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const int base = s.bases[static_cast<size_t>(row)];
            // The log gets the places of the first few rows in sight, and of the one picked.
            const bool logPlace = frame.diagnostics && frame.tabFrames == 3 && ImGui::IsRectVisible(ImVec2(1.0f, ImGui::GetTextLineHeight())) &&
                                  (rowsLogged < 8 || base == s.selected);
            rowsLogged += logPlace;
            BaseRow(frame, base, logPlace);
            if (s.scrollToSelected && base == s.selected) {
                s.scrollToSelected = false;
                if (!ImGui::IsItemVisible())
                    ImGui::SetScrollHereY(0.5f);
            }
        }
    }
    s.scrollToSelected = false;
    ImGui::EndChild();
}

// Why nothing is listed.
std::string NothingListed(const Frame& frame)
{
    const State& s = g_state;
    const std::string yet = NothingYet(frame, "The bases you land on are listed here once the game has saved.");
    if (!yet.empty())
        return yet;
    const std::string system = s.system >= 0 ? " in " + frame.index->systemNames[static_cast<size_t>(s.system)] : std::string();
    if (s.filter[0] == '\0')
        return frame.known != nullptr ? "You have not landed anywhere" + system + " yet." : "There is no base" + system + ".";
    return "No base" + std::string(frame.known != nullptr ? " you have been to" : "") + system + " has that in its name.";
}

}  // namespace

void DrawStations(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const float u = frame.scale;
    if (s.builtFor != &index) {
        s.listStale = true;
        s.selected = -1;
        s.shown = -1;
    }
    if (s.knownVersion != frame.knownVersion) {
        s.listStale = true;  // another save game: the list may have grown; the base picked stays if it is still there
        s.shown = -1;        // and the pilot is somewhere else, or further on in the story
    }
    TakeRequests(frame);

    // --- left: which base ---------------------------------------------------------------------
    ImGui::BeginChild("which", ImVec2(270.0f * u, 0.0f), ImGuiChildFlags_Borders);
    if (SystemCombo("##system", index, &s.system, "All systems", -1.0f, frame.known))
        s.listStale = true;
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputTextWithHint("##filter", "Filter by name", s.filter, sizeof(s.filter)))
        s.listStale = true;
    if (frame.diagnostics && frame.tabFrames == 3)
        LogCentre("ui: station filter box");
    if (s.listStale)
        RebuildList(frame);
    DrawList(frame);
    ImGui::EndChild();

    if (s.selected != s.shown || s.shownLore != frame.lore || s.askedVersion != frame.askedVersion)
        RebuildPage(frame);

    // --- right: the base's page -----------------------------------------------------------------
    ImGui::SameLine();
    ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
    if (s.shown >= 0)
        DrawPage(frame);
    else
        DimText(NothingListed(frame));
    ImGui::EndChild();
}

}  // namespace tv::ui
