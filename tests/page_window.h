// The window's pages as the tests draw them: the pages themselves (src/plugin/ui/*_tab.cpp), through Dear ImGui
// as in the window, without a graphics device. What they say is taken from the lines they write to the log, from
// Dear ImGui's own record of the text it has drawn and, for what is drawn by hand, from the corners of its letters:
// where they are and in what colour.
//
// What the pages use of the rest of the plugin is stood in for in test_pages.cpp and plugin_stand_ins.cpp.
#pragma once

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/exposure.h"
#include "imgui.h"
#include "imgui_internal.h"  // the record of the text drawn; a table's columns, to see whether anything is cut
#include "plugin/render/style.h"
#include "plugin/ui/black_market_model.h"
#include "plugin/ui/ui.h"
#include "plugin_stand_ins.h"
#include "testing.h"

namespace pages {

namespace ui = tv::ui;
namespace sm = tv::ui::smuggling;

inline const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        CHECK(fl::BuildIndex(MiniExe(), &index, &error));
        built = true;
    }
    return index;
}

inline const fl::PatrolMap& MiniPatrols()
{
    static fl::PatrolMap map;
    static bool loaded = false;
    if (!loaded)
        fl::LoadPatrols(Mini(), &map);
    loaded = true;
    return map;
}

inline fl::SystemPatrols& In(fl::PatrolMap& map, const char* system) { return map.systems[static_cast<size_t>(Mini().universe.FindSystem(system))]; }

// The mini install with nobody in Alpha who looks into holds. Its law flies at the gate to Beta.
inline fl::PatrolMap QuietAlpha()
{
    fl::PatrolMap map = MiniPatrols();
    for (fl::PatrolStretch& stretch : In(map, "Aa01").stretches)
        stretch.flownBy.clear();
    return map;
}

// The same as it is where that system's file could not be read.
inline fl::PatrolMap Unread(fl::PatrolMap map, const char* system)
{
    In(map, system).known = false;
    return map;
}

inline bool Has(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

// The same text with single spaces for whatever stands between its words: a paragraph is broken into lines, and
// Dear ImGui's record has a space of its own between two items on a line.
inline std::string Flat(const std::string& text)
{
    std::string flat;
    for (const char c : text)
        if (const bool space = c == ' ' || c == '\n' || c == '\r'; !space || (!flat.empty() && flat.back() != ' '))
            flat += space ? ' ' : c;
    return flat;
}

// The rest of the newest line of the log that begins like that; "(no such line)" if none does.
inline std::string Said(const std::string& beginning)
{
    const std::vector<std::string>& lines = stand_ins::Logged();
    for (size_t i = lines.size(); i-- > 0;)
        if (lines[i].compare(0, beginning.size(), beginning) == 0)
            return lines[i].substr(beginning.size());
    return "(no such line)";
}

// The colours of what was drawn last in that part of the window, from left to right, by the names they have in
// render/style.h: "good dim warning". Each stands there once for as far as it goes; grounds and lines in other
// colours are not in it. Letters that did not get into the window have no corners, so they are not in it either.
inline std::string ColoursIn(float left, float top, float right, float bottom, int* corners = nullptr)
{
    const struct { const char* name; ImVec4 colour; } known[] = {{"text", tv::style::Text},   {"dim", tv::style::Dim}, {"bright", tv::style::Bright},
                                                                 {"accent", tv::style::Accent}, {"good", tv::style::Good}, {"bad", tv::style::Bad},
                                                                 {"warning", tv::style::Warning}};
    std::vector<std::pair<float, const char*>> found;
    const ImDrawData& drawn = *ImGui::GetDrawData();
    for (const ImDrawList* const list : drawn.CmdLists)
        for (const ImDrawVert& corner : list->VtxBuffer)
            for (const auto& one : known)
                if (corner.pos.x >= left && corner.pos.x <= right && corner.pos.y >= top && corner.pos.y <= bottom && corner.col == ImGui::ColorConvertFloat4ToU32(one.colour))
                    found.push_back({corner.pos.x, one.name});
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::string names, last;
    for (const auto& one : found)
        if (last != one.second)
            names += (names.empty() ? "" : " ") + (last = one.second);
    if (corners != nullptr)
        *corners = static_cast<int>(found.size());
    return names;
}

// A window with one page in it, for as long as it lives.
class Window {
public:
    Window(void (*page)(const ui::Frame&), float width, float height) : m_page(page)
    {
        static int versions = 1000;  // the pages keep their state: whatever they are shown next has to count as new, also where the last test has counted on by itself
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasVtxOffset;  // as the one for Direct3D 8 has: no limit of 65,536 corners
        io.DisplaySize = ImVec2(width, height);
        io.DeltaTime = 1.0f / 60.0f;
        io.Fonts->AddFontDefault();
        unsigned char* texture = nullptr;
        int textureWidth = 0, textureHeight = 0;
        io.Fonts->GetTexDataAsAlpha8(&texture, &textureWidth, &textureHeight);
        io.Fonts->SetTexID(1);
        frame.index = &Mini();
        frame.knownVersion = versions += 100;
        frame.storyReached = -1;
        frame.shared = &m_shared;
        frame.scale = 1.0f;
        frame.diagnostics = true;
        stand_ins::Logged().clear();
    }
    ~Window() { ImGui::DestroyContext(); }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // The text on the page in the last of these frames, in the order it is drawn. What is folded away is not in it.
    std::string Draw(int frames = 8)
    {
        std::string text;
        for (int i = 0; i < frames; ++i) {
            ++frame.tabFrames;
            ImGui::NewFrame();
            ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
            ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
            ImGui::Begin("window", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::LogToBuffer(0);  // 0: or Dear ImGui unfolds everything for its record, and nothing is folded away in it
            m_page(frame);
            text = ImGui::GetCurrentContext()->LogBuffer.c_str();
            ImGui::LogFinish();
            ImGui::End();
            ImGui::Render();
        }
        return text;
    }

    // Where the page has told the log that something is. False if it has not.
    static bool PlaceOf(const std::string& what, float* x, float* y) { return std::sscanf(Said(what + " centre at ").c_str(), "%f, %f", x, y) == 2; }
    // Puts the pointer on it.
    bool PointAt(const std::string& what)
    {
        float x = 0.0f, y = 0.0f;
        const bool there = PlaceOf(what, &x, &y);
        if (there)
            ImGui::GetIO().AddMousePosEvent(x, y);
        return there;
    }
    bool Click(const std::string& what)
    {
        float x = 0.0f, y = 0.0f;
        if (!PlaceOf(what, &x, &y))
            return false;
        ClickAt(x, y);
        return true;
    }
    void ClickAt(float x, float y)
    {
        ImGui::GetIO().AddMousePosEvent(x, y);
        Draw(2);
        ImGui::GetIO().AddMouseButtonEvent(0, true);
        Draw(2);
        ImGui::GetIO().AddMouseButtonEvent(0, false);
        Draw(8);
    }

    ui::Frame frame{};

private:
    void (*m_page)(const ui::Frame&);
    ui::Shared m_shared;
};

struct Player {
    fl::Situation pilot;
    fl::Known known;
};
inline Player Now(const char* save)
{
    Player player;
    fl::Pilot raw;
    std::string error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &raw, &error));
    player.pilot = fl::MakeSituation(Mini(), raw);
    player.known = KnownFrom(Mini().universe, save);
    return player;
}

// The table on the page with a column of that name; null if there is none.
inline ImGuiTable* TableWith(const char* column)
{
    ImGuiTable* found = nullptr;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    for (int i = 0; i < g.Tables.GetMapSize(); ++i) {
        ImGuiTable* const table = g.Tables.TryGetMapData(i);
        for (int c = 0; table != nullptr && table->LastFrameActive == g.FrameCount && c < table->ColumnsCount; ++c)
            if (std::string(ImGui::TableGetColumnName(table, c)) == column)
                found = table;
    }
    return found;
}

// A table's columns that hold something wider than they are, by their names.
inline std::string Cut(const char* column)
{
    const ImGuiTable* const table = TableWith(column);
    if (table == nullptr)
        return "(no such table)";
    std::string cut;
    for (int c = 0; c < table->ColumnsCount; ++c)
        if (table->Columns[c].IsEnabled && table->Columns[c].ContentMaxXUnfrozen > table->Columns[c].WorkMaxX + 0.5f)
            cut += (cut.empty() ? "" : ", ") + std::string(ImGui::TableGetColumnName(table, c));
    return cut;
}

// How much of a table is out of the window at its right with no way to scroll there, in pixels; 0 if all of it can be seen.
inline float OutOfReach(const ImGuiTable& table)
{
    const ImGuiWindow& around = *table.OuterWindow;
    return std::max(0.0f, table.OuterRect.Max.x + around.Scroll.x - around.InnerRect.Max.x - around.ScrollMax.x);
}

// How wide the longest word of a text is, in the letters it is drawn with.
inline float WidestWord(const std::string& text)
{
    float widest = 0.0f;
    for (size_t at = 0; at < text.size();) {
        const size_t end = std::min(text.find(' ', at), text.size());
        widest = std::max(widest, ImGui::CalcTextSize(text.c_str() + at, text.c_str() + end).x);
        at = end + 1;
    }
    return widest;
}

// How many corners of letters in that colour were drawn in that part of the window: four for each letter, none for a space.
inline int CornersOf(const ImVec4& colour, float left, float top, float right, float bottom)
{
    int corners = 0;
    const ImDrawData& drawn = *ImGui::GetDrawData();
    for (const ImDrawList* const list : drawn.CmdLists)
        for (const ImDrawVert& corner : list->VtxBuffer)
            corners += corner.pos.x >= left && corner.pos.x <= right && corner.pos.y >= top && corner.pos.y <= bottom && corner.col == ImGui::ColorConvertFloat4ToU32(colour);
    return corners;
}

}  // namespace pages
