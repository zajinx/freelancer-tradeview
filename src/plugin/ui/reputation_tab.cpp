// The Reputation tab: how every faction regards the pilot, how that went over time, and how to raise it.
//
// What it says is worked out in reputation_view.cpp; here it is drawn. At the top is what matters
// now, on the left every faction the save lists, on the right the one that is picked. Plans are made
// when another faction is picked or something newer has been read, not in every frame.
#include "ui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "data/memory.h"
#include "fldata/format.h"
#include "fldata/landing.h"
#include "fldata/reprules.h"
#include "log.h"
#include "render/style.h"
#include "reputation_view.h"
#include "ui_common.h"

namespace tv::ui {
namespace {

using WayState = rep::Way::State;

enum Column { kFaction, kStanding, kChange, kColumns };

// A line at the top of the page.
struct StakeLine {
    int faction = -1;
    std::string name, text;
    ImVec4 mark = style::Text;
};

struct State {
    const fl::Index* builtFor = nullptr;
    int knownVersion = -1;
    bool haveRules = false;
    int historyVersion = -1;       // -1 while there is no history
    std::vector<std::string> names;

    // --- the list
    char filter[64] = "";
    rep::SortBy sortBy = rep::SortBy::Standing;
    bool descending = false;
    bool listStale = true;
    bool scrollToSelected = false;
    std::vector<rep::Row> rows;
    float widestName = 0.0f, widestWord = 0.0f, widestFont = 0.0f;  // of all factions, for letters of that size
    int selected = -1;
    bool pickedByPlayer = false;   // or by another tab; until then the page picks for them
    std::string comparedWith;      // the save that the changes are since, for the heading's tooltip

    // --- what matters now
    std::vector<StakeLine> stakes;
    bool nobodyLeft = false;       // everybody who owns a base the pilot knows is hostile already

    // --- the page
    bool pageStale = true;
    rep::Page page;
    rep::Since since;
    rep::Chart chart;
    std::vector<size_t> chartDots;  // the points of it that have a dot
    ImVec2 chartSize = ImVec2(0.0f, 0.0f);
    bool toTop = false;            // another faction: its page starts at the top
    bool allFights = false, allDetours = false;

    // --- for the log
    int listFrames = 0, pageFrames = 0;  // frames each has been drawn since something on it moved
    float scroll = 0.0f;
    bool chartLogged = false, noMatchLogged = false;
    int pointedAt = -1;            // the save whose tooltip was written down last
};

State g_state;

size_t At(int i) { return static_cast<size_t>(i); }

ImU32 Ink(ImVec4 colour, float alpha = 1.0f)
{
    colour.w *= alpha;
    return ImGui::GetColorU32(colour);
}

ImVec4 ChangeColour(double change) { return change < 0.0 ? style::Bad : style::Good; }

// Where the item drawn last is, if its middle is in sight.
void LogPlace(const char* format, ...)
{
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), middle((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
    if (!ImGui::IsRectVisible(ImVec2(middle.x - 1.0f, middle.y - 1.0f), ImVec2(middle.x + 1.0f, middle.y + 1.0f)))
        return;
    char what[200];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(what, sizeof(what), _TRUNCATE, format, args);
    va_end(args);
    LogCentre((std::string("ui: reputation: ") + what).c_str());
}

bool LogsPlaces(const Frame& frame) { return frame.diagnostics && g_state.pageFrames == 3; }

// The text on lines no wider than that, broken where there is a space and nowhere else. (Dear ImGui
// also breaks after a full stop or a comma, which cuts numbers in two: "-0." and "86".)
std::string OnLines(const std::string& text, float width)
{
    std::string lines;
    const float space = ImGui::CalcTextSize(" ").x;
    float used = 0.0f;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find_first_of(" \n", at), text.size());
        const float word = ImGui::CalcTextSize(text.c_str() + at, text.c_str() + end).x;
        const bool first = lines.empty() || lines.back() == '\n';
        if (!first && used + space + word > width) {
            lines += '\n';
            used = 0.0f;
        } else if (!first) {
            lines += ' ';
            used += space;
        }
        lines.append(text, at, end - at);
        used += word;
        if (end < text.size() && text[end] == '\n') {
            lines += '\n';
            used = 0.0f;
        }
        at = end + 1;
    }
    return lines;
}

// A tooltip for a sentence or two, broken into lines of a readable length.
void Tip(const std::string& text)
{
    if (!ImGui::BeginTooltip())
        return;
    ImGui::TextUnformatted(OnLines(text, ImGui::GetFontSize() * 24.0f).c_str());
    ImGui::EndTooltip();
}

void Wrapped(const ImVec4& colour, const std::string& text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    ImGui::TextUnformatted(OnLines(text, ImGui::GetContentRegionAvail().x).c_str());
    ImGui::PopStyleColor();
}

// Text that can be clicked, broken into lines where it has to be; it lights up under the pointer
// like the rows of a list. `name` is what in it leads to a page: see NameLink.
bool TextRow(const char* id, const ImVec4& colour, const std::string& text, const std::string& name)
{
    const std::string lines = OnLines(text, ImGui::GetContentRegionAvail().x);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::Selectable(id, false, 0, ImVec2(0.0f, ImGui::CalcTextSize(lines.c_str()).y));
    ImGui::GetWindowDrawList()->AddText(at, Ink(colour), lines.c_str());
    NameLineIn(at, lines, name, colour, ImGui::IsItemHovered());
    return clicked;
}

void Gap(const Frame& frame, float height)
{
    ImGui::Dummy(ImVec2(0.0f, std::floor(height * frame.scale)));
}

// --- what is on the page --------------------------------------------------------------------------------

const char* SortName(rep::SortBy by)
{
    return by == rep::SortBy::Name ? "name" : by == rep::SortBy::Change ? "change" : "standing";
}

void LogList()
{
    const State& s = g_state;
    std::string first;
    for (size_t i = 0; i < s.rows.size() && i < 4; ++i) {
        const rep::Row& row = s.rows[i];
        const std::string change = row.since.known ? rep::SignedShort(row.since.change) : std::string();
        first += (first.empty() ? "; the first: " : ", ") + row.name + " " + rep::Points(row.standing) + " " + AttitudeWord(row.attitude) + (change.empty() ? "" : " " + change);
    }
    Log("ui: reputation: list: %u factions, sorted by %s %s, filter '%s'%s", static_cast<unsigned>(s.rows.size()), SortName(s.sortBy),
        s.descending ? "downwards" : "upwards", s.filter, first.empty() ? "; none" : first.c_str());
}

bool Listed(int faction)
{
    for (const rep::Row& row : g_state.rows)
        if (row.faction == faction)
            return true;
    return false;
}

// Who the page is about when nobody has said: whoever matters most as things are, or who thinks worst of the pilot.
int FirstChoice()
{
    const State& s = g_state;
    for (const StakeLine& stake : s.stakes)
        if (Listed(stake.faction))
            return stake.faction;
    const rep::Row* lowest = nullptr;
    for (const rep::Row& row : s.rows)
        if (lowest == nullptr || row.standing < lowest->standing)
            lowest = &row;
    return lowest != nullptr ? lowest->faction : -1;
}

void Select(int faction)
{
    State& s = g_state;
    if (faction == s.selected)
        return;
    s.selected = faction;
    s.pageStale = s.toTop = true;
    s.allFights = s.allDetours = false;
}

void RebuildList(const Frame& frame)
{
    State& s = g_state;
    s.rows = rep::MakeRows(*frame.index, s.names, *frame.pilot, frame.history, s.selected, s.filter, s.sortBy, s.descending);
    if (!s.pickedByPlayer || !Listed(s.selected)) {
        const int before = s.selected;
        // What is typed is a question about the first that answers it.
        Select(s.filter[0] == '\0' ? FirstChoice() : s.rows.empty() ? s.selected : s.rows[0].faction);
        s.scrollToSelected = s.scrollToSelected || s.selected != before;
    }
    s.listStale = false;
    s.listFrames = 0;
    s.noMatchLogged = false;
    if (frame.diagnostics)
        LogList();
}

void RebuildStakes(const Frame& frame)
{
    State& s = g_state;
    s.stakes.clear();
    int owned = 0, lost = 0;  // of the bases known that a ship can land at
    for (size_t base = 0; base < frame.index->baseOwner.size(); ++base) {
        fl::Attitude attitude = fl::Attitude::Neutral;
        double standing = 0.0;
        if ((frame.known != nullptr && !frame.known->Base(static_cast<int>(base))) || !fl::CanLand(*frame.index, frame.pilot, static_cast<int>(base)) || !BaseAttitude(frame, static_cast<int>(base), &attitude, &standing))
            continue;
        ++owned;
        lost += attitude == fl::Attitude::Hostile;
    }
    s.nobodyLeft = owned > 0 && lost == owned;
    if (frame.repRules == nullptr || !rep::Usable(*frame.repRules))
        return;
    for (const fl::Stake& stake : fl::FactionsAtStake(*frame.index, *frame.repRules, *frame.pilot, frame.known)) {
        StakeLine line;
        line.faction = stake.faction;
        line.name = s.names[At(stake.faction)];
        line.text = rep::StakeText(*frame.index, s.names, stake, *frame.pilot);
        line.mark = stake.nearHostile ? style::Warning : AttitudeColour(stake.attitude);
        s.stakes.push_back(std::move(line));
    }
    if (!frame.diagnostics)
        return;
    if (s.stakes.empty())
        Log("ui: reputation: at stake: nobody");
    for (size_t i = 0; i < s.stakes.size() && i < 6; ++i)
        Log("ui: reputation: at stake %u: %s", static_cast<unsigned>(i + 1), s.stakes[i].text.c_str());
}

void LogWay(const rep::Way& way)
{
    const char* const state = way.state == WayState::Open ? "open" : way.state == WayState::Blocked ? "blocked" : "closed";
    std::string rest;
    if (!way.places.empty()) {
        const rep::Place& place = way.places[0];
        rest = (place.base >= 0 ? " At " : " ") + place.name + (place.where.empty() ? "" : " (" + place.where + ")") + (place.distance.empty() ? "" : ", " + place.distance) + ".";
        for (const rep::Hurdle& hurdle : place.first)
            rest += " " + hurdle.text;
    }
    if (!way.caution.empty())
        rest += " " + way.caution;
    Log("ui: reputation: way '%s': %s%s%s: %s%s", way.title.c_str(), state, way.gain.empty() ? "" : ", ", way.gain.c_str(), way.text.c_str(), rest.c_str());
}

void RebuildPage(const Frame& frame)
{
    State& s = g_state;
    const auto started = std::chrono::steady_clock::now();
    s.pageStale = false;
    s.pageFrames = 0;
    s.chartSize = ImVec2(0.0f, 0.0f);
    s.chartLogged = false;
    s.pointedAt = -1;
    s.page = rep::Page();
    s.since = rep::SinceTheSaveBefore(frame.history, s.selected);
    if (s.selected < 0)
        return;
    const bool rules = frame.repRules != nullptr && rep::Usable(*frame.repRules);
    if (rules) {
        s.page = rep::MakePage(*frame.index, *frame.repRules, s.names, *frame.pilot, frame.known, s.selected);
    } else {
        // Without the rules there is still the standing, and how it went.
        const std::string& nickname = frame.index->factions.factions[At(s.selected)].nickname;
        s.page.faction = s.selected;
        s.page.name = s.names[At(s.selected)];
        s.page.standing = frame.pilot->Standing(nickname);
        s.page.attitude = fl::AttitudeAt(s.page.standing);
        for (const rep::Row& row : s.rows)
            if (row.faction == s.selected)
                s.page.listed = row.listed;
    }
    if (!frame.diagnostics)
        return;
    std::string since = !s.page.listed ? "not in the save" : s.since.known ? rep::SignedShort(s.since.change) : "no save before it";
    if (s.page.listed && s.since.known)
        since = (since.empty() ? "no change" : since) + " since the save before";
    Log("ui: reputation: page: '%s', %s, %s, %s; %s; made in %.2f ms", s.page.name.c_str(), rep::Points(s.page.standing).c_str(), AttitudeWord(s.page.attitude), since.c_str(),
        !rules ? "no rules to plan with" : s.page.verdict.empty() ? "there are ways" : s.page.verdict.c_str(),
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
    if (!rules)
        return;
    LogWay(s.page.bribe);
    LogWay(s.page.jobs);
    for (const rep::Way& way : s.page.fights)
        LogWay(way);
    for (const rep::Way& way : s.page.detours)
        LogWay(way);
}

// Another tab, or a way on this one, asks for a faction. A filter that would hide it goes.
void TakeRequests(const Frame& frame)
{
    State& s = g_state;
    const int faction = frame.shared->showFaction;
    frame.shared->showFaction = -1;
    if (!LeadsSomewhere(frame, Leads::Faction, faction))
        return;
    if (frame.diagnostics)
        Log("ui: reputation: asked to show '%s'", s.names[At(faction)].c_str());
    s.filter[0] = '\0';
    s.pickedByPlayer = true;
    s.listStale = s.scrollToSelected = true;
    Select(faction);
}

// Brings everything up to date with what has been read since the last frame.
void Follow(const Frame& frame)
{
    State& s = g_state;
    const fl::Index& index = *frame.index;
    if (s.builtFor != &index) {
        s = State();
        s.builtFor = &index;
        s.names = rep::NamesApart(index);
    }
    TakeRequests(frame);
    const bool rules = frame.repRules != nullptr;
    const int history = frame.history != nullptr ? frame.history->version : -1;
    const bool newer = s.knownVersion != frame.knownVersion;
    if (newer || rules != s.haveRules)
        RebuildStakes(frame);
    if (newer || rules != s.haveRules || history != s.historyVersion)
        s.listStale = s.pageStale = true;
    if (history != s.historyVersion || newer) {
        s.comparedWith.clear();
        const rep::Since since = rep::SinceTheSaveBefore(frame.history, 0);
        if (since.known) {
            const data::History::Moment& moment = frame.history->moments[At(since.before)];
            s.comparedWith = "Since the save before: '" + (moment.title.empty() ? moment.file : moment.title) + "', " + rep::TimeText(moment.secondsPlayed) + " into the career.";
        }
    }
    s.knownVersion = frame.knownVersion;
    s.haveRules = rules;
    s.historyVersion = history;
}

// --- what matters now -----------------------------------------------------------------------------------
void Diamond(const Frame& frame, const ImVec4& colour)
{
    const float side = std::floor(4.0f * frame.scale), line = ImGui::GetTextLineHeight();
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::GetWindowDrawList()->AddNgonFilled(ImVec2(std::floor(at.x + side + 1.0f), std::floor(at.y + line * 0.5f)), side, Ink(colour), 4);
    ImGui::Dummy(ImVec2(side * 2.0f + 2.0f, line));
    ImGui::SameLine();
}

// At most three lines of text. What does not fit is named in the last of them, and said in full
// when the pointer rests on it.
void DrawStakes(const Frame& frame)
{
    const State& s = g_state;
    if (frame.repRules == nullptr || !rep::Usable(*frame.repRules))
        return;
    if (s.stakes.empty()) {
        // That nobody is close to it is good news only where there is somebody left.
        ImGui::TextDisabled(s.nobodyLeft ? "Every faction whose bases you know is hostile to you already." : "No faction whose bases you know is close to turning hostile.");
        return;
    }
    const float line = ImGui::GetTextLineHeight();
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x - std::floor(4.0f * frame.scale) * 2.0f - 2.0f - ImGui::GetStyle().ItemSpacing.x);
    std::vector<int> tall;
    int all = 0;
    for (const StakeLine& stake : s.stakes) {
        tall.push_back(std::max(1, static_cast<int>(ImGui::CalcTextSize(OnLines(stake.text, width).c_str()).y / line + 0.5f)));
        all += tall.back();
    }
    size_t shown = 0;
    int used = 0;
    const int room = all <= 3 ? 3 : 2;
    while (shown < s.stakes.size() && (shown == 0 || used + tall[shown] <= room))
        used += tall[shown++];

    for (size_t i = 0; i < shown; ++i) {
        ImGui::PushID(static_cast<int>(i));
        Diamond(frame, s.stakes[i].mark);
        if (!LeadsSomewhere(frame, Leads::Faction, s.stakes[i].faction))
            Wrapped(style::Text, s.stakes[i].text);
        else if (TextRow("##stake", style::Text, s.stakes[i].text, s.stakes[i].name))
            frame.shared->showFaction = s.stakes[i].faction;
        if (LogsPlaces(frame))
            LogPlace("stake '%s'", s.stakes[i].name.c_str());
        ImGui::PopID();
    }
    if (shown == s.stakes.size())
        return;
    const size_t left = s.stakes.size() - shown;
    const std::string also = "And " + s.stakes[shown].name + (left == 1 ? "." : left == 2 ? " and one other." : " and " + std::to_string(left - 1) + " others.");
    ImGui::TextDisabled("%s", also.c_str());
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
        std::string text;
        for (size_t i = shown; i < s.stakes.size() && i < shown + 8; ++i)
            text += (text.empty() ? "" : "\n") + s.stakes[i].text;
        Tip(text);
    }
}

// --- the list ----------------------------------------------------------------------------------------------
struct ListWidths {
    float bar, number, word, standing, change, list;  // no bar, no change: there is no room for it
};

ListWidths MeasureList(const Frame& frame, float room)
{
    State& s = g_state;
    const float u = frame.scale, font = ImGui::GetFontSize();
    const ImGuiStyle& style = ImGui::GetStyle();
    if (s.widestFont != font) {
        s.widestFont = font;
        ImGui::PushFont(style::HeadingFont());
        s.widestName = s.widestWord = ImGui::CalcTextSize("Faction").x + ImGui::GetFontSize() * 0.65f + style.FramePadding.x;  // with the arrow of what it is sorted by
        ImGui::PopFont();
        for (const std::string& name : s.names) {
            if (name == fl::kUnknownFaction)
                continue;  // it is in no row
            s.widestName = std::max(s.widestName, ImGui::CalcTextSize(name.c_str()).x);
            s.widestWord = std::max(s.widestWord, WidestWord(name));
        }
    }
    ListWidths widths;
    ImGui::PushFont(style::FigureFont());
    widths.number = std::ceil(ImGui::CalcTextSize("-0.000").x);
    widths.change = ImGui::CalcTextSize("+0.0044").x;
    ImGui::PopFont();
    widths.word = std::ceil(ImGui::CalcTextSize("friendly").x);
    widths.change = std::ceil(std::max(widths.change, ImGui::CalcTextSize("Change").x * 1.1f + 16.0f * u));
    widths.bar = std::floor((room < 900.0f * u ? 40.0f : 72.0f) * u);
    const float around = style.CellPadding.x * 2.0f * kColumns + style.ScrollbarSize + 4.0f, half = std::floor(room * 0.5f);
    const auto besides = [&] {  // the names
        widths.standing = widths.bar + widths.number + widths.word + std::floor(14.0f * u);
        return widths.standing + widths.change + around;
    };
    // As wide as the longest name asks for, but never more than half the window: there it takes two lines. A name is
    // never broken inside a word: what changed gives way first, and then the bars. Not what the list is sorted by.
    const float word = s.widestWord + 2.0f;
    if (besides() + word > half && s.sortBy != rep::SortBy::Change)
        widths.change = 0.0f;
    if (besides() + word > half)
        widths.bar = 0.0f;
    const float others = besides();
    widths.list = std::floor(std::max(std::min(half, s.widestName + 8.0f * u + others), word + others));
    return widths;
}

// From -1 to 1, with a mark at each threshold and at 0, filled from 0 to where the faction stands.
void StandingBar(const Frame& frame, float width, double standing, fl::Attitude attitude)
{
    const float u = frame.scale, line = ImGui::GetTextLineHeight(), height = std::floor(7.0f * u);
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    const ImVec2 a(std::floor(cursor.x), std::floor(cursor.y + (line - height) * 0.5f)), b(a.x + width, a.y + height);
    const auto x = [&](double value) { return std::floor(a.x + width * static_cast<float>((std::clamp(value, -1.0, 1.0) + 1.0) * 0.5)); };
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    canvas->AddRectFilled(a, b, ImGui::GetColorU32(ImGuiCol_FrameBg));
    const float zero = x(0.0), to = x(standing);
    if (to != zero)
        canvas->AddRectFilled(ImVec2(std::min(zero, to), a.y), ImVec2(std::max(zero, to), b.y), Ink(attitude == fl::Attitude::Neutral ? style::Dim : AttitudeColour(attitude)));
    canvas->AddRect(a, b, ImGui::GetColorU32(ImGuiCol_Border));
    const float over = std::floor(2.0f * u), thick = std::max(1.0f, std::floor(u));
    for (const double mark : {fl::kHostileStanding, fl::kBribedStanding})
        canvas->AddRectFilled(ImVec2(x(mark), a.y - over), ImVec2(x(mark) + thick, b.y + over), Ink(style::Bright, 0.75f));
    canvas->AddRectFilled(ImVec2(zero, a.y), ImVec2(zero + thick, b.y), Ink(style::Bright, 0.4f));
    ImGui::Dummy(ImVec2(width, line));
}

void Headings(const Frame& frame)
{
    const State& s = g_state;
    static const char* const kNames[kColumns] = {"Faction", "Standing", "Change"};
    int pointed = -1;
    ImGui::PushFont(style::HeadingFont());
    ImGui::PushStyleColor(ImGuiCol_Text, style::Bright);
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    for (int column = 0; column < kColumns; ++column) {
        if (!ImGui::TableSetColumnIndex(column))
            continue;  // there is no room for it
        ImGui::TableHeader(kNames[column]);
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            pointed = column;
        if (frame.diagnostics && s.listFrames == 3)
            LogPlace("column '%s'", kNames[column]);
    }
    ImGui::PopStyleColor();
    ImGui::PopFont();
    if (pointed == kStanding)
        Tip("From -1 to 1. Hostile from -0.60 down, friendly from 0.60 up: the marks on the bars, taken from the game's own code. They have not been tried out in flight.");
    else if (pointed == kChange)
        Tip(s.comparedWith.empty() ? "What changed since the save before. There is none yet." : s.comparedWith);
}

void FactionRow(const Frame& frame, const rep::Row& row, const ListWidths& widths)
{
    State& s = g_state;
    const ImGuiStyle& style = ImGui::GetStyle();
    const bool selected = row.faction == s.selected;
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::PushID(row.faction);
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = std::max(1.0f, ImGui::GetContentRegionAvail().x), line = ImGui::GetTextLineHeight();
    const std::string name = OnLines(row.name, width);
    const float height = ImGui::CalcTextSize(name.c_str()).y;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, style.CellPadding.y * 2.0f));  // as RowNameLink does
    if (ImGui::Selectable("##row", selected, ImGuiSelectableFlags_SpanAllColumns, ImVec2(0.0f, height)) && !selected) {
        s.pickedByPlayer = true;
        Select(row.faction);
        s.listStale = true;  // one that the save does not list is there only while it is picked
    }
    ImGui::PopStyleVar();
    if (!row.listed && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        Tip("Your save game does not list them, which counts as 0.");
    if (frame.diagnostics && s.listFrames == 3)
        LogPlace("row '%s'", row.name.c_str());
    if (selected && s.scrollToSelected) {
        s.scrollToSelected = false;
        if (!ImGui::IsItemVisible())
            ImGui::SetScrollHereY(0.5f);
    }
    ImGui::GetWindowDrawList()->AddText(at, Ink(selected ? style::Accent : row.listed ? style::Text : style::Dim), name.c_str());

    // The figures in the middle of a row that is two lines high.
    const float down = std::floor((height - line) * 0.5f);
    ImGui::TableNextColumn();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + down);
    const float left = ImGui::GetCursorPosX();
    ImGui::BeginGroup();
    if (widths.bar > 0.0f)
        StandingBar(frame, widths.bar, row.standing, row.attitude);
    else
        ImGui::Dummy(ImVec2(0.0f, line));
    ImGui::PushStyleColor(ImGuiCol_Text, AttitudeColour(row.attitude));
    const std::string number = rep::Points(row.standing);
    ImGui::PushFont(style::FigureFont());
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorPosX(left + widths.bar + std::floor(6.0f * frame.scale) + widths.number - ImGui::CalcTextSize(number.c_str()).x);
    ImGui::TextUnformatted(number.c_str());
    ImGui::PopFont();
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetCursorPosX(left + widths.bar + widths.number + std::floor(14.0f * frame.scale));
    ImGui::TextUnformatted(AttitudeWord(row.attitude));
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    if (frame.diagnostics && s.listFrames == 3)
        LogPlace("standing of '%s'", row.name.c_str());

    const bool wanted = ImGui::TableNextColumn();
    const std::string change = wanted && row.since.known ? rep::SignedShort(row.since.change) : std::string();
    if (!change.empty()) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + down);
        ImGui::PushStyleColor(ImGuiCol_Text, ChangeColour(row.since.change));
        FigureRight(change.c_str());
        ImGui::PopStyleColor();
    }
    ImGui::PopID();
}

void DrawList(const Frame& frame, const ListWidths& widths)
{
    State& s = g_state;
    if (FilterBox(frame, "filter", s.filter, sizeof(s.filter))) {
        s.listStale = s.scrollToSelected = true;
        s.pickedByPlayer = true;
    }
    if (frame.diagnostics && s.listFrames == 2)
        LogPlace("filter box");
    if (s.listStale)
        RebuildList(frame);
    ++s.listFrames;
    if (s.rows.empty()) {
        ImGui::TextDisabled(s.filter[0] != '\0' ? "No faction matches." : "Your save game lists no factions.");
        if (frame.diagnostics && !s.noMatchLogged)
            Log("ui: reputation: %s", s.filter[0] != '\0' ? "no faction matches" : "the save lists no factions");
        s.noMatchLogged = true;
        return;
    }
    const ImGuiTableFlags flags = (kTableFlags & ~ImGuiTableFlags_Resizable) | ImGuiTableFlags_Sortable | ImGuiTableFlags_ScrollY;
    if (!ImGui::BeginTable("factions", kColumns, flags))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Faction", ImGuiTableColumnFlags_WidthStretch, 1.0f, kFaction);
    ImGui::TableSetupColumn("Standing", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort, widths.standing, kStanding);
    ImGui::TableSetupColumn("Change", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_PreferSortDescending | (widths.change > 0.0f ? 0 : ImGuiTableColumnFlags_Disabled),
                            widths.change, kChange);
    Headings(frame);
    if (ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
        if (specs->SpecsCount > 0) {
            const int column = static_cast<int>(specs->Specs[0].ColumnUserID);
            const rep::SortBy by = column == kFaction ? rep::SortBy::Name : column == kChange ? rep::SortBy::Change : rep::SortBy::Standing;
            const bool descending = specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
            if (by != s.sortBy || descending != s.descending) {
                s.sortBy = by;
                s.descending = descending;
                s.pickedByPlayer = true;  // the page stays with whoever it is about
                RebuildList(frame);
            }
        }
        specs->SpecsDirty = false;
    }
    for (const rep::Row& row : s.rows)  // not even sixty of them
        FactionRow(frame, row, widths);
    s.scrollToSelected = false;
    ImGui::EndTable();
}

// --- the standing over time -----------------------------------------------------------------------------------
std::string OneLine(std::string text)
{
    std::replace_if(text.begin(), text.end(), [](char c) { return static_cast<unsigned char>(c) < 0x20; }, ' ');
    return text;
}

// "2 h", "45 min"
std::string MarkText(double seconds)
{
    const long long minutes = static_cast<long long>(seconds / 60.0 + 0.5);
    return minutes % 60 == 0 && minutes > 0 ? fl::FormatNumber(static_cast<double>(minutes / 60)) + " h" : rep::TimeText(seconds + 1.0);
}

void PointTooltip(const Frame& frame, size_t point)
{
    State& s = g_state;
    const data::History& history = *frame.history;
    const data::History::Moment& moment = history.moments[At(history.line[point])];
    const double standing = history.standing[At(s.selected)][point];
    const fl::Attitude attitude = fl::AttitudeAt(standing);
    const std::string title = OneLine(moment.title.empty() ? moment.file : moment.title);
    if (ImGui::BeginTooltip()) {
        HeadingText(title.c_str());
        ImGui::TextColored(AttitudeColour(attitude), "%s %s", rep::Points(standing).c_str(), AttitudeWord(attitude));
        ImGui::SameLine();
        ImGui::Text("after %s", rep::TimeText(moment.secondsPlayed).c_str());
        if (!moment.written.empty())
            ImGui::TextDisabled("saved %s", moment.written.c_str());
        ImGui::EndTooltip();
    }
    if (frame.diagnostics && s.pointedAt != static_cast<int>(point))
        Log("ui: reputation: chart tooltip: '%s', %s %s after %s", title.c_str(), rep::Points(standing).c_str(), AttitudeWord(attitude), rep::TimeText(moment.secondsPlayed).c_str());
    s.pointedAt = static_cast<int>(point);
}

void DrawChart(const Frame& frame, float height)
{
    State& s = g_state;
    const data::History& history = *frame.history;
    const float u = frame.scale, line = ImGui::GetTextLineHeight();
    const ImVec2 cursor = ImGui::GetCursorScreenPos(), corner(std::floor(cursor.x), std::floor(cursor.y));
    const ImVec2 size(std::floor(ImGui::GetContentRegionAvail().x), std::floor(height));
    if (size.x < 120.0f * u || size.y < line * 4.0f)
        return;
    const float gutter = ImGui::CalcTextSize("-0.6").x + 10.0f * u;
    const fl::DrawBox plot{std::floor(gutter), std::floor(3.0f * u), std::floor(size.x - 22.0f * u), std::floor(size.y - line - 6.0f * u)};
    if (s.chartSize.x != size.x || s.chartSize.y != size.y) {
        s.chartSize = size;
        s.chart = rep::MakeChart(history, s.selected, plot, static_cast<int>(plot.Width() / (76.0f * u)));
        s.chartDots = DotsToDraw(s.chart.points, 3.0f * u);
    }
    const rep::Chart& chart = s.chart;
    const auto on = [&corner](float x, float y) { return ImVec2(corner.x + x, corner.y + y); };
    const auto middleOfPixel = [](float value) { return std::floor(value) + 0.5f; };
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    const ImU32 words = Ink(style::Dim);

    // Where hostile and friendly begin, each by its line, a faint ground and its name.
    canvas->AddRectFilled(on(plot.left, plot.top), on(plot.right, chart.friendly), Ink(style::Good, 0.07f));
    canvas->AddRectFilled(on(plot.left, chart.hostile), on(plot.right, plot.bottom), Ink(style::Bad, 0.09f));
    const auto level = [&](float at, const char* label, ImU32 colour) {
        const float y = middleOfPixel(at);
        canvas->AddLine(on(plot.left, y), on(plot.right, y), colour);
        canvas->AddText(on(std::floor(plot.left - 6.0f * u - ImGui::CalcTextSize(label).x), std::floor(y - line * 0.5f)), words, label);
    };
    level(chart.friendly, "0.6", Ink(style::Good, 0.55f));
    level(chart.zero, "0", ImGui::GetColorU32(ImGuiCol_Border));
    level(chart.hostile, "-0.6", Ink(style::Bad, 0.55f));
    const auto name = [&](float top, float bottom, const char* word, const ImVec4& colour) {
        const float left = rep::RoomForName(chart, plot, ImGui::CalcTextSize(word).x, top, bottom, std::floor(6.0f * u));
        if (left >= 0.0f)  // otherwise the ground's colour and the line at its edge have to do
            canvas->AddText(on(std::floor(left), std::floor((top + bottom - line) * 0.5f)), Ink(colour, 0.8f), word);
    };
    name(plot.top, chart.friendly, "friendly", style::Good);
    name(chart.hostile, plot.bottom, "hostile", style::Bad);
    canvas->AddLine(on(plot.left, plot.bottom), on(plot.right, plot.bottom), ImGui::GetColorU32(ImGuiCol_Border));
    for (int i = 0; chart.secondsStep > 0.0 && i * chart.secondsStep <= chart.seconds * 1.0001; ++i) {
        const float x = middleOfPixel(plot.left + plot.Width() * static_cast<float>(i * chart.secondsStep / chart.seconds));
        const std::string text = i == 0 ? "0" : MarkText(i * chart.secondsStep);
        canvas->AddLine(on(x, plot.bottom), on(x, plot.bottom + 4.0f * u), ImGui::GetColorU32(ImGuiCol_Border));
        canvas->AddText(on(std::floor(x - ImGui::CalcTextSize(text.c_str()).x * 0.5f), std::floor(plot.bottom + 5.0f * u)), words, text.c_str());
    }

    for (size_t i = 1; i < chart.points.size(); ++i)
        canvas->AddLine(on(chart.points[i - 1].x, chart.points[i - 1].y), on(chart.points[i].x, chart.points[i].y), Ink(style::Text), 2.0f * u);
    for (const size_t i : s.chartDots) {
        const bool newest = i + 1 == chart.points.size();
        const float radius = newest ? 4.5f : 3.0f;
        const ImVec2 at = on(middleOfPixel(chart.points[i].x), middleOfPixel(chart.points[i].y));
        canvas->AddCircleFilled(at, (radius + 1.6f) * u, ImGui::GetColorU32(ImGuiCol_WindowBg));  // keeps it apart from the line and its neighbours
        canvas->AddCircleFilled(at, radius * u, Ink(newest ? style::Accent : style::Text));
        const bool told = LogsPlaces(frame) && InSight(at.y, at.y);
        if (told && newest)
            Log("ui: reputation: chart's newest point centre at %.0f, %.0f", std::floor(at.x), std::floor(at.y));
        else if (told && i < 6)
            Log("ui: reputation: chart's point %u centre at %.0f, %.0f", static_cast<unsigned>(i + 1), std::floor(at.x), std::floor(at.y));
    }
    if (frame.diagnostics && !s.chartLogged && !chart.points.empty()) {
        const std::vector<double>& standing = history.standing[At(s.selected)];
        Log("ui: reputation: chart: '%s', %u save%s over %s, from %s to %s", s.page.name.c_str(), static_cast<unsigned>(chart.points.size()), chart.points.size() == 1 ? "" : "s",
            rep::TimeText(chart.seconds).c_str(), rep::Points(standing.front()).c_str(), rep::Points(standing.back()).c_str());
    }
    s.chartLogged = true;

    ImGui::Dummy(size);
    if (chart.points.empty() || !ImGui::IsItemHovered())
        return;
    // The save nearest to the pointer. Along the line counts most; of several at the same time, the nearest in height.
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    size_t nearest = 0;
    float least = 0.0f;
    for (size_t i = 0; i < chart.points.size(); ++i) {
        const float away = std::fabs(corner.x + chart.points[i].x - mouse.x) * 8.0f + std::fabs(corner.y + chart.points[i].y - mouse.y);
        if (i == 0 || away <= least) {
            least = away;
            nearest = i;
        }
    }
    const float x = middleOfPixel(chart.points[nearest].x);
    canvas->AddLine(on(x, plot.top), on(x, plot.bottom), Ink(style::Bright, 0.5f));
    canvas->AddCircle(on(x, middleOfPixel(chart.points[nearest].y)), 7.0f * u, Ink(style::Bright), 0, 1.6f * u);
    PointTooltip(frame, nearest);
}

void DrawOverTime(const Frame& frame)
{
    const State& s = g_state;
    if (!s.page.listed)
        return;  // the line would be 0 from end to end, and the page has said why
    SectionText("Standing by time flown");
    if (frame.history == nullptr) {
        ImGui::TextDisabled("Reading your save games...");
        return;
    }
    if (frame.history->line.empty()) {
        ImGui::TextDisabled("There is no save game to draw a line from.");
        return;
    }
    DrawChart(frame, std::clamp(ImGui::GetWindowHeight() * 0.3f, 100.0f * frame.scale, 190.0f * frame.scale));
    if (frame.history->line.size() == 1)
        Wrapped(style::Dim, "One save game so far; the line starts with the next.");
}

// --- the ways to better standing -------------------------------------------------------------------------------
// A place: the base's name in the colour of its owners' regard, its system, and how far it is at the
// right-hand end; on two lines where one is too narrow. A press shows the base in Stations, or, where
// the place is only a system, the bases of that.
void PlaceRow(const Frame& frame, const rep::Place& place, int number)
{
    const float room = std::max(1.0f, ImGui::GetContentRegionAvail().x), gap = std::floor(10.0f * frame.scale), line = ImGui::GetTextLineHeight();
    const float name = ImGui::CalcTextSize(place.name.c_str()).x, where = ImGui::CalcTextSize(place.where.c_str()).x, away = ImGui::CalcTextSize(place.distance.c_str()).x;
    const bool two = name + (place.where.empty() ? 0.0f : gap + where) + (place.distance.empty() ? 0.0f : gap + away) > room;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float second = two ? line : 0.0f;
    ImVec4 colour = style::Bright;
    bool leads = true, pointed = false;
    if (place.base >= 0) {
        fl::Attitude attitude;
        double standing = 0.0;
        if (BaseAttitude(frame, place.base, &attitude, &standing) && attitude != fl::Attitude::Neutral)
            colour = AttitudeColour(attitude);
        ImGui::PushID(number);
        if (ImGui::Selectable("##place", false, 0, ImVec2(0.0f, line + second)))
            LeadTo(frame, Leads::Base, place.base);
        pointed = ImGui::IsItemHovered();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) {
            const std::string owner = OwnerLine(frame, place.base);
            Tip(owner + (owner.empty() ? "" : "\n") + "Click to see the base in Stations.");
        }
        if (LogsPlaces(frame))
            LogPlace("place '%s'", place.name.c_str());
        ImGui::PopID();
    } else if (place.system >= 0 && (frame.known == nullptr || frame.known->System(place.system))) {
        ImGui::PushID(number);
        if (ImGui::Selectable("##place", false, 0, ImVec2(0.0f, line + second)))
            LeadTo(frame, Leads::System, place.system);
        pointed = ImGui::IsItemHovered();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            Tip("Click to see the bases of this system in Stations.");
        if (LogsPlaces(frame))
            LogPlace("place '%s'", place.name.c_str());
        ImGui::PopID();
    } else {
        ImGui::Dummy(ImVec2(room, line + second));
        leads = false;
    }
    ImDrawList* const canvas = ImGui::GetWindowDrawList();
    canvas->AddText(at, Ink(colour), place.name.c_str());
    if (leads)
        NameLine(at, name, colour, pointed);
    canvas->AddText(ImVec2(two ? at.x : at.x + name + gap, at.y + second), Ink(style::Dim), place.where.c_str());
    canvas->AddText(ImVec2(std::floor(at.x + room - away), at.y + second), Ink(style::Dim), place.distance.c_str());
}

void HurdleRows(const Frame& frame, const rep::Place& place, int number)
{
    ImGui::PushID(number);
    for (size_t i = 0; i < place.first.size(); ++i) {
        const rep::Hurdle& hurdle = place.first[i];
        if (!LeadsSomewhere(frame, Leads::Faction, hurdle.faction)) {
            Wrapped(style::Warning, hurdle.text);
            continue;
        }
        ImGui::PushID(static_cast<int>(i));
        if (TextRow("##first", style::Warning, hurdle.text, g_state.names[At(hurdle.faction)]))
            frame.shared->showFaction = hurdle.faction;
        if (LogsPlaces(frame))
            LogPlace("hurdle about '%s'", g_state.names[At(hurdle.faction)].c_str());
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            Tip("Click to see how to raise it with " + g_state.names[At(hurdle.faction)] + ".");
        ImGui::PopID();
    }
    ImGui::PopID();
}

// What doing it once does to the others: the biggest few, the rest on demand.
void EffectRows(const Frame& frame, const rep::Way& way)
{
    constexpr size_t kFew = 4;
    if (way.effects.empty())
        return;
    bool* const all = ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID("all effects"));
    const size_t shown = *all || way.effects.size() <= kFew + 1 ? way.effects.size() : kFew;
    ImGui::TextDisabled("Doing it once also changes:");
    ImGui::PushFont(style::FigureFont());
    const float change = std::ceil(ImGui::CalcTextSize("+0.0044").x);
    ImGui::PopFont();
    const float after = std::ceil(ImGui::CalcTextSize("to -0.88 friendly").x);
    float word = 0.0f;
    for (size_t i = 0; i < shown; ++i)
        word = std::max(word, WidestWord(way.effects[i].name));
    const Sideways around("around the effects", LeastWidth({{"", 0, 0.0f, word}, {"", 0, 0.0f, change}, {"", 0, 0.0f, after}}));
    if (ImGui::BeginTable("effects", 3, ImGuiTableFlags_NoSavedSettings, ImVec2(around.Width(), 0.0f))) {
        ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("change", ImGuiTableColumnFlags_WidthFixed, change);
        ImGui::TableSetupColumn("after", ImGuiTableColumnFlags_WidthFixed, after);
        for (size_t i = 0; i < shown; ++i) {
            const rep::Effect& effect = way.effects[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            if (TextRow("##effect", style::Text, effect.name, effect.name))
                frame.shared->showFaction = effect.faction;
            if (LogsPlaces(frame))
                LogPlace("effect on '%s'", effect.name.c_str());
            ImGui::TableNextColumn();
            ImGui::PushStyleColor(ImGuiCol_Text, ChangeColour(effect.by));
            FigureRight(effect.change.c_str());
            ImGui::PopStyleColor();
            ImGui::TableNextColumn();
            ImGui::TextColored(AttitudeColour(effect.attitude), "to %s", effect.after.c_str());
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (way.effects.size() > kFew + 1) {
        char label[64];
        _snprintf_s(label, sizeof(label), _TRUNCATE, *all ? "Only the biggest###effects" : "%u more###effects", static_cast<unsigned>(way.effects.size() - kFew));
        if (ImGui::SmallButton(label)) {
            *all = !*all;
            g_state.pageFrames = 0;
        }
        if (LogsPlaces(frame))
            LogPlace("more effects");
    }
}

// The heading of a way that can be unfolded, with what it gains at the right-hand end. True if it is open.
bool WayHeading(const Frame& frame, const rep::Way& way)
{
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
    ImGui::PushFont(style::HeadingFont());
    ImGui::PushStyleColor(ImGuiCol_Text, way.state == WayState::Open ? style::Bright : style::Text);
    const bool open = ImGui::TreeNodeEx("##way", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen, "%s", way.title.c_str());
    const float title = ImGui::CalcTextSize(way.title.c_str()).x + ImGui::GetTreeNodeToLabelSpacing();
    ImGui::PopStyleColor();
    ImGui::PopFont();
    if (ImGui::IsItemToggledOpen()) {
        g_state.pageFrames = 0;
        if (frame.diagnostics && open)
            Log("ui: reputation: unfolded: '%s', %u place%s, %u effects", way.title.c_str(), static_cast<unsigned>(way.places.size()), way.places.size() == 1 ? "" : "s",
                static_cast<unsigned>(way.effects.size()));
    }
    if (LogsPlaces(frame))
        LogPlace("way '%s'", way.title.c_str());
    const float width = ImGui::CalcTextSize(way.gain.c_str()).x;
    if (ImGui::GetContentRegionAvail().x > title + width + 8.0f * frame.scale)
        ImGui::SameLine();
    ImGui::SetCursorPosX(std::floor(right - width));
    ImGui::TextColored(way.state == WayState::Open ? style::Good : style::Dim, "%s", way.gain.c_str());
    return open;
}

void DrawWay(const Frame& frame, const rep::Way& way)
{
    ImGui::PushID(static_cast<int>(way.kind));
    ImGui::PushID(way.with);
    const float indent = ImGui::GetTreeNodeToLabelSpacing();
    if (way.state == WayState::Closed) {
        // Nothing to unfold: what it is and why not, side by side.
        ImGui::Indent(indent);
        ImGui::PushFont(style::HeadingFont());
        ImGui::TextDisabled("%s", way.title.c_str());
        ImGui::PopFont();
        if (ImGui::GetItemRectSize().x < ImGui::GetContentRegionAvail().x * 0.45f)
            ImGui::SameLine();
        Wrapped(style::Dim, way.text);
        ImGui::Unindent(indent);
    } else {
        const bool open = WayHeading(frame, way);
        ImGui::Indent(indent);
        Wrapped(style::Text, way.text);
        if (!way.caution.empty())
            Wrapped(style::Warning, way.caution);
        for (size_t i = 0; i < way.places.size() && (open || i == 0); ++i) {
            const rep::Place& place = way.places[i];
            PlaceRow(frame, place, static_cast<int>(i));
            HurdleRows(frame, place, static_cast<int>(i));
            if (open && !place.who.empty())
                Wrapped(style::Dim, place.who);
            if (open && i > 0 && std::fabs(place.cost - way.places[0].cost) >= 1.0)
                Wrapped(style::Dim, "About " + fl::FormatNumber(place.cost) + " credits there.");
        }
        if (open) {
            if (!way.more.empty())
                Wrapped(style::Dim, way.more);
            Gap(frame, 2.0f);
            EffectRows(frame, way);
            for (const std::string& note : way.notes)
                Wrapped(style::Dim, note);
        }
        ImGui::Unindent(indent);
    }
    Gap(frame, 3.0f);
    ImGui::PopID();
    ImGui::PopID();
}

// The first of several ways of one kind, and the others on demand. `beyond`: how many the planner left out.
void DrawSeveral(const Frame& frame, const std::vector<rep::Way>& ways, int beyond, const char* one, const char* several, const char* id, bool* all)
{
    for (size_t i = 0; i < ways.size() && (*all || i == 0); ++i)
        DrawWay(frame, ways[i]);
    if (ways.size() < 2)
        return;
    const float indent = ImGui::GetTreeNodeToLabelSpacing();
    ImGui::Indent(indent);
    if (*all && beyond > 0) {
        char text[96];
        _snprintf_s(text, sizeof(text), _TRUNCATE, beyond == 1 ? "There is %d further one." : "There are %d further ones.", beyond);
        Wrapped(style::Dim, text);
    }
    char label[96];
    if (*all)
        _snprintf_s(label, sizeof(label), _TRUNCATE, "Only the first###%s", id);
    else
        _snprintf_s(label, sizeof(label), _TRUNCATE, "%u more %s###%s", static_cast<unsigned>(ways.size() - 1), ways.size() == 2 ? one : several, id);
    if (ImGui::SmallButton(label)) {
        *all = !*all;
        g_state.pageFrames = 0;
    }
    if (LogsPlaces(frame))
        LogPlace("more %s", id);
    ImGui::Unindent(indent);
    Gap(frame, 3.0f);
}

void DrawWays(const Frame& frame)
{
    State& s = g_state;
    SectionText("Ways to improve it");
    if (frame.repRules == nullptr) {
        ImGui::TextDisabled("Reading the game's rules of reputation...");
        return;
    }
    if (!rep::Usable(*frame.repRules)) {
        Wrapped(style::Warning, frame.repRules->warnings.empty() ? "The game's rules of reputation could not be read." : frame.repRules->warnings[0]);
        return;
    }
    const rep::Page& page = s.page;
    if (!page.verdict.empty()) {
        Wrapped(style::Text, page.verdict);
        Gap(frame, 3.0f);
    }
    // A bribe and jobs do in one go what takes ships by the dozen, so they come first even if
    // something else has to come before them; then what there is no way to do, a line each.
    for (const bool closed : {false, true}) {
        if ((page.bribe.state == WayState::Closed) == closed)
            DrawWay(frame, page.bribe);
        if ((page.jobs.state == WayState::Closed) == closed)
            DrawWay(frame, page.jobs);
        if (!page.fights.empty() && (page.fights[0].state == WayState::Closed) == closed)
            DrawSeveral(frame, page.fights, page.moreFights, "faction to fight", "factions to fight", "fights", &s.allFights);
    }
    if (!page.detours.empty()) {
        Wrapped(style::Dim, "Through others, whose regard carries over to them:");
        DrawSeveral(frame, page.detours, page.moreDetours, "way like it", "ways like it", "detours", &s.allDetours);
    }

    const bool open = ImGui::TreeNodeEx("##ground rules", ImGuiTreeNodeFlags_SpanAvailWidth | ImGuiTreeNodeFlags_NoTreePushOnOpen, "What these numbers rest on");
    if (ImGui::IsItemToggledOpen()) {
        s.pageFrames = 0;
        if (frame.diagnostics && open)
            Log("ui: reputation: ground rules unfolded");
    }
    if (LogsPlaces(frame))
        LogPlace("ground rules");
    if (open) {
        const float indent = ImGui::GetTreeNodeToLabelSpacing();
        ImGui::Indent(indent);
        for (int i = 0; i < rep::kGroundRulesCount; ++i)
            Wrapped(style::Dim, rep::kGroundRules[i]);
        ImGui::Unindent(indent);
    }
}

// --- the picked faction -------------------------------------------------------------------------------------------
void DrawHeader()
{
    const State& s = g_state;
    const rep::Page& page = s.page;
    HeadingText(page.name.c_str());
    ImGui::TextColored(AttitudeColour(page.attitude), "%s (%s)", AttitudeWord(page.attitude), rep::Points(page.standing).c_str());
    if (!page.listed) {
        Wrapped(style::Dim, "Your save game does not list them, which counts as 0.");
        return;
    }
    if (!s.since.known)
        return;
    const std::string change = rep::SignedShort(s.since.change);
    ImGui::SameLine();
    if (change.empty()) {
        ImGui::TextDisabled("as in the save before");
        return;
    }
    ImGui::TextColored(ChangeColour(s.since.change), "%s", change.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("since the save before");
}

void DrawPage(const Frame& frame)
{
    State& s = g_state;
    if (s.page.faction < 0) {
        ImGui::TextDisabled("Pick a faction to see how it regards you.");
        return;
    }
    ++s.pageFrames;
    DrawHeader();
    if (s.toTop)
        ImGui::SetNextWindowScroll(ImVec2(0.0f, 0.0f));
    s.toTop = false;
    ImGui::BeginChild("about", ImVec2(0.0f, 0.0f));
    ImGui::PushID(s.page.faction);  // what is folded open is so for this faction
    DrawOverTime(frame);
    DrawWays(frame);
    ImGui::PopID();
    if (frame.diagnostics) {
        // Something scrolled is somewhere else.
        const float scroll = ImGui::GetScrollY();
        if (scroll != s.scroll)
            s.pageFrames = 0;
        s.scroll = scroll;
        if (LogsPlaces(frame) && ImGui::GetScrollMaxY() > 0.0f) {
            const ImVec2 corner = ImGui::GetWindowPos(), size = ImGui::GetWindowSize();
            Log("ui: reputation: page's scroll bar at %.0f, from %.0f to %.0f", corner.x + size.x - ImGui::GetStyle().ScrollbarSize * 0.5f, corner.y, corner.y + size.y);
        }
    }
    ImGui::EndChild();
}

}  // namespace

void DrawReputation(const Frame& frame)
{
    State& s = g_state;
    if (frame.pilot == nullptr) {
        frame.shared->showFaction = -1;  // or the page would turn to it by itself once a save is read, however much later
        Wrapped(style::Dim, frame.multiplayer ? "Multiplayer game: the server keeps your pilot, so how the factions regard you is not known, and this page stays empty."
                                              : "No save game was found, so how the factions regard you is not known. This page fills once the game has saved. "
                                                "In multiplayer it stays empty: the server keeps your pilot.");
        if (frame.diagnostics && frame.tabFrames == 1)
            Log("ui: reputation: there is no pilot to show standings of");
        return;
    }
    if (frame.tabFrames == 1)
        s.listFrames = s.pageFrames = 0;
    Follow(frame);
    DrawStakes(frame);
    const ListWidths widths = MeasureList(frame, ImGui::GetContentRegionAvail().x);

    ImGui::BeginChild("which", ImVec2(widths.list, 0.0f));
    DrawList(frame, widths);
    ImGui::EndChild();
    if (s.pageStale)
        RebuildPage(frame);

    ImGui::SameLine();
    ImGui::BeginChild("page", ImVec2(0.0f, 0.0f));
    DrawPage(frame);
    ImGui::EndChild();
}

}  // namespace tv::ui
