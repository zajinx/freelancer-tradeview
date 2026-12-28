// What stands in the window's title bar beside its title (src/plugin/ui/title_bar.h): drawn as the window draws it, in
// the widths it can have, in the letters of the tests and, with an install, in the game's own.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>

#include "fulldata.h"
#include "page_window.h"
#include "plugin/ui/title_bar.h"
#include "plugin/version.h"

namespace {

using namespace pages;

const char kTitle[] = "NEURAL NET : SHIP'S COMPUTER";  // as render/overlay.cpp

const char* g_hint = "";
ImFont* g_titleFont = nullptr;  // null: the one font for everything

void TitleBar(const ui::Frame& frame)
{
    bool open = true;
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f));
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::PushFont(g_titleFont);
    ImGui::Begin(kTitle, &open, ImGuiWindowFlags_NoCollapse);
    ui::DrawTitleBar(kTitle, g_hint, frame.tabFrames == 3);
    ImGui::PopFont();
    ImGui::End();
}

// The letters of render/style.cpp for a window of that scale, from the install.
void TakeTheGamesLetters(float scale)
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.FramePadding = ImVec2(6.0f, 2.0f);
    style.ItemSpacing = ImVec2(8.0f, 5.0f);
    style.ScaleAllSizes(scale);
    const std::filesystem::path fonts = std::filesystem::path(fulldata::Variable("FLHDE_DIR")) / "DATA" / "FONTS";
    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    atlas.Clear();
    atlas.AddFontFromFileTTF((fonts / "AGENCYR.TTF").u8string().c_str(), std::floor(19.2f * scale + 0.5f));
    g_titleFont = atlas.AddFontFromFileTTF((fonts / "AGENCYB.TTF").u8string().c_str(), std::floor(22.0f * scale + 0.5f));
    unsigned char* texture = nullptr;
    int width = 0, height = 0;
    atlas.GetTexDataAsAlpha8(&texture, &width, &height);
    atlas.SetTexID(1);
}

int Letters(const std::string& text) { return static_cast<int>(text.size() - static_cast<size_t>(std::count(text.begin(), text.end(), ' '))); }

struct Bar {
    std::string version, hint;  // empty where it is left out
};

// Draws it, and sees to it that all that is said is there, whole, dim, and apart from the rest.
Bar Look(float width, float scale, bool gamesLetters)
{
    Window window(TitleBar, width, std::floor(300.0f * scale));
    g_titleFont = nullptr;
    if (gamesLetters)
        TakeTheGamesLetters(scale);
    window.Draw();
    const std::string said = Said("ui: title bar: ");
    char version[64] = "", hint[64] = "";
    float from = 0.0f, to = 0.0f, title = 0.0f, hintFrom = 0.0f, hintTo = 0.0f, room = 0.0f, y = 0.0f;
    CHECK_EQ(std::sscanf(said.c_str(), "'%63[^']' from %f to %f, after the title's end at %f", version, &from, &to, &title), 4);
    const size_t closes = said.find("; '"), ends = said.find("; room to ");
    CHECK(ends != std::string::npos && std::sscanf(said.c_str() + ends, "; room to %f, at %f", &room, &y) == 2);
    if (closes != std::string::npos)
        CHECK_EQ(std::sscanf(said.c_str() + closes, "; '%63[^']' from %f to %f", hint, &hintFrom, &hintTo), 3);
    const float half = ImGui::GetFontSize();
    // Four corners for each letter, and no letter that is only partly there: it ends where its width says.
    CHECK_EQ(CornersOf(tv::style::Dim, from - 2.0f, y - half, to + 2.0f, y + half), Letters(version) * 4);
    CHECK(from > title && to <= room && room < width);
    if (hint[0] != '\0') {
        CHECK_EQ(CornersOf(tv::style::Dim, hintFrom - 2.0f, y - half, hintTo + 2.0f, y + half), Letters(hint) * 4);
        CHECK(hintFrom > to + 4.0f && hintTo <= room + 1.0f);
    }
    std::printf("    %.0f wide at scale %.2f%s: %s\n", width, scale, gamesLetters ? ", the game's letters" : "", said.c_str());
    g_titleFont = nullptr;
    return {version, hint};
}

const std::string kInFull = std::string("TradeView ") + TV_VERSION_STRING;

}  // namespace

// At every width the window can have, down to the least it can be dragged to (548).
TEST(page_title_bar_says_which_version_it_is)
{
    g_hint = "F11 or Esc closes";
    for (const float width : {548.0f, 720.0f, 944.0f, 1140.0f}) {
        const Bar bar = Look(width, 1.0f, false);
        CHECK_EQ(bar.version, kInFull);
        CHECK_EQ(bar.hint, std::string(g_hint));
    }
    // Where there is not room for all of it: fewer letters first, then no hint. The version stays.
    bool shorter = false, alone = false;
    for (float width = 548.0f; width >= 300.0f; width -= 4.0f) {
        const Bar bar = Look(width, 1.0f, false);
        CHECK(bar.version == kInFull || bar.version == TV_VERSION_STRING);
        shorter |= bar.version == TV_VERSION_STRING && !bar.hint.empty();
        alone |= bar.hint.empty();
    }
    CHECK(shorter && alone);
}

TEST(page_title_bar_in_the_game_s_letters)
{
    if (fulldata::Install() == nullptr)
        return;
    for (const char* const hint : {"F11 or Esc closes", "Page Down or Esc closes"})
        for (const float scale : {1.0f, 1600.0f / 1080.0f, 2.0f})
            for (const float width : {548.0f, 720.0f, 1140.0f}) {
                g_hint = hint;
                const Bar bar = Look(std::floor(width * scale), scale, true);
                CHECK_EQ(bar.version, kInFull);
                CHECK_EQ(bar.hint, std::string(hint));
            }
}
