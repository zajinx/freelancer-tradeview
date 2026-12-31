// The Market tab: what the bases of a living market (fldata/economy.h) would pay at this moment of the career. Above, what goes on
// in the world: goods a system runs short of or has too much of; under it, the prices the pilot has moved by selling.
// Only what is paid moves, where a good is taken and not for sale; what it costs where it is for sale is the game's price at all times.
//
// None of these numbers is the game's, except the price in its files, and the page says so. It names only places the pilot
// has been to, and no base their ship cannot land at (fldata/landing.h) unless they are in it. What is drawn is put together once and kept until the market, the save or the index is another.
#include "ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

#include "data/economy.h"
#include "fldata/eventwords.h"
#include "fldata/format.h"
#include "fldata/index.h"
#include "log.h"
#include "render/style.h"
#include "tabs.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

constexpr size_t kMarketsListed = 12;  // the rest have moved less, and the page says how many they are
constexpr size_t kBasesListed = 4;     // under an event

// One event, in words.
struct Happening {
    int system = -1, good = -1;
    bool runs = false;
    fl::Words what;    // "Shortage of Gold in Beta: bases that only buy it pay about 22% more. It is over in about 1 h 20 min."
    fl::Words prices;  // "Beta Station pays 183 instead of 150."
    bool onMap = false;
};

// One price the pilot has moved.
struct Row {
    int base = -1, good = -1, system = -1;
    std::string goodName, baseName, systemName;
    std::string change, inFiles, model, back;
    bool forTheBetter = false;  // the base pays more than in the game
    std::string why;            // for when the pointer is on the change
};

struct State {
    const fl::Index* index = nullptr;
    int version = -1, knownVersion = -1;
    const fl::Known* known = nullptr;
    std::vector<Happening> events;
    size_t elsewhere = 0;  // running ones in systems the pilot has not been to
    std::vector<Row> rows;
    size_t more = 0;       // moved ones that are not listed
    std::string how;       // the rules, in words
    int settle = 0;        // for the log file: after a change the page is written down once it has settled
    bool write = false;
};
State g_state;

const std::string& BaseNameAt(const Frame& frame, int base) { return frame.index->baseNames[static_cast<size_t>(base)]; }
const std::string& SystemNameAt(const Frame& frame, int system) { return frame.index->systemNames[static_cast<size_t>(system)]; }
const std::string& GoodNameAt(const Frame& frame, int good) { return frame.index->goodNames[static_cast<size_t>(good)]; }

// "22%", and "2.4%" where that is little.
std::string Percent(double part)
{
    char text[32];
    const double hundredths = std::fabs(part) * 100.0;
    std::snprintf(text, sizeof(text), hundredths < 9.95 ? "%.1f%%" : "%.0f%%", hundredths);
    return text;
}

std::string Change(double part) { return (part < 0.0 ? "-" : "+") + Percent(part); }

// "about 1 h 20 min": to the nearest ten minutes, as nothing here is exact to the minute.
std::string About(double seconds)
{
    const double tens = std::floor(std::max(0.0, seconds) / 600.0 + 0.5);
    return tens < 1.0 ? "a few minutes" : "about " + fl::PlayedText(tens * 600.0);
}

fl::Words WhatHappens(const Frame& frame, const fl::MarketEvent& event, double now)
{
    using namespace fl::economy;
    fl::Words words = {{event.shortage ? "Shortage of " : "Glut of "},
                       {GoodNameAt(frame, event.good), Leads::Good, event.good},
                       {" in "},
                       {SystemNameAt(frame, event.system), Leads::System, event.system}};
    const std::string than = event.shortage ? " more" : " less", most = "about " + Percent(event.most) + than;
    if (!event.Runs(now)) {
        words.push_back({": it ended " + About(now - event.ends) + " ago. Bases that only buy it paid " + most + "."});
        return words;
    }
    std::string text = ": bases that only buy it pay " + most + ".";
    if (now - event.begins < kBuildsUp)
        text = std::string(": what bases that only buy it pay is going ") + (event.shortage ? "up" : "down") + ", by about " + Percent(event.most) + " in " +
               About(event.begins + kBuildsUp - now) + ".";
    else if (event.ends - now < kFadesOut)
        text = ": bases that only buy it still pay about " + Percent(event.now) + than + ", on the way back to the usual.";
    words.push_back({text + " It began " + About(now - event.begins) + " ago and is over in " + About(event.ends - now) + "."});
    return words;
}

// What those bases of that system would pay that the pilot knows.
fl::Words PricesThere(const Frame& frame, const fl::EconomyNow& market, const fl::MarketEvent& event)
{
    fl::Words words;
    size_t taking = 0, noWayIn = 0, moved = 0, more = 0;
    const fl::Index& index = *frame.index;
    for (size_t i = 0; i < index.universe.bases.size(); ++i) {
        const int base = static_cast<int>(i);
        const fl::MarketGood* const offer = index.Offer(base, event.good);
        if (index.universe.bases[i].system != event.system || (frame.known != nullptr && !frame.known->Base(base)) || offer == nullptr || fl::HasForSale(*offer))
            continue;
        if (NoWayIn(frame, base)) {
            ++noWayIn;
            continue;
        }
        ++taking;
        const fl::MovedMarket* const at = market.Find(base, event.good);
        if (at == nullptr)
            continue;
        if (moved == kBasesListed) {
            ++more;
            continue;
        }
        words.push_back({moved++ == 0 ? "" : ", "});
        words.push_back({BaseNameAt(frame, base), Leads::Base, base});
        words.push_back({" pays " + fl::FormatNumber(at->price) + " instead of " + fl::FormatNumber(at->filePrice)});
    }
    if (moved > 0) {
        words.erase(words.begin());  // the empty one before the first
        words.push_back({more > 0 ? " and " + fl::FormatNumber(static_cast<double>(more)) + " more bases." : "."});
    } else if (taking > 0) {
        words.push_back({"No price there has moved by a whole credit yet."});
    } else if (noWayIn > 0) {
        words.push_back({"Your ship cannot land at the bases you know there that only buy it."});
    } else {
        words.push_back({"You have not been to a base there that only buys it."});
    }
    return words;
}

std::string WhyMoved(const Frame& frame, const fl::MovedMarket& market, double strength)
{
    using namespace fl::economy;
    std::string text = BaseNameAt(frame, market.base) + " buys it and has none for sale.";
    text += "\nWhat you have sold: " + Change(market.byPilot);
    if (market.byEvents != 0.0)
        text += "\nWhat goes on in the system: " + Change(market.byEvents);
    if (std::fabs(1.0 + market.byPilot + market.byEvents - market.factor) > 1e-6)
        text += "\nNo price goes below " + Percent(1.0 - kLowest * strength) + " of the game's.";
    return text;
}

std::string HowItWorks(double strength)
{
    using namespace fl::economy;
    return "Where a base has a good for sale, it always costs what it costs in the game. What moves is what bases pay that only buy it. Each load you sell "
           "makes it cheaper there. It goes by what the load is worth: 30,000 credits' worth brings the price down by about " +
           Percent(kLowest * strength * 30000.0 / (30000.0 + kDepth)) + ". Half of that wears off in " + fl::PlayedText(kHalfLife) +
           " played, and the other bases of the system that only buy it feel " + Percent(kNeighbours) +
           " of it. Shortages and gluts come and go by themselves: in a shortage a base pays up to " + Percent(kShortageMost * strength) +
           " more than in the game, in a glut up to " + Percent(kGlutMost * strength) + " less. No price goes below " + Percent(1.0 - kLowest * strength) +
           " of the game's. Only sales that your saves show count, and all times are time played.";
}

void Rebuild(const Frame& frame)
{
    State& s = g_state;
    s.index = frame.index;
    s.version = frame.economy != nullptr ? frame.economy->version : -1;
    s.knownVersion = frame.knownVersion;
    s.known = frame.known;
    s.settle = 3;
    s.events.clear();
    s.rows.clear();
    s.elsewhere = s.more = 0;
    if (frame.economy == nullptr || !frame.economy->haveSave)
        return;
    const fl::EconomyNow& market = frame.economy->market;
    for (const fl::MarketEvent& event : market.events) {
        const bool runs = event.Runs(market.at);
        if (frame.known != nullptr && !frame.known->System(event.system)) {
            s.elsewhere += runs;
            continue;
        }
        Happening one;
        one.system = event.system;
        one.good = event.good;
        one.runs = runs;
        one.what = WhatHappens(frame, event, market.at);
        if (runs)
            one.prices = PricesThere(frame, market, event);
        one.onMap = OnTheGamesMap(frame, event.system);
        s.events.push_back(std::move(one));
    }

    std::vector<const fl::MovedMarket*> moved;
    for (const fl::MovedMarket& one : market.markets)
        if (one.secondsToRest > 0.0 && (frame.known == nullptr || frame.known->Base(one.base)) && !NoWayIn(frame, one.base))
            moved.push_back(&one);
    std::stable_sort(moved.begin(), moved.end(), [](const fl::MovedMarket* a, const fl::MovedMarket* b) { return std::fabs(a->byPilot) > std::fabs(b->byPilot); });
    s.more = moved.size() - std::min(moved.size(), kMarketsListed);
    moved.resize(moved.size() - s.more);
    for (const fl::MovedMarket* const one : moved) {
        Row row;
        row.base = one->base;
        row.good = one->good;
        row.system = frame.index->universe.bases[static_cast<size_t>(one->base)].system;
        row.goodName = GoodNameAt(frame, one->good);
        row.baseName = BaseNameAt(frame, one->base);
        row.systemName = SystemNameAt(frame, row.system);
        row.change = Change(one->factor - 1.0);
        row.inFiles = fl::FormatNumber(one->filePrice);
        row.model = fl::FormatNumber(one->price);
        row.back = About(one->secondsToRest);
        row.forTheBetter = one->factor > 1.0;
        row.why = WhyMoved(frame, *one, market.strength);
        s.rows.push_back(std::move(row));
    }
    s.how = HowItWorks(market.strength);
}

// Whose prices these are: what the page may say of the game is what the writer has read back in it, and no more.
struct Whose {
    std::string warning;  // comes first, in the colour of one
    std::string text;
};
Whose WhosePrices(const Frame& frame)
{
    using State = data::PricesSet::State;
    const data::Economy& economy = *frame.economy;
    const data::PricesSet* const came = frame.pricesSet;
    const std::string preview = "The game still charges its own prices. These are what bases would pay in a living market: worked out by TradeView, not the game's.";
    const std::string whose = " They are worked out by TradeView.";
    const auto count = [](int prices) { return fl::FormatNumber(prices) + (prices == 1 ? " price" : " prices"); };
    if (economy.mode != EconomyMode::On)
        return {"", preview};
    if (came == nullptr)
        return {"", "These prices have not been set in the game yet." + whose};
    if (came->state == State::Failed) {
        Whose failed = {"Setting prices in the game went wrong and is switched off until you start the game again; TradeView.log says why.", preview};
        if (came->set > 0)
            failed.warning += " " + count(came->set) + (came->set == 1 ? " is" : " are") + " still to be put back: those of a base you are docked at once you have taken off, as its trader keeps his prices until then.";
        if (came->set + came->stuck > 0)
            failed.text = "These are the prices of a living market, worked out by TradeView, not the game's.";
        if (came->stuck > 0)
            failed.warning += " " + count(came->stuck) + " could not be put back: there the traders ask something else than the other pages show. Close the game before you play online: that puts them right.";
        return failed;
    }
    if (came->test)
        return {"A test is on (test_economy_factor in TradeView.ini): the prices set in the game are the test's and not these.", "These are worked out by TradeView, not the game's."};
    switch (came->state) {
    case State::Multiplayer:
        return {"", "This is not a single-player game, and nothing is set in it. " + preview};
    case State::NoPilot:
        return {"", "No game is being played. One that you load charges its own prices until it has saved again; then these are set in it." + whose};
    case State::NotSaved:
        // It may have saved: a list that comes too soon after the game before does not count (EconomyWriter::kSaveToListMs).
        return {"", "The game you loaded charges its own prices until TradeView has seen it save. It saves by itself when you leave a base and when you "
                    "arrive in another system, and a few seconds later these prices are set. A save in the first ten seconds may not count; then the next one does." + whose};
    case State::Docked:
        if (came->version != economy.version)
            break;
        return {"", "You are docked, and a trader keeps the prices of the moment you arrived. Here " + fl::FormatNumber(came->later) + (came->later == 1 ? " price is" : " prices are") +
                        " set once you have taken off; everywhere else the game charges these prices already" +
                        (came->leftAlone > 0 ? ", but for " + fl::FormatNumber(came->leftAlone) + " that could not be set." : ".") + whose};
    case State::Done:
        if (came->version != economy.version)
            break;  // that was the list of the save before
        if (came->leftAlone > 0)
            return {"", "The game charges these prices: " + count(came->set) + " set, and " + count(came->leftAlone) + " left as the game has them, as they could not be set." + whose};
        return {"", came->set == 0 ? "The game charges its own prices: none of them has moved by a whole credit." : "The game charges these prices: " + count(came->set) + " set." + whose};
    case State::Waiting:
        if (came->set > 0)
            return {"", count(came->set) + " that " + (came->set == 1 ? "was" : "were") + " set in the game " + (came->set == 1 ? "is" : "are") +
                            " still to be put back: those of a base you are docked at once you have taken off." + whose};
        return {"", "These prices have not been set in the game yet." + whose};
    default:
        break;
    }
    return {"", "The game is being given these prices." + whose};
}

void SayWhosePrices(const Frame& frame)
{
    const Whose whose = WhosePrices(frame);
    if (!whose.warning.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, style::Warning);
        ImGui::TextWrapped("%s", whose.warning.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::TextWrapped("%s", whose.text.c_str());
    static std::string said;  // it changes while the page is up, with nothing else on it
    const std::string all = whose.warning + (whose.warning.empty() ? "" : " ") + whose.text;
    if (frame.diagnostics && all != said) {
        said = all;
        Log("ui: market: says: %s", all.c_str());
    }
}

void Events(const Frame& frame, bool running)
{
    State& s = g_state;
    const float u = frame.scale;
    const auto count = static_cast<size_t>(std::count_if(s.events.begin(), s.events.end(), [running](const Happening& one) { return one.runs == running; }));
    if (!running && count == 0)
        return;
    SectionText(running ? "Shortages and gluts" : "Lately over");
    if (running && count == 0)
        DimText("None in the systems you have been to.");
    const float picture = frame.iconSize > 0.0f ? frame.iconSize : 1.0f;
    const char* const kShow = "Show on map";
    if (count > 0 && ImGui::BeginTable(running ? "running" : "over", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("picture", ImGuiTableColumnFlags_WidthFixed, picture);
        ImGui::TableSetupColumn("what", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("map", ImGuiTableColumnFlags_WidthFixed, std::ceil(ImGui::CalcTextSize(kShow).x + ImGui::GetStyle().FramePadding.x * 2.0f + 4.0f * u));
        for (size_t i = 0; i < s.events.size(); ++i) {
            const Happening& one = s.events[i];
            if (one.runs != running)
                continue;
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            const ImVec2 spot = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(picture, picture));
            DrawIcon(frame, one.good, spot);
            ImGui::TableNextColumn();
            ImGui::PushID("what");
            TextWithNames(frame, one.what, running ? style::Text : style::Dim, s.write ? "ui: market: event link" : nullptr);
            ImGui::PopID();
            if (!one.prices.empty()) {
                ImGui::PushID("prices");
                TextWithNames(frame, one.prices, style::Dim, s.write ? "ui: market: event link" : nullptr);
                ImGui::PopID();
            }
            ImGui::TableNextColumn();
            if (one.onMap) {
                const bool locked = Locked(frame, kTabMap);  // then the press brings up the page that says where the map is sold
                if (ImGui::SmallButton(kShow)) {
                    frame.shared->showTab = kTabMap;
                    if (!locked)
                        frame.shared->markSystem = one.system;
                    if (frame.diagnostics && !locked)
                        Log("ui: market: %s is asked for on the map", SystemNameAt(frame, one.system).c_str());
                }
                if (locked && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                    ImGui::SetTooltip("%s", LeadTip(frame, kTabMap, "").c_str());
                if (s.write)
                    LogCentre(("ui: market: 'Show on map' of " + SystemNameAt(frame, one.system)).c_str());
            }
            ImGui::PopID();
            if (s.write)
                Log("ui: market: %s: %s %s", running ? "runs" : "over", fl::TextOf(one.what).c_str(), fl::TextOf(one.prices).c_str());
        }
        ImGui::EndTable();
    }
    if (running && s.elsewhere > 0)
        DimText(s.elsewhere == 1 ? "One more goes on in a system you have not been to." : fl::FormatNumber(static_cast<double>(s.elsewhere)) + " more go on in systems you have not been to.");
}

void NameCell(const Frame& frame, const std::string& text, Leads leads, int index)
{
    ImGui::PushID(ImGui::TableGetColumnIndex());
    const bool link = LeadsSomewhere(frame, leads, index);
    NameLink(frame, leads, index, text.c_str(), link ? style::Bright : style::Text);
    if (link && g_state.write)
        LogCentre(("ui: market: link '" + text + "'").c_str());
    ImGui::PopID();
}

void Moved(const Frame& frame)
{
    const State& s = g_state;
    const float u = frame.scale;
    SectionText("Prices you have moved");
    if (s.rows.empty()) {
        DimText("None at the moment: nothing you have sold lately still shows.");
        return;
    }
    const auto wide = [](const std::string& text) { return ImGui::CalcTextSize(text.c_str()).x; };
    const auto figure = [&wide](const std::string& text) {
        ImGui::PushFont(style::FigureFont());
        const float width = wide(text);
        ImGui::PopFont();
        return width;
    };
    const float icon = frame.iconSize > 0.0f ? frame.iconSize + std::floor(6.0f * u) : 0.0f;
    float goods = 0.0f, bases = 0.0f, systems = 0.0f, changes = 0.0f, files = 0.0f, models = 0.0f, backs = 0.0f;
    for (const Row& row : s.rows) {
        goods = std::max(goods, icon + wide(row.goodName));
        bases = std::max(bases, wide(row.baseName));
        systems = std::max(systems, wide(row.systemName));
        changes = std::max(changes, figure(row.change));
        files = std::max(files, figure(row.inFiles));
        models = std::max(models, figure(row.model));
        backs = std::max(backs, wide(row.back));
    }
    if (ImGui::BeginTable("moved", 7, kTableFlags)) {
        const std::vector<TableColumn> columns = {{"Good", ImGuiTableColumnFlags_WidthStretch, 1.6f, goods},
                                                  {"Base", ImGuiTableColumnFlags_WidthStretch, 1.8f, bases},
                                                  {"System", ImGuiTableColumnFlags_WidthStretch, 1.2f, systems, 1},
                                                  {"Change", ImGuiTableColumnFlags_WidthFixed, 72.0f * u, changes},
                                                  {"Game's price", ImGuiTableColumnFlags_WidthFixed, 96.0f * u, files},
                                                  {"Living price", ImGuiTableColumnFlags_WidthFixed, 96.0f * u, models},
                                                  {"Back in", ImGuiTableColumnFlags_WidthFixed, 124.0f * u, backs}};
        const ColumnFit fit = FitTable(columns, 1);
        SetUpTable(columns, fit, s.write ? "moved prices" : nullptr);
        PushTallRows(frame);
        for (size_t i = 0; i < s.rows.size(); ++i) {
            const Row& row = s.rows[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            DrawIcon(frame, row.good, IconSpot(frame));
            NameCell(frame, row.goodName, Leads::Good, row.good);
            ImGui::TableNextColumn();
            NameCell(frame, row.baseName, Leads::Base, row.base);
            if (ImGui::TableNextColumn())
                NameCell(frame, row.systemName, Leads::System, row.system);
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, row.forTheBetter ? style::Good : style::Bad);
            FigureRight(row.change.c_str());
            ImGui::PopStyleColor();
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", row.why.c_str());
            if (s.write)
                LogCentre(("ui: market: change of '" + row.goodName + "' at '" + row.baseName + "'").c_str());
            ImGui::TableNextColumn();
            FigureRight(row.inFiles.c_str());
            ImGui::TableNextColumn();
            FigureRight(row.model.c_str());
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(row.back.c_str());
            ImGui::PopID();
            if (s.write)
                Log("ui: market: moved: %s at %s, %s: %s, %s instead of %s, back in %s", row.goodName.c_str(), row.baseName.c_str(), row.systemName.c_str(), row.change.c_str(),
                    row.model.c_str(), row.inFiles.c_str(), row.back.c_str());
        }
        PopTallRows(frame);
        ImGui::EndTable();
    }
    if (s.more > 0)
        DimText(fl::FormatNumber(static_cast<double>(s.more)) + (s.more == 1 ? " more has moved less." : " more have moved less."));
}

}  // namespace

void DrawMarket(const Frame& frame)
{
    State& s = g_state;
    const data::Economy* const economy = frame.economy;
    if (economy == nullptr) {
        ImGui::TextDisabled("Working out the markets...");
        return;
    }
    if (s.index != frame.index || s.version != economy->version || s.knownVersion != frame.knownVersion || s.known != frame.known)
        Rebuild(frame);
    if (frame.tabFrames == 1)
        s.settle = 3;
    s.write = s.settle > 0 && --s.settle == 0 && frame.diagnostics;

    if (economy->mode == EconomyMode::Off) {
        ImGui::TextWrapped("The living market is switched off (economy = off in TradeView.ini).");
        DimText("It shows what bases would pay if what you sell them made it cheaper and systems ran short of things. To see it, write economy = preview in TradeView.ini, "
                "which is in the game's EXE folder, and start the game again.");
        if (s.write)
            Log("ui: market: switched off");
        return;
    }
    if (economy->failed) {
        ImGui::TextWrapped("The markets could not be worked out; TradeView.log says why. The game charges its own prices, as always.");
        if (s.write)
            Log("ui: market: could not be worked out");
        return;
    }
    if (economy->noMemory) {
        const bool off = economy->whyNoMemory.empty();
        const data::PricesSet* const came = economy->mode == EconomyMode::On ? frame.pricesSet : nullptr;
        const char* const whose = came != nullptr && came->stuck > 0 ? " Some prices that were set in the game could not be put back. Close the game before you play online: that puts them right."
                                  : came != nullptr && came->set > 0 ? " The prices that were set in the game are put back, those of a base you are docked at once you have taken off."
                                                                     : " The game charges its own prices.";
        ImGui::TextWrapped("%s", ((off ? "The living market needs the ship's memory, and that is switched off (remember = off in TradeView.ini)."
                                       : "There is no living market at the moment, as it needs the ship's memory. " + economy->whyNoMemory) + whose).c_str());
        DimText("The game keeps writing over its own saves. Without the memory most of what you sold would be missing here, and shortages and gluts would change with each save.");
        if (s.write)
            Log("ui: market: there is no living market without the memory (%s)", off ? "remember = off" : "it cannot be used");
        return;
    }
    if (!economy->haveSave) {
        DimText(frame.multiplayer ? "Multiplayer game: the server keeps your pilot, and the living market goes by the saves on this computer. So there is none here, and no price is "
                                    "set in the game."
                                  : std::string(kNoSave) + " The markets start to move when the game first saves. In multiplayer they do not: they go by the saves on this computer, "
                                                           "and the server keeps your pilot.");
        if (s.write)
            Log("ui: market: there is no save game to go by");
        return;
    }
    if (s.write)
        Log("ui: market: %u events in sight, %u elsewhere; %u prices moved by the pilot, %u of them listed", static_cast<unsigned>(s.events.size()), static_cast<unsigned>(s.elsewhere),
            static_cast<unsigned>(s.rows.size() + s.more), static_cast<unsigned>(s.rows.size()));
    ImGui::BeginChild("market");
    SayWhosePrices(frame);
    Events(frame, true);
    Moved(frame);
    Events(frame, false);
    SectionText("How prices move");
    DimText(s.how);
    ImGui::EndChild();
    s.write = false;
}

}  // namespace tv::ui
