// Items: type part of a name, see who sells it and who buys it, and what it means to this pilot.
#include "ui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "fldata/format.h"
#include "fldata/holdsales.h"
#include "fldata/landing.h"
#include "fldata/resources.h"
#include "fldata/search.h"
#include "log.h"
#include "render/icons.h"
#include "render/style.h"
#include "tabs.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

// One base that trades the item, with what its row shows about the pilot worked out.
struct Row {
    fl::Listing listing;
    fl::Refusal shortOf;  // what the pilot lacks to buy it there; nothing where the base only buys it
    std::string refusal;  // the same in words; empty if there is nothing in the way
    std::string closed;   // that the story has closed the base, in words; empty if it has not
    bool shut = false;    // ...and the pilot is not in it
    std::string usually;  // the price there by the game's files, in words, where the trader asks something else now; else empty
    std::string noLanding;  // why no ship can land at the base, in words; empty if one can, or the pilot is in it
    bool OutOfReach() const { return shut || !noLanding.empty() || shortOf.Any(); }
};

struct State {
    const fl::Index* builtFor = nullptr;
    int knownVersion = -1;
    int askedVersion = -1;  // the prices on the page
    char text[64] = "";
    bool listStale = true;
    bool scrollToSelected = false;  // another tab asked for the item: bring its row into view
    std::vector<int> matches;

    int selected = -1;
    int shown = -1;  // the good the rest was made for
    std::vector<Row> sellers, buyers;
    bool moved = false;      // one of their prices at least is not that of the game's files
    float widest[2][2] = {};  // of the sellers and of the buyers: the widest name of a base and of a system...
    float measuredFont = 0.0f;  // ...in letters of this size; 0 when they are to be measured again
    std::string description;
    std::string mine;        // what it is to the pilot: "In your hold: 20", or that they fly it
    fl::Words contraband;    // who scans holds for it because it is illegal, as a sentence; empty if nobody does
    fl::Words sought;        // and who because they want it
    bool logPicture = true;  // the large picture has not been reported to the log since the item last changed
    int pageFrames = 0;      // frames the item's page has been drawn since it was made, for the log
    int rowsLogged[2] = {};  // rows whose places have been written there: where the pilot can buy it, and where not
};

State g_state;

constexpr char kClosed[] = "closed for now";  // behind the name of a base the story has closed

const char* CategoryName(fl::GoodCategory category)
{
    switch (category) {
    case fl::GoodCategory::Commodity: return "Commodity";
    case fl::GoodCategory::Equipment: return "Equipment";
    case fl::GoodCategory::Ship: return "Ship";
    default: return "Other";
    }
}

// The ship a ship package is built on; -1 if there is none.
int ShipOf(const fl::Index& index, const fl::Good& good)
{
    const int hull = index.goods.FindGood(good.hull);
    return hull >= 0 ? index.goods.FindShip(index.goods.goods[static_cast<size_t>(hull)].ship) : -1;
}

// The infocard of the thing a good stands for.
std::string Describe(const fl::Index& index, const fl::Good& good)
{
    uint32_t id = 0;
    if (good.category == fl::GoodCategory::Ship) {
        const int ship = ShipOf(index, good);
        if (ship >= 0)
            id = index.goods.ships[static_cast<size_t>(ship)].idsInfo;
    } else {
        const int item = index.goods.FindEquipment(good.equipment);
        if (item >= 0)
            id = index.goods.equipment[static_cast<size_t>(item)].idsInfo;
    }
    return id != 0 && index.resources != nullptr ? index.resources->Infocard(id) : std::string();
}

// Whether the pilot has it: in the hold, or under them.
std::string Mine(const Frame& frame, int good)
{
    if (frame.pilot == nullptr)
        return std::string();
    const fl::Good& what = frame.index->goods.goods[static_cast<size_t>(good)];
    if (what.category == fl::GoodCategory::Ship)
        return frame.pilot->ship >= 0 && ShipOf(*frame.index, what) == frame.pilot->ship ? "You are flying this ship." : std::string();
    for (const fl::Situation::Load& load : frame.pilot->cargo)
        if (load.good == good && load.count > 0)
            return "In your hold: " + fl::FormatNumber(load.count);
    return std::string();
}

// "Contraband to the Liberty Navy and Liberty Police.", "Robbers want it for themselves: Rogues and Outcasts." The factions with that legality that scan
// holds for a good, in the order of the game's file, which keeps each House's together. Those
// that give it no weight (water, oxygen) are not worth a word. Empty if there are none.
fl::Words ScanLine(const fl::Index& index, int good, fl::Legality legality, const char* begins)
{
    fl::Words names;
    if (static_cast<size_t>(good) >= index.goodScans.size())
        return names;
    for (const fl::Index::Scan& scan : index.goodScans[static_cast<size_t>(good)]) {
        if (scan.keenness <= 0 || scan.faction < 0 || static_cast<size_t>(scan.faction) >= index.factions.factions.size() ||
            index.factions.factions[static_cast<size_t>(scan.faction)].legality != legality)
            continue;
        const std::string name = fl::FactionInWords(index, scan.faction);
        bool there = false;  // the game has two factions called Liberty Navy
        for (const fl::Piece& other : names)
            there = there || other.text == name;
        if (!there)
            names.push_back({name, Leads::Faction, scan.faction});
    }
    if (names.empty())
        return names;
    const bool plain = legality == fl::Legality::Unlawful || names[0].text == fl::kUnknownFaction || names[0].text.compare(0, 4, "The ") == 0;
    fl::Words line = {{std::string(begins) + (plain ? " " : " the ")}};
    for (const fl::Piece& piece : ListedNames(names))
        line.push_back(piece);
    if (names.back().text.back() != '.')  // "Liberty Police, Inc." brings its own
        line.push_back({"."});
    return line;
}

void RebuildList(const Frame& frame)
{
    State& s = g_state;
    s.matches = fl::SearchGoods(*frame.index, s.text, frame.known);
    bool stillListed = false;
    for (const int good : s.matches)
        stillListed = stillListed || good == s.selected;
    if (!stillListed) {
        // Open on the first match that some base trades; many things in the data are sold nowhere.
        s.selected = s.matches.empty() ? -1 : s.matches[0];
        for (const int good : s.matches) {
            if (frame.index->goodTraded[static_cast<size_t>(good)]) {
                s.selected = good;
                break;
            }
        }
    }
    s.builtFor = frame.index;
    s.knownVersion = frame.knownVersion;
    s.listStale = false;
    if (frame.diagnostics)
        Log("ui: items: %u matches for '%s'", static_cast<unsigned>(s.matches.size()), s.text);
}

// Another tab has asked for an item. If what was typed into the search box would hide it, that goes.
void TakeRequest(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const int good = frame.shared->showGood;
    frame.shared->showGood = -1;
    if (good < 0 || static_cast<size_t>(good) >= index.goods.goods.size())
        return;
    const auto listedFor = [&](const char* text) {
        for (const int match : fl::SearchGoods(index, text, frame.known))
            if (match == good)
                return true;
        return false;
    };
    const bool known = listedFor("");
    if (known) {
        if (!listedFor(s.text))
            s.text[0] = '\0';
        s.selected = good;
        s.shown = -1;
        s.listStale = s.scrollToSelected = true;
    }
    if (frame.diagnostics)
        Log("ui: item tab: asked to show '%s'%s", index.goodNames[static_cast<size_t>(good)].c_str(), known ? "" : ", which no base visited so far trades");
}

Row RowOf(const Frame& frame, const fl::Listing& listing)
{
    Row row;
    row.listing = listing;
    row.closed = ClosedLine(frame, listing.base);
    const bool here = frame.pilot != nullptr && frame.pilot->base == listing.base;
    row.shut = !row.closed.empty() && !here;
    if (!here)
        row.noLanding = fl::WhyNoLanding(*frame.index, frame.pilot, listing.base);
    row.usually = UsuallyLine(frame, listing.base, g_state.shown);
    g_state.moved = g_state.moved || !row.usually.empty();
    return row;
}

void RebuildDetails(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    s.shown = s.selected;
    s.askedVersion = frame.askedVersion;
    s.moved = false;
    s.logPicture = true;
    s.pageFrames = 0;
    s.measuredFont = 0.0f;
    s.rowsLogged[0] = s.rowsLogged[1] = 0;
    s.sellers.clear();
    s.buyers.clear();
    s.description.clear();
    s.mine.clear();
    s.contraband.clear();
    s.sought.clear();
    if (s.selected < 0)
        return;
    const fl::Good& good = index.goods.goods[static_cast<size_t>(s.selected)];
    unsigned refused = 0;
    const fl::GoodListings listings = fl::WhoTrades(index, s.selected, frame.known, frame.asked);
    for (const fl::Listing& listing : listings.sellers) {
        Row row = RowOf(frame, listing);
        if (frame.pilot != nullptr) {
            row.shortOf = fl::CannotBuy(index, *frame.pilot, listing.base, *listing.line);
            row.refusal = RefusalText(frame, listing.base, *listing.line);
            refused += row.shortOf.Any();
        }
        s.sellers.push_back(std::move(row));
    }
    for (const fl::Listing& listing : listings.buyers) {
        s.buyers.push_back(RowOf(frame, listing));
    }
    // The best price is of no use where nobody can land: such bases come last, each part of the list by its price.
    for (std::vector<Row>* const rows : {&s.sellers, &s.buyers})
        std::stable_partition(rows->begin(), rows->end(), [](const Row& row) { return row.noLanding.empty(); });
    s.description = Describe(index, good);
    s.mine = Mine(frame, s.selected);
    if (good.category == fl::GoodCategory::Commodity) {
        s.contraband = ScanLine(index, s.selected, fl::Legality::Lawful, "Contraband to");
        s.sought = ScanLine(index, s.selected, fl::Legality::Unlawful, "Robbers want it for themselves:");
    }
    if (!frame.diagnostics)
        return;
    const char* name = index.goodNames[static_cast<size_t>(s.selected)].c_str();
    Log("ui: item '%s': sold at %u bases, only bought at %u", name, static_cast<unsigned>(s.sellers.size()), static_cast<unsigned>(s.buyers.size()));
    if (!s.mine.empty())
        Log("ui: item '%s' pilot: %s", name, s.mine.c_str());
    if (!s.contraband.empty() || !s.sought.empty())
        Log("ui: item '%s' scans: %s%s%s", name, fl::TextOf(s.contraband).c_str(), s.contraband.empty() || s.sought.empty() ? "" : " ", fl::TextOf(s.sought).c_str());
    for (const std::vector<Row>* const rows : {&s.sellers, &s.buyers}) {
        const auto noLanding = [](const Row& row) { return !row.noLanding.empty(); };
        if (const auto first = std::find_if(rows->begin(), rows->end(), noLanding); first != rows->end())
            Log("ui: item '%s' %s: no ship can land at %u of %u; the first: %s: %s", name, rows == &s.sellers ? "sellers" : "buyers",
                static_cast<unsigned>(std::count_if(rows->begin(), rows->end(), noLanding)), static_cast<unsigned>(rows->size()),
                index.baseNames[static_cast<size_t>(first->listing.base)].c_str(), first->noLanding.c_str());
    }
    if (refused > 0)
        for (const Row& row : s.sellers)
            if (row.shortOf.Any()) {
                Log("ui: item '%s' sellers: %u of %u out of reach; the first: %s: %s", name, refused, static_cast<unsigned>(s.sellers.size()),
                    index.baseNames[static_cast<size_t>(row.listing.base)].c_str(), row.refusal.c_str());
                break;
            }
}

// Which base it is (the column can be too narrow for its name), whose, how they regard the pilot,
// why no ship can land there, why the pilot cannot buy there, and what it usually costs there.
void BaseTooltip(const Frame& frame, const Row& row)
{
    std::string text = BaseAndSystem(*frame.index, row.listing.base);
    for (const std::string& line : {OwnerLine(frame, row.listing.base), row.noLanding, row.closed, row.refusal, row.usually})
        if (!line.empty())
            text += "\n" + line;
    ImGui::SetTooltip("%s", text.c_str());
}

void ListingTable(const Frame& frame, const char* id, const std::vector<Row>& rows, bool requirements)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (s.measuredFont != ImGui::GetFontSize()) {
        s.measuredFont = ImGui::GetFontSize();
        for (const bool sellers : {false, true}) {
            float* const widest = s.widest[sellers];
            widest[0] = widest[1] = 0.0f;
            for (const Row& row : sellers ? s.sellers : s.buyers) {
                widest[0] = std::max(widest[0], ImGui::CalcTextSize(index.baseNames[static_cast<size_t>(row.listing.base)].c_str()).x +
                                                    (row.closed.empty() ? 0.0f : ImGui::CalcTextSize(kClosed).x + ImGui::GetFontSize() * 0.5f));
                widest[1] = std::max(widest[1], ImGui::CalcTextSize(SystemOfBase(index, row.listing.base).c_str()).x);
            }
        }
    }
    double price = 0.0;
    for (const Row& row : rows)
        price = std::max(price, row.listing.price);
    const float* const widest = s.widest[requirements];
    std::vector<TableColumn> columns = {{"Base", ImGuiTableColumnFlags_WidthStretch, 2.0f, widest[0]},
                                        {"System", ImGuiTableColumnFlags_WidthStretch, 1.4f, widest[1]},
                                        {"Price", ImGuiTableColumnFlags_WidthFixed, 96.0f * frame.scale, PriceWidth(price, s.moved)}};
    if (requirements) {
        columns.push_back({"Level", ImGuiTableColumnFlags_WidthFixed, 56.0f * frame.scale, 0.0f});
        columns.push_back({"Standing", ImGuiTableColumnFlags_WidthFixed, 76.0f * frame.scale, 0.0f});
    }
    if (!BeginWholeTable(id, columns))
        return;
    SetUpTable(columns, FitTable(columns), frame.diagnostics && s.pageFrames == 3 ? requirements ? "sellers" : "buyers" : nullptr);
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGuiListClipper clipper;  // some things are sold at nearly every base there is
    clipper.Begin(static_cast<int>(rows.size()));
    while (clipper.Step()) {
        for (int line = clipper.DisplayStart; line < clipper.DisplayEnd; ++line) {
            const Row& row = rows[static_cast<size_t>(line)];
            const int base = row.listing.base;
            const char* name = index.baseNames[static_cast<size_t>(base)].c_str();
            const bool refused = row.OutOfReach();
            ImGui::TableNextRow();
            // Where the pilot cannot trade it, the row is drawn at the strength of a control that is switched off.
            ImGui::PushStyleVar(ImGuiStyleVar_Alpha, refused ? style.Alpha * style.DisabledAlpha : style.Alpha);
            ImGui::TableNextColumn();
            fl::Attitude attitude;
            double standing = 0.0;
            BaseAttitude(frame, base, &attitude, &standing);
            ImGui::PushID(base);
            ImGui::PushStyleColor(ImGuiCol_Text, AttitudeColour(attitude));
            if (RowNameLink(name))  // a press anywhere on the row opens the base's own page
                LeadTo(frame, Leads::Base, base);
            ImGui::PopStyleColor();
            ImGui::PopID();
            const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip);
            if (frame.diagnostics && s.pageFrames == 3 && s.rowsLogged[refused] < 4 && ImGui::IsItemVisible()) {
                ++s.rowsLogged[refused];
                char what[160];
                _snprintf_s(what, sizeof(what), _TRUNCATE, "ui: %s '%s'%s", requirements ? "seller" : "buyer", name, refused ? " (out of reach)" : "");
                LogCentre(what);
            }
            if (!row.closed.empty()) {
                ImGui::SameLine(0.0f, std::floor(ImGui::GetFontSize() * 0.5f));
                ImGui::TextDisabled("%s", kClosed);
            }
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(SystemOfBase(index, base).c_str());
            ImGui::TableNextColumn();
            PriceCell(frame, base, s.shown, row.listing.price);
            if (requirements) {
                // Whichever of the two the pilot falls short of stands out.
                ImGui::TableNextColumn();
                ImGui::PushStyleColor(ImGuiCol_Text, row.shortOf.level ? style::Bad : style::Text);
                LevelCell(row.listing.line->minLevel);
                ImGui::PopStyleColor();
                ImGui::TableNextColumn();
                ImGui::PushStyleColor(ImGuiCol_Text, row.shortOf.standing ? style::Bad : style::Text);
                StandingCell(row.listing.line->minRep);
                ImGui::PopStyleColor();
            }
            ImGui::PopStyleVar();
            if (hovered)
                BaseTooltip(frame, row);
        }
    }
    EndWholeTable();
}

// The picture, the name, what it is, what it is to the pilot, and who scans holds for it.
void DrawHeader(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    const fl::Good& good = index.goods.goods[static_cast<size_t>(s.shown)];
    icons::Picture picture;
    const bool pictured = frame.largeIconSize > 0.0f && icons::Find(s.shown, true, &picture);
    if (pictured) {
        // The picture, with the name and the rest beside it rather than on one line.
        ImGui::Image(picture.texture, ImVec2(frame.largeIconSize, frame.largeIconSize), picture.uv0, picture.uv1);
        if (s.logPicture) {
            s.logPicture = false;
            if (frame.diagnostics) {
                const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
                Log("ui: item '%s': picture centre at %.0f, %.0f, side %.0f", index.goodNames[static_cast<size_t>(s.shown)].c_str(),
                    (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, b.x - a.x);
            }
        }
        ImGui::SameLine();
        ImGui::BeginGroup();
    }
    HeadingText(index.goodNames[static_cast<size_t>(s.shown)].c_str());
    if (!pictured)
        ImGui::SameLine();
    ImGui::TextDisabled("%s, list price %s", CategoryName(good.category), fl::FormatNumber(index.goodPrices[static_cast<size_t>(s.shown)]).c_str());
    if (!s.mine.empty())
        ImGui::TextColored(style::Accent, "%s", s.mine.c_str());
    if (frame.pilot != nullptr && fl::UnitsAboard(index, *frame.pilot, s.shown) > 0 && !Locked(frame, kTabRoutes)) {
        ImGui::SameLine(0.0f, ImGui::CalcTextSize(" ").x * 2.0f);
        if (PressableWords("Where to sell it", style::Accent)) {
            frame.shared->showHold = s.shown;
            frame.shared->showTab = kTabRoutes;
        }
        ImGui::SetItemTooltip("Trade Routes: every base that takes it, with the jumps from where you are\nand what all of it brings.");
        if (frame.diagnostics && s.pageFrames == 3)
            LogCentre("ui: item 'Where to sell it' link");
    }
    if (pictured)
        ImGui::EndGroup();

    const char* const scannedBy = frame.diagnostics && s.pageFrames == 3 ? "ui: item scanned for by" : nullptr;
    if (!s.contraband.empty())
        TextWithNames(frame, s.contraband, style::Warning, scannedBy);
    if (!s.sought.empty()) {
        ImGui::PushID("sought");
        TextWithNames(frame, s.sought, style::Text, scannedBy);
        ImGui::PopID();
    }
    ImGui::PushTextWrapPos(0.0f);
    if (!s.description.empty() && ImGui::CollapsingHeader("Description"))
        ImGui::TextUnformatted(s.description.c_str());
    ImGui::PopTextWrapPos();
}

// How many bases a list has, and how many of them are of no use: "Sold at 3 bases (2 where you cannot land)".
std::string Counted(const char* done, const std::vector<Row>& list)
{
    const auto shut = std::count_if(list.begin(), list.end(), [](const Row& one) { return !one.noLanding.empty(); });
    std::string text = std::string(done) + " at " + fl::FormatNumber(static_cast<double>(list.size())) + (list.size() == 1 ? " base" : " bases");
    if (shut > 0)
        text += " (" + fl::FormatNumber(static_cast<double>(shut)) + " where you cannot land)";
    return text;
}

void DrawPage(const Frame& frame)
{
    State& s = g_state;
    ++s.pageFrames;
    DrawHeader(frame);
    if (s.moved)
        PricesHaveMoved(frame, false, frame.diagnostics && s.pageFrames == 3);

    SectionText(Counted("Sold", s.sellers).c_str());
    if (s.sellers.empty())
        ImGui::TextDisabled("No base %s%s.", frame.known != nullptr ? "you have been to " : "", s.buyers.empty() ? "trades it" : "has it for sale");
    else
        ListingTable(frame, "sellers", s.sellers, true);

    if (!s.buyers.empty()) {
        SectionText(Counted("Bought, but not sold,", s.buyers).c_str());
        ListingTable(frame, "buyers", s.buyers, false);
    }
}

// Why nothing is listed.
std::string NothingListed(const Frame& frame)
{
    const std::string yet = NothingYet(frame, "What the bases you land on trade is listed here once the game has saved.");
    if (!yet.empty())
        return yet;
    if (frame.known == nullptr)
        return "Nothing has that in its name.";
    return g_state.text[0] == '\0' ? "The bases you have been to trade nothing." : "Nothing that the bases you have been to trade has that in its name.";
}

}  // namespace

void DrawItems(const Frame& frame)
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
        s.listStale = true;  // another save game: more may be listed, and at more bases
        s.shown = -1;
    }
    TakeRequest(frame);

    // --- left: what to look for ----------------------------------------------------------------
    ImGui::BeginChild("what", ImVec2(300.0f * u, 0.0f), ImGuiChildFlags_Borders);
    if (frame.tabFrames == 1)
        ImGui::SetKeyboardFocusHere();  // the tab was just brought up: typing goes straight into the box
    if (FilterBox(frame, "search", s.text, sizeof(s.text)))
        s.listStale = true;
    if (frame.diagnostics && frame.tabFrames == 3)
        LogCentre("ui: item search box");
    if (s.listStale)
        RebuildList(frame);

    ImGui::BeginChild("list", ImVec2(0.0f, 0.0f));
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(s.matches.size()));
    if (s.scrollToSelected)
        for (size_t row = 0; row < s.matches.size(); ++row)
            if (s.matches[row] == s.selected)
                clipper.IncludeItemByIndex(static_cast<int>(row));
    while (clipper.Step()) {
        for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
            const int good = s.matches[static_cast<size_t>(row)];
            // Things no base trades are listed too, greyed: "you cannot buy this" is an answer.
            const bool traded = index.goodTraded[static_cast<size_t>(good)] != 0;
            ImGui::PushID(good);
            if (IconSelectable(frame, good, index.goodNames[static_cast<size_t>(good)].c_str(), good == s.selected, !traded))
                s.selected = good;
            if (s.scrollToSelected && good == s.selected) {
                s.scrollToSelected = false;
                if (!ImGui::IsItemVisible())
                    ImGui::SetScrollHereY(0.5f);
            }
            ImGui::PopID();
        }
    }
    s.scrollToSelected = false;
    ImGui::EndChild();
    ImGui::EndChild();

    if (s.selected != s.shown || s.askedVersion != frame.askedVersion)
        RebuildDetails(frame);

    // --- right: the item's page ------------------------------------------------------------------
    ImGui::SameLine();
    ImGui::BeginChild("where", ImVec2(0.0f, 0.0f));
    if (s.shown < 0)
        DimText(NothingListed(frame));
    else
        DrawPage(frame);
    ImGui::EndChild();
}

}  // namespace tv::ui
