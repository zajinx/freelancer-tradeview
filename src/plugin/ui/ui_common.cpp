#include "ui_common.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "fldata/doubles.h"
#include "fldata/format.h"
#include "fldata/ini_reader.h"
#include "fldata/landing.h"
#include "fldata/search.h"
#include "imgui_internal.h"  // ItemAdd and ButtonBehavior, for a name that is an item; a table's columns, to set their widths
#include "log.h"
#include "render/icons.h"
#include "render/style.h"
#include "reputation_view.h"
#include "tabs.h"

namespace tv::ui {

const std::string& FactionName(const fl::Index& index, int faction)
{
    static const std::string none;
    return faction >= 0 && static_cast<size_t>(faction) < index.factionNames.size() ? index.factionNames[static_cast<size_t>(faction)] : none;
}

bool BaseAttitude(const Frame& frame, int base, fl::Attitude* attitude, double* standing)
{
    *attitude = fl::Attitude::Neutral;
    *standing = 0.0;
    if (frame.pilot == nullptr || !fl::StandingAt(*frame.index, *frame.pilot, base, standing))
        return false;
    *attitude = fl::AttitudeAt(*standing);
    return true;
}

ImVec4 AttitudeColour(fl::Attitude attitude)
{
    return attitude == fl::Attitude::Hostile ? style::Bad : attitude == fl::Attitude::Friendly ? style::Good : style::Text;
}

const char* AttitudeWord(fl::Attitude attitude)
{
    return attitude == fl::Attitude::Hostile ? "hostile" : attitude == fl::Attitude::Friendly ? "friendly" : "neutral";
}

fl::Words OwnerWords(const Frame& frame, int base)
{
    const fl::Index& index = *frame.index;
    if (base < 0 || static_cast<size_t>(base) >= index.baseOwner.size() || index.baseOwner[static_cast<size_t>(base)] < 0)
        return fl::Words();
    const int owner = index.baseOwner[static_cast<size_t>(base)];
    if (FactionName(index, owner).empty())
        return fl::Words();  // somebody's, but there is no saying whose
    fl::Words words = {{"Owned by "}, {FactionName(index, owner), Leads::Faction, owner}};
    std::string rest;
    fl::Attitude attitude;
    double standing = 0.0;
    if (BaseAttitude(frame, base, &attitude, &standing)) {
        rest = std::string(", ") + AttitudeWord(attitude) + " to you (" + rep::Points(standing) + ")";
    }
    // Some owners' names end in a full stop of their own ("Liberty Police, Inc.").
    const std::string before = words[1].text + rest;
    rest += fl::EndSentence(before).substr(before.size());
    if (!rest.empty())
        words.push_back({rest});
    return words;
}

std::string OwnerLine(const Frame& frame, int base)
{
    return fl::TextOf(OwnerWords(frame, base));
}

void BaseText(const Frame& frame, int base, const char* text)
{
    fl::Attitude attitude;
    double standing = 0.0;
    if (BaseAttitude(frame, base, &attitude, &standing) && attitude != fl::Attitude::Neutral)
        ImGui::TextColored(AttitudeColour(attitude), "%s", text);
    else
        ImGui::TextUnformatted(text);
}

namespace {

// A standing that is short of what is asked for: in as many figures as it takes to tell the two apart.
std::string ShortOf(double needed, double standing)
{
    const std::string text = rep::Points(standing);
    if (std::atof(text.c_str()) < std::atof(rep::Points(needed).c_str()))
        return text;
    char finer[32];
    _snprintf_s(finer, sizeof(finer), _TRUNCATE, "%.3f", std::floor(fl::Times(standing, 1000.0)) / 1000.0);
    return finer;
}

}  // namespace

std::string RefusalText(const Frame& frame, int base, const fl::MarketGood& line)
{
    std::string why;
    if (frame.pilot == nullptr)
        return why;
    const fl::Refusal refusal = fl::CannotBuy(*frame.index, *frame.pilot, base, line);
    char text[160];
    if (refusal.level) {
        _snprintf_s(text, sizeof(text), _TRUNCATE, "Needs level %d; you are level %d.", line.minLevel, frame.pilot->rank);
        why = text;
    }
    if (refusal.standing) {
        double standing = 0.0;
        fl::StandingAt(*frame.index, *frame.pilot, base, &standing);
        const int owner = frame.index->baseOwner[static_cast<size_t>(base)];
        why += (why.empty() ? "Needs standing " : " Needs standing ") + rep::Points(line.minRep) + " with " + fl::FactionInWords(*frame.index, owner) + "; yours is " +
               ShortOf(line.minRep, standing) + ".";
    }
    return why;
}

std::string NothingYet(const Frame& frame, const char* goesOn)
{
    if (frame.known == nullptr || std::find_if(frame.known->bases.begin(), frame.known->bases.end(), [](char landed) { return landed != 0; }) != frame.known->bases.end())
        return std::string();
    const std::string then = *goesOn != '\0' ? std::string(" ") + goesOn : std::string();
    if (frame.visited != nullptr)
        return "You have not landed anywhere yet." + then;
    const std::string everything = " to see everything, with the prices of your own game's files.";
    return frame.multiplayer ? std::string(kServerKeepsPilot) + " Set show = all in EXE\\TradeView.ini and start the game again" + everything
                             : kNoSave + then + " In multiplayer the server keeps your pilot and no save comes: set show = all in EXE\\TradeView.ini then, and start the game again," + everything;
}

void DimText(const std::string& text)
{
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("%s", text.c_str());
    ImGui::PopTextWrapPos();
}

std::string ClosedLine(const Frame& frame, int base)
{
    if (frame.pilot == nullptr || !frame.pilot->Closed(base))
        return std::string();
    return frame.pilot->base == base ? "It is closed by the story for now: once you have left, you cannot dock again."
                                     : "It is closed by the story for now: you cannot dock there.";
}

const std::string& SystemOfBase(const fl::Index& index, int base)
{
    return index.systemNames[static_cast<size_t>(index.universe.bases[static_cast<size_t>(base)].system)];
}

std::string BaseAndSystem(const fl::Index& index, int base)
{
    return index.baseNames[static_cast<size_t>(base)] + " (" + SystemOfBase(index, base) + ")";
}

// --- where a pilot can get to ------------------------------------------------------------------------

bool OnTheGamesMap(const Frame& frame, int system)
{
    constexpr int kNeverShown = 128;  // in a system's `visit` in universe.ini
    if (system < 0 || static_cast<size_t>(system) >= frame.index->universe.systems.size())
        return false;
    return (frame.index->universe.systems[static_cast<size_t>(system)].visit & kNeverShown) == 0 || (frame.pilot != nullptr && frame.pilot->system == system) ||
           (frame.visited != nullptr && frame.visited->System(system));
}

bool CanBeLandedOn(const Frame& frame, int base)
{
    if (base < 0 || static_cast<size_t>(base) >= frame.index->universe.bases.size())
        return false;
    const int system = frame.index->universe.bases[static_cast<size_t>(base)].system;
    return (fl::CanLand(*frame.index, frame.pilot, base) && OnTheGamesMap(frame, system)) || (frame.visited != nullptr && frame.visited->Base(base));
}

bool NoWayIn(const Frame& frame, int base)
{
    return (frame.pilot == nullptr || frame.pilot->base != base) && !fl::CanLand(*frame.index, frame.pilot, base);
}

// --- names that lead to a page -----------------------------------------------------------------------

namespace {

// Per good: whether Items has a page for it. Worked out once for each save game that has been read.
bool GoodHasPage(const Frame& frame, int good)
{
    static const fl::Index* index = nullptr;
    static int version = -1;
    static bool everything = false;
    static std::vector<char> listed;
    if (index != frame.index || version != frame.knownVersion || everything != (frame.known == nullptr)) {
        index = frame.index;
        version = frame.knownVersion;
        everything = frame.known == nullptr;
        listed.assign(index->goods.goods.size(), 0);
        for (const int one : fl::SearchGoods(*index, "", frame.known))
            listed[static_cast<size_t>(one)] = 1;
    }
    return static_cast<size_t>(good) < listed.size() && listed[static_cast<size_t>(good)] != 0;
}

int PageOf(Leads leads) { return leads == Leads::Good ? kTabItems : leads == Leads::Faction ? kTabReputation : kTabStations; }

}  // namespace

bool LeadsSomewhere(const Frame& frame, Leads leads, int index)
{
    if (index < 0 || Locked(frame, PageOf(leads)))
        return false;
    const size_t at = static_cast<size_t>(index);
    switch (leads) {
    case Leads::Base: return at < frame.index->universe.bases.size() && (frame.known == nullptr || frame.known->Base(index));
    case Leads::System: return at < frame.index->universe.systems.size() && (frame.known == nullptr || frame.known->System(index));
    case Leads::Good: return GoodHasPage(frame, index);
    case Leads::Faction: return frame.pilot != nullptr && at < frame.index->factionNames.size() && !frame.index->factionNames[at].empty();
    default: return false;
    }
}

void LeadTo(const Frame& frame, Leads leads, int index)
{
    Shared& shared = *frame.shared;
    if (leads == Leads::Nowhere)
        return;
    (leads == Leads::Base ? shared.showBase : leads == Leads::System ? shared.showSystem : leads == Leads::Good ? shared.showGood : shared.showFaction) = index;
    shared.showTab = PageOf(leads);
}

void NameLine(ImVec2 at, float width, const ImVec4& colour, bool pointed)
{
    const float thick = std::max(1.0f, std::floor(ImGui::GetFontSize() / 16.0f)), y = std::floor(at.y + ImGui::GetTextLineHeight()) - thick;
    ImVec4 ink = colour;
    ink.w *= pointed ? 1.0f : 0.35f;
    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + width, y + thick), ImGui::GetColorU32(ink));
}

void NameLineIn(ImVec2 at, const std::string& lines, const std::string& name, const ImVec4& colour, bool pointed)
{
    if (name.empty())
        return;
    std::string flat = lines;
    std::replace(flat.begin(), flat.end(), '\n', ' ');
    size_t from = flat.find(name);
    if (from == std::string::npos)
        return;
    // The name can go over two lines: a piece of line under each part of it.
    for (const size_t end = from + name.size(); from < end;) {
        const size_t begin = from == 0 ? 0 : lines.rfind('\n', from - 1) == std::string::npos ? 0 : lines.rfind('\n', from - 1) + 1;
        const size_t stop = std::min(end, std::min(lines.find('\n', from), lines.size()));
        const float above = static_cast<float>(std::count(lines.begin(), lines.begin() + static_cast<std::ptrdiff_t>(begin), '\n')) * ImGui::GetTextLineHeight();
        const char* const text = lines.c_str();
        NameLine(ImVec2(at.x + ImGui::CalcTextSize(text + begin, text + from).x, at.y + above), ImGui::CalcTextSize(text + from, text + stop).x, colour, pointed);
        from = stop + 1;
    }
}

namespace {

// Letters that can be pressed, where the next text would go. Dear ImGui has such a thing (TextLink), with a look of its own.
bool PressableText(const char* text, const ImVec4& colour, bool* pointed)
{
    ImGuiWindow* const window = ImGui::GetCurrentWindow();
    *pointed = false;
    if (window->SkipItems)
        return false;
    const ImGuiID id = window->GetID(text);
    const ImVec2 at(window->DC.CursorPos.x, window->DC.CursorPos.y + window->DC.CurrLineTextBaseOffset), size = ImGui::CalcTextSize(text);
    const ImRect box(at.x, at.y, at.x + size.x, at.y + size.y);
    ImGui::ItemSize(size, 0.0f);
    if (!ImGui::ItemAdd(box, id))
        return false;
    bool held = false;
    const bool pressed = ImGui::ButtonBehavior(box, id, pointed, &held);
    if (*pointed)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::GetWindowDrawList()->AddText(at, ImGui::GetColorU32(colour), text);
    NameLine(at, size.x, colour, *pointed);
    return pressed;
}

}  // namespace

bool NameLink(const Frame& frame, Leads leads, int index, const char* text, const ImVec4& colour)
{
    if (text[0] == '\0' || !LeadsSomewhere(frame, leads, index)) {
        ImGui::PushStyleColor(ImGuiCol_Text, colour);
        ImGui::TextUnformatted(text);
        ImGui::PopStyleColor();
        return false;
    }
    ImGui::PushID(static_cast<int>(leads));
    ImGui::PushID(index);
    bool pointed = false;
    const bool pressed = PressableText(text, colour, &pointed);
    ImGui::PopID();
    ImGui::PopID();
    if (pressed)
        LeadTo(frame, leads, index);
    return pressed;
}

bool PressableWords(const char* text, const ImVec4& colour)
{
    bool pointed = false;
    return PressableText(text, colour, &pointed);
}

fl::Words ListedNames(const fl::Words& names, size_t most)
{
    const size_t shown = std::min(names.size(), most);
    fl::Words words;
    for (size_t i = 0; i < shown; ++i) {
        if (i > 0)
            words.push_back({i + 1 == names.size() ? " and " : ", "});
        words.push_back(names[i]);
    }
    if (shown < names.size())
        words.push_back({" and " + fl::FormatNumber(static_cast<double>(names.size() - shown)) + " more"});
    return words;
}

void TextWithNames(const Frame& frame, const fl::Words& words, const ImVec4& colour, const char* logAs)
{
    const float left = ImGui::GetCursorScreenPos().x, right = left + ImGui::GetContentRegionAvail().x, space = ImGui::CalcTextSize(" ").x;
    float end = left;     // how far the line reaches by now
    bool first = true;    // nothing is on it yet
    int part = 0;
    ImGui::PushStyleColor(ImGuiCol_Text, colour);
    const auto put = [&](const std::string& run, const fl::Piece& piece, float before) {
        if (run.empty())
            return;
        if (!first)
            ImGui::SameLine(0.0f, before);
        ImGui::PushID(part++);
        if (LeadsSomewhere(frame, piece.leads, piece.index)) {
            NameLink(frame, piece.leads, piece.index, run.c_str(), colour);
            if (logAs != nullptr && ImGui::IsItemVisible())
                LogCentre((std::string(logAs) + " '" + piece.text + "'").c_str());
        } else {
            ImGui::TextUnformatted(run.c_str(), run.c_str() + run.size());
        }
        ImGui::PopID();
        first = false;
    };
    float gap = 0.0f;  // before the next run
    for (size_t p = 0; p < words.size(); ++p) {
        const std::string& text = words[p].text;
        std::string run;          // of this piece, for the line that is being filled
        float runWidth = 0.0f, runGap = gap;
        for (size_t at = 0; at < text.size();) {
            if (text[at] == ' ') {
                ++at;
                if (run.empty())
                    runGap = space;
                else
                    run += ' ';
                continue;
            }
            const size_t stop = std::min(text.find(' ', at), text.size());
            // What follows without a space, the comma after a name, has to stay with it.
            float glued = 0.0f;
            if (stop == text.size() && p + 1 < words.size() && words[p + 1].text[0] != ' ')
                glued = ImGui::CalcTextSize(words[p + 1].text.substr(0, words[p + 1].text.find(' ')).c_str()).x;
            const std::string longer = run + text.substr(at, stop - at);
            const float width = ImGui::CalcTextSize(longer.c_str()).x;
            if (!(first && run.empty()) && end + (first ? 0.0f : runGap) + width + glued > right && (runGap > 0.0f || !run.empty())) {
                while (!run.empty() && run.back() == ' ')
                    run.pop_back();
                put(run, words[p], runGap);
                run.clear();
                first = true;
                end = left;
                runGap = 0.0f;
                continue;  // the same word again, at the start of a line
            }
            run = longer;
            runWidth = width;
            at = stop;
        }
        gap = 0.0f;
        while (!run.empty() && run.back() == ' ') {
            run.pop_back();
            gap = space;
        }
        if (run.empty()) {
            gap = std::max(gap, runGap);
            continue;
        }
        const float before = first ? 0.0f : runGap;
        put(run, words[p], runGap);
        end += before + runWidth;
    }
    ImGui::PopStyleColor();
}

// --- headings -----------------------------------------------------------------------------------------

void HeadingText(const char* text)
{
    ImGui::PushFont(style::HeadingFont());
    ImGui::PushStyleColor(ImGuiCol_Text, style::Bright);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void SectionText(const char* text)
{
    ImGui::PushFont(style::HeadingFont());
    ImGui::PushStyleColor(ImGuiCol_Text, style::Bright);
    ImGui::SeparatorText(text);
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

void HeadersRow()
{
    ImGui::PushFont(style::HeadingFont());
    ImGui::PushStyleColor(ImGuiCol_Text, style::Bright);
    ImGui::TableHeadersRow();
    ImGui::PopStyleColor();
    ImGui::PopFont();
}

bool FilterBox(const Frame& frame, const char* id, char* text, size_t size)
{
    ImGui::PushID(id);
    ImGuiStorage& kept = *ImGui::GetStateStorage();
    const ImGuiID cleared = ImGui::GetID("cleared"), crossed = ImGui::GetID("crossed");
    if (kept.GetBool(cleared)) {
        kept.SetBool(cleared, false);
        ImGui::SetKeyboardFocusHere();  // the press on the cross took the keyboard from the box
    }
    const bool cross = text[0] != '\0';
    const float side = ImGui::GetFrameHeight(), gap = ImGui::GetStyle().ItemInnerSpacing.x;
    ImGui::SetNextItemWidth(cross ? -(side + gap) : -1.0f);
    bool changed = ImGui::InputTextWithHint("##text", "Filter by name", text, size);
    const ImGuiLastItemData box = ImGui::GetCurrentContext()->LastItemData;  // what the page asks next is about the box
    if (cross) {
        ImGui::SameLine(0.0f, gap);
        if (ImGui::Button("##clear", ImVec2(side, side))) {
            text[0] = '\0';
            changed = true;
            kept.SetBool(cleared, true);
        }
        ImGui::SetItemTooltip("Empty the box");
        const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax(), middle((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
        const float arm = side * 0.18f, thick = 1.4f * frame.scale;
        const ImU32 ink = ImGui::GetColorU32(ImGui::IsItemHovered() ? style::Bright : style::Text);
        ImGui::GetWindowDrawList()->AddLine(ImVec2(middle.x - arm, middle.y - arm), ImVec2(middle.x + arm, middle.y + arm), ink, thick);
        ImGui::GetWindowDrawList()->AddLine(ImVec2(middle.x - arm, middle.y + arm), ImVec2(middle.x + arm, middle.y - arm), ink, thick);
        if (frame.diagnostics && !kept.GetBool(crossed))
            LogCentre("ui: cross that empties the box");
    }
    kept.SetBool(crossed, cross);
    ImGui::GetCurrentContext()->LastItemData = box;
    ImGui::PopID();
    return changed;
}

bool ListSelectable(const char* label, bool selected)
{
    if (selected)
        ImGui::PushStyleColor(ImGuiCol_Text, style::Accent);
    const bool clicked = ImGui::Selectable(label, selected);
    if (selected)
        ImGui::PopStyleColor();
    return clicked;
}

void TextRight(const char* text)
{
    const float width = ImGui::CalcTextSize(text).x;
    const float room = ImGui::GetContentRegionAvail().x;
    if (room > width)
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + room - width);
    ImGui::TextUnformatted(text);
}

void FigureRight(const char* text)
{
    ImGui::PushFont(style::FigureFont());
    TextRight(text);
    ImGui::PopFont();
}

void NumberCell(double value)
{
    FigureRight(fl::FormatNumber(value).c_str());
}

void LevelCell(int level)
{
    char text[16] = "-";
    if (level > 0)
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%d", level);
    FigureRight(text);
}

void StandingCell(double standing)
{
    char text[16] = "-";
    if (standing > -1.0)
        _snprintf_s(text, sizeof(text), _TRUNCATE, "%.2f", standing);
    FigureRight(text);
}

// --- prices that have moved ------------------------------------------------------------------------------------

std::string Usually(const Frame& frame, int base, int good)
{
    const bool moved = frame.asked != nullptr && frame.asked->Find(base, good) != nullptr;
    return moved ? "usually " + fl::FormatNumber(frame.index->PriceAt(base, good)) : std::string();
}

std::string UsuallyLine(const Frame& frame, int base, int good)
{
    const std::string usually = Usually(frame, base, good);
    return usually.empty() ? usually : "Its price here is " + usually + ".";
}

namespace {
float ArrowSize() { return std::floor(ImGui::GetFontSize() * 0.4f); }
}  // namespace

float PriceWidth(double largest, bool moved)
{
    return FigureWidth(largest) + (moved ? ArrowSize() * 2.0f : 0.0f);
}

void PriceCell(const Frame& frame, int base, int good, double price)
{
    NumberCell(price);
    const fl::AskedPrices::One* const one = frame.asked != nullptr ? frame.asked->Find(base, good) : nullptr;
    if (one == nullptr)
        return;
    const float size = ArrowSize(), up = one->price > frame.index->PriceAt(base, good) ? 1.0f : -1.0f;
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const ImVec2 middle(a.x - size * 1.3f, (a.y + b.y) * 0.5f);
    const float side = size * 0.5f, tall = size * 0.45f * up;
    ImVec2 ends[2] = {ImVec2(middle.x + side, middle.y + tall), ImVec2(middle.x - side, middle.y + tall)};
    if (up < 0.0f)
        std::swap(ends[0], ends[1]);  // Dear ImGui smooths the edges of what goes round clockwise
    ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(middle.x, middle.y - tall), ends[0], ends[1], ImGui::GetColorU32(style::Dim));
}

void PricesHaveMoved(const Frame& frame, bool beside, bool log)
{
    static const char* const kSaid = "Some prices have moved:";
    static const char* const kLink = "see Market";
    const auto fits = [](float width) {
        const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        return ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= right;
    };
    const float link = ImGui::CalcTextSize(kLink).x;
    if (beside && fits(ImGui::CalcTextSize(kSaid).x + ImGui::GetStyle().ItemSpacing.x + link))
        ImGui::SameLine();
    ImGui::TextDisabled("%s", kSaid);
    if (fits(link))
        ImGui::SameLine();
    bool pointed = false;
    // As a button does, it goes to the page also while that is off: there it says what is missing.
    if (PressableText(kLink, style::Dim, &pointed))
        frame.shared->showTab = kTabMarket;
    if (pointed && ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
        ImGui::SetTooltip("%s", LeadTip(frame, kTabMarket, "What the traders ask now is not what they usually ask. See what has moved it.").c_str());
    if (log)
        LogCentre("ui: 'see Market' link");
}

// --- charts with a dot for every save ------------------------------------------------------------------------

std::vector<size_t> DotsToDraw(const std::vector<fl::DrawPoint>& points, float size)
{
    std::vector<size_t> drawn;
    std::unordered_set<uint64_t> taken;
    const auto cell = [size](float at) { return static_cast<uint32_t>(static_cast<int32_t>(std::floor(at / size))); };
    for (size_t i = 0; i < points.size(); ++i)
        if (taken.insert(static_cast<uint64_t>(cell(points[i].x)) << 32 | cell(points[i].y)).second || i + 1 == points.size())
            drawn.push_back(i);
    return drawn;
}

// --- tables that do not cut names -------------------------------------------------------------------------

float FigureWidth(double largest)
{
    ImGui::PushFont(style::FigureFont());
    // A smaller number can be a little wider than the largest one: as wide as that would be in the widest digit.
    char widest = '0';
    const auto wide = [](char digit) { return ImGui::CalcTextSize(&digit, &digit + 1).x; };
    for (char digit = '1'; digit <= '9'; ++digit)
        if (wide(digit) > wide(widest))
            widest = digit;
    std::string text = fl::FormatNumber(largest);
    for (char& letter : text)
        if (letter >= '0' && letter <= '9')
            letter = widest;
    const float width = ImGui::CalcTextSize(text.c_str()).x;
    ImGui::PopFont();
    return width;
}

namespace {

// Its name in the header or the widest thing in its rows, whichever is wider.
float NeedsWidth(ImGuiTableFlags flags, const TableColumn& column)
{
    ImGui::PushFont(style::HeadingFont());
    // Dear ImGui keeps room for the arrow beside the name of every column that can be sorted by.
    const bool sorts = (flags & ImGuiTableFlags_Sortable) != 0 && (column.flags & ImGuiTableColumnFlags_NoSort) == 0;
    const float arrow = sorts ? std::floor(ImGui::GetFontSize() * 0.65f + ImGui::GetStyle().FramePadding.x) : 0.0f;
    const float header = ImGui::CalcTextSize(column.name).x + arrow;
    ImGui::PopFont();
    return std::ceil(std::max(header, column.content));
}

}  // namespace

float LeastWidth(const std::vector<TableColumn>& columns)
{
    // As FitTable shares it out: a pixel more than each needs, its padding, and the lines around and between them.
    float least = 4.0f;
    ImGui::PushFont(style::HeadingFont());
    std::vector<float> headers;
    for (const TableColumn& column : columns)
        headers.push_back(ImGui::CalcTextSize(column.name).x);
    ImGui::PopFont();
    for (size_t i = 0; i < columns.size(); ++i)
        least += std::ceil(std::max(headers[i], columns[i].content)) + 1.0f + ImGui::GetStyle().CellPadding.x * 2.0f + 2.0f;
    return least;
}

float WidestWord(const std::string& text)
{
    float widest = 0.0f;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find_first_of(" \n", at), text.size());
        widest = std::max(widest, ImGui::CalcTextSize(text.c_str() + at, text.c_str() + end).x);
        at = end + 1;
    }
    return widest;
}

Sideways::Sideways(const char* id, float least)
{
    if (least <= ImGui::GetContentRegionAvail().x)
        return;
    m_width = std::ceil(least);
    ImGui::BeginChild(id, ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysHorizontalScrollbar);
}

Sideways::~Sideways()
{
    if (m_width > 0.0f)
        ImGui::EndChild();
}

ColumnFit FitTable(const std::vector<TableColumn>& columns, int mostGoes)
{
    const ImGuiTable& table = *ImGui::GetCurrentTable();
    std::vector<FitColumn> all;
    for (size_t i = 0; i < columns.size(); ++i) {
        const TableColumn& column = columns[i];
        // Dear ImGui forgets the order of a column that is not there.
        const bool sorted = table.Columns[static_cast<int>(i)].SortOrder >= 0;
        // A pixel more than it needs, for widths are rounded down.
        all.push_back({column.usual, NeedsWidth(table.Flags, column) + 1.0f, (column.flags & ImGuiTableColumnFlags_WidthStretch) != 0, sorted ? 0 : column.goes});
    }
    // A table that scrolls has room for its scroll bar, whether that is there or not.
    const float between = table.CellSpacingX1 + table.CellSpacingX2, bar = (table.Flags & ImGuiTableFlags_ScrollY) != 0 ? ImGui::GetStyle().ScrollbarSize : 0.0f;
    const float width = (table.Flags & ImGuiTableFlags_ScrollX) != 0 ? table.InnerWidth + bar : table.OuterRect.GetWidth();
    const float room = width - bar - table.OuterPaddingX * 2.0f + between - 2.0f;
    return FitColumns(all, room, table.CellPaddingX * 2.0f + between, mostGoes);
}

void SetUpTable(const std::vector<TableColumn>& columns, const ColumnFit& fit, const char* log)
{
    static std::unordered_map<ImGuiID, ColumnFit> given;  // what each table was last set to
    ImGuiTable* const table = ImGui::GetCurrentTable();
    if ((table->Flags & ImGuiTableFlags_ScrollY) != 0)
        ImGui::TableSetupScrollFreeze(0, 1);
    for (size_t i = 0; i < columns.size(); ++i)
        ImGui::TableSetupColumn(columns[i].name, columns[i].flags | (fit.shown[i] ? 0 : ImGuiTableColumnFlags_Disabled), fit.widths[i], columns[i].id);
    ColumnFit& before = given[table->ID];
    if (!(fit == before)) {
        if (!fit.usual || !before.usual)
            for (size_t i = 0; i < columns.size(); ++i) {
                ImGuiTableColumn& column = table->Columns[static_cast<int>(i)];
                ((columns[i].flags & ImGuiTableColumnFlags_WidthStretch) != 0 ? column.StretchWeight : column.WidthRequest) = fit.widths[i];
            }
        before = fit;
    }
    HeadersRow();

    if (log == nullptr)
        return;
    int cut = 0, there = 0;
    std::string gone;
    for (size_t i = 0; i < columns.size(); ++i) {
        const ImGuiTableColumn& column = table->Columns[static_cast<int>(i)];
        if (!fit.shown[i]) {
            gone += std::string(gone.empty() ? "" : ", ") + columns[i].name;
            Log("ui: %s: column '%s' left out, needs %.0f", log, columns[i].name, NeedsWidth(table->Flags, columns[i]));
            continue;
        }
        const float has = column.WorkMaxX - column.WorkMinX, needs = NeedsWidth(table->Flags, columns[i]);
        ++there;
        cut += has < needs;
        Log("ui: %s: column '%s' from %.0f to %.0f: %.0f, and needs %.0f%s", log, columns[i].name, column.WorkMinX, column.WorkMaxX, has, needs, has < needs ? ": cut" : "");
    }
    Log("ui: %s: %d of %u columns in %.0f pixels, %d of them cut; left out: %s", log, there, static_cast<unsigned>(columns.size()), table->OuterRect.GetWidth(), cut,
        gone.empty() ? "none" : gone.c_str());
}

float WidthForAll(const std::vector<TableColumn>& columns, ImGuiTableFlags flags)
{
    // What FitTable finds in a table with the borders of kTableFlags: a pixel at each edge and after each column.
    const float padding = ImGui::GetStyle().CellPadding.x * 2.0f + 1.0f;
    float width = 3.0f;
    for (const TableColumn& column : columns)
        width += NeedsWidth(flags, column) + 1.0f + padding;
    return std::ceil(width);
}

namespace {

bool g_sideways = false;  // the table that is being drawn stands in a part of the page of its own

}  // namespace

bool BeginWholeTable(const char* id, const std::vector<TableColumn>& columns)
{
    const float width = WidthForAll(columns, kTableFlags);
    g_sideways = width > ImGui::GetContentRegionAvail().x;
    if (g_sideways)
        ImGui::BeginChild((std::string(id) + " sideways").c_str(), ImVec2(0.0f, 0.0f), ImGuiChildFlags_AutoResizeY, ImGuiWindowFlags_HorizontalScrollbar);
    if (ImGui::BeginTable(id, static_cast<int>(columns.size()), kTableFlags, ImVec2(g_sideways ? width : 0.0f, 0.0f)))
        return true;
    if (g_sideways)
        ImGui::EndChild();
    return false;
}

void EndWholeTable()
{
    ImGui::EndTable();
    if (g_sideways)
        ImGui::EndChild();
}

bool SystemCombo(const char* label, const fl::Index& index, int* system, const char* anyLabel, float width, const fl::Known* known)
{
    // Name order, worked out once for the index (there is only ever one).
    static const fl::Index* sortedFor = nullptr;
    static std::vector<int> sorted;
    if (sortedFor != &index) {
        sortedFor = &index;
        sorted.resize(index.universe.systems.size());
        for (size_t i = 0; i < sorted.size(); ++i)
            sorted[i] = static_cast<int>(i);
        std::sort(sorted.begin(), sorted.end(), [&index](int a, int b) {
            const std::string& x = index.systemNames[static_cast<size_t>(a)];
            const std::string& y = index.systemNames[static_cast<size_t>(b)];
            return x != y ? fl::LessNoCase(x, y) : a < b;
        });
    }

    bool changed = false;
    const char* shown = *system >= 0 ? index.systemNames[static_cast<size_t>(*system)].c_str() : anyLabel;
    ImGui::SetNextItemWidth(width);
    if (ImGui::BeginCombo(label, shown)) {
        if (ListSelectable(anyLabel, *system < 0) && *system >= 0) {
            *system = -1;
            changed = true;
        }
        for (const int candidate : sorted) {
            if (known != nullptr && !known->System(candidate))
                continue;
            ImGui::PushID(candidate);
            if (ListSelectable(index.systemNames[static_cast<size_t>(candidate)].c_str(), candidate == *system) && candidate != *system) {
                *system = candidate;
                changed = true;
            }
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }
    return changed;
}

namespace {

// How far a picture reaches above (and below) the line of text it sits beside.
float IconOverhang(const Frame& frame)
{
    return frame.iconSize > 0.0f ? std::max(0.0f, std::floor((frame.iconSize - ImGui::GetTextLineHeight()) * 0.5f)) : 0.0f;
}

}  // namespace

void PushTallRows(const Frame& frame)
{
    if (frame.iconSize <= 0.0f)
        return;
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(style.CellPadding.x, style.CellPadding.y + IconOverhang(frame)));
}

void PopTallRows(const Frame& frame)
{
    if (frame.iconSize > 0.0f)
        ImGui::PopStyleVar();
}

ImVec2 IconSpot(const Frame& frame)
{
    const ImVec2 cursor = ImGui::GetCursorScreenPos();
    if (frame.iconSize <= 0.0f)
        return cursor;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + frame.iconSize + std::floor(6.0f * frame.scale));
    return ImVec2(std::floor(cursor.x), std::floor(cursor.y - IconOverhang(frame)));
}

bool DrawIcon(const Frame& frame, int good, ImVec2 spot)
{
    icons::Picture picture;
    if (frame.iconSize <= 0.0f || !icons::Find(good, false, &picture))
        return false;
    ImGui::GetWindowDrawList()->AddImage(picture.texture, spot, ImVec2(spot.x + frame.iconSize, spot.y + frame.iconSize), picture.uv0, picture.uv1,
                                         ImGui::GetColorU32(IM_COL32_WHITE));  // its own colours, but fading in with the window
    return true;
}

void IconText(const Frame& frame, int good, const char* text)
{
    const ImVec2 spot = IconSpot(frame);
    DrawIcon(frame, good, spot);
    ImGui::TextUnformatted(text);
}

bool RowNameLink(const char* name, float height)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    // A selectable reaches half the item spacing above and below its text; made twice the cell
    // padding, that is exactly the row, however tall the row has been made.
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(style.ItemSpacing.x, style.CellPadding.y * 2.0f));
    const bool pressed = ImGui::Selectable(name, false, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap, ImVec2(0.0f, height));
    ImGui::PopStyleVar();
    NameLine(at, ImGui::CalcTextSize(name).x, ImGui::GetStyleColorVec4(ImGuiCol_Text), ImGui::IsItemHovered());
    return pressed;
}

bool IconSelectable(const Frame& frame, int good, const char* text, bool selected, bool greyed)
{
    if (frame.iconSize <= 0.0f) {
        if (greyed)
            ImGui::PushStyleColor(ImGuiCol_Text, style::Dim);
        const bool clicked = ListSelectable(text, selected);
        if (greyed)
            ImGui::PopStyleColor();
        return clicked;
    }
    const ImVec2 corner = ImGui::GetCursorScreenPos();
    const ImVec2 spot(std::floor(corner.x), std::floor(corner.y));
    const bool clicked = ImGui::Selectable("##row", selected, 0, ImVec2(0.0f, frame.iconSize));
    DrawIcon(frame, good, spot);
    ImGui::GetWindowDrawList()->AddText(ImVec2(spot.x + frame.iconSize + std::floor(6.0f * frame.scale), spot.y + IconOverhang(frame)),
                                        ImGui::GetColorU32(selected ? style::Accent : greyed ? style::Dim : style::Text), text);
    return clicked;
}

void TakeOffTheMap(Shared* shared)
{
    shared->routeGood = shared->routeFrom = shared->routeTo = shared->routeFromHere = -1;
    shared->routeWay.clear();
    shared->routeJumps.clear();
    shared->routeNote.clear();
    shared->routeByGates = false;
    shared->routeOwner = Shared::kNobody;
}

namespace {

bool HasWaypointsOf(const Shared& shared, int page)
{
    return shared.waypoints.ours && (page == kTabMap || page == shared.waypointsOf);
}

void AskFor(Shared* shared, live::GameWaypoints::Wish wish, int page)
{
    shared->waypoints.wish = wish;
    if (shared->waypointsAskedOn != page)
        shared->note = WaypointsNote();  // it was the other page's
    shared->waypointsAskedOn = page;
}

Drawn OnTheMapNow(const Shared& shared) { return {shared.routeGood, shared.routeFrom, shared.routeTo, shared.routeWay, shared.routeJumps}; }

// Whether the map still draws what it did. The way of a load that is aboard begins where the pilot is, and so it gets shorter
// with every save on it: that is still the same one.
bool StillThat(const Drawn& then, const Drawn& now)
{
    const bool shorter = then.from < 0 && now.from < 0 && then.good == now.good && then.to == now.to && !now.way.empty() && now.way.size() <= then.way.size() &&
                         std::equal(now.way.rbegin(), now.way.rend(), then.way.rbegin());
    return then == now || (then.good >= 0 && shorter);
}

}  // namespace

const char* WaypointsGoToo(const Shared& shared, int page)
{
    return HasWaypointsOf(shared, page) ? "\nThe waypoints set in the game from the Map are taken out as well, with any you have added since." : "";
}

void TakeWaypointsOut(Shared* shared, int page)
{
    if (HasWaypointsOf(*shared, page))
        AskFor(shared, live::GameWaypoints::Wish::Empty, page);
}

void PutWaypointsIn(Shared* shared, const fl::WaypointList& list, const std::string& first)
{
    AskFor(shared, live::GameWaypoints::Wish::Set, kTabMap);
    shared->waypoints.list = list;
    shared->waypointsOf = shared->routeOwner;
    shared->waypointsFirst = first;
}

const char* GameSaysNo(const Frame& frame)
{
    using To = live::WaypointsState;
    To state = frame.shared->waypoints.state;
    if (state == To::Nobody && frame.multiplayer)
        state = To::OtherPlayers;  // the pilot is looked for in server.dll, which need not be there on a server
    switch (state) {
    case To::Ready: return nullptr;
    case To::NotAsked: return "The game has not been asked yet.";  // for one frame
    case To::NotOffered: return "This version of the game does not offer it.";
    case To::Off: return "It went wrong, and is off until the game is started again. The log says what happened.";
    case To::OtherPlayers: return "Only in a single-player game.";
    case To::Nobody: return "No pilot is in the game.";
    case To::Mission: return "Not during a mission: the game's navigation shows its objectives.";
    }
    return "";
}

bool FollowWaypointsNote(const Frame& frame, int page, WaypointsNote* note)
{
    using Answer = live::GameWaypoints::Answer;
    Shared& shared = *frame.shared;
    live::GameWaypoints& game = shared.waypoints;
    const Answer answer = std::exchange(game.answer, Answer::None);
    if (answer != Answer::None) {
        const char* const no = GameSaysNo(frame);
        shared.noteFor = OnTheMapNow(shared);
        shared.noteOfSet = answer == Answer::Set;
        shared.note.warns = answer == Answer::NotSet || answer == Answer::NotEmptied;
        shared.note.text = answer == Answer::Set       ? std::to_string(game.count) + (game.count == 1 ? " waypoint set" : " waypoints set")
                           : answer == Answer::Emptied ? "The game's waypoints were taken out as well."
                           : answer == Answer::NotSet  ? std::string("No waypoints were set. ") + (no != nullptr ? no : "")
                                                       : "The game's waypoints could not be taken out. Its Nav Map can do it.";
        if (shared.noteOfSet && !shared.waypointsFirst.empty())
            shared.note.text += ". They begin where you are and lead to " + shared.waypointsFirst + " first.";
        if (frame.diagnostics)
            Log("ui: %s: the waypoints' note: %s", shared.waypointsAskedOn == kTabRoutes ? "routes" : shared.waypointsAskedOn == kTabBlackMarket ? "black market" : "map", shared.note.text.c_str());
    } else if (!shared.note.text.empty()) {
        const bool left = page == shared.waypointsAskedOn && frame.tabFrames == 1;  // and come back to
        if (!StillThat(shared.noteFor, OnTheMapNow(shared)) || (shared.noteOfSet ? !game.ours : left))
            shared.note = WaypointsNote();
    }
    const WaypointsNote now = page == shared.waypointsAskedOn ? shared.note : WaypointsNote();
    const bool news = note->text != now.text;
    *note = now;
    return news;
}

void NoteText(const WaypointsNote& note)
{
    ImGui::PushStyleColor(ImGuiCol_Text, note.warns ? style::Warning : style::Text);
    const bool cut = CutText(note.text.c_str());
    ImGui::PopStyleColor();
    if (cut)
        ImGui::SetItemTooltip("%s", note.text.c_str());
}

bool CutText(const char* text)
{
    const ImVec2 at = ImGui::GetCursorScreenPos(), size = ImGui::CalcTextSize(text);
    const float room = std::max(1.0f, ImGui::GetContentRegionAvail().x);
    if (size.x <= room) {
        ImGui::TextUnformatted(text);
        return false;
    }
    ImGui::Dummy(ImVec2(room, size.y));
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), at, ImVec2(at.x + room, at.y + size.y), at.x + room, at.x + room, text, nullptr, &size);
    return true;
}

bool InSight(float top, float bottom)
{
    const ImDrawList* const canvas = ImGui::GetWindowDrawList();
    return top >= canvas->GetClipRectMin().y && bottom <= canvas->GetClipRectMax().y;
}

void LogCentre(const char* what)
{
    const ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const float middle = (a.y + b.y) * 0.5f;
    if (InSight(middle, middle + 1.0f))  // the log has whole pixels: the one it names is in sight too
        Log("%s centre at %.0f, %.0f", what, (a.x + b.x) * 0.5f, middle);
}

}  // namespace tv::ui
