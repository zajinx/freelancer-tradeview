// Check of the pages' last fixes, c3p-fable: Black Market and Reputation as a player gets them, in the states and
// at the sizes the stand-in for the game does not show (no pilot, a new pilot, a pilot nearly everyone is hostile
// to, the whole install, the window's smallest size, 1920 x 1080, the large scale), on the mini install and, where
// FLHDE_DIR and FLHDE_SAVES name them, on a real install with its saves (both only read).
//
// The pages are drawn as in page_window.h. Where C3P_SHOTS names a folder, each state is also written there as a
// picture: Dear ImGui's triangles painted by hand, with the window's own measures and the game's own letters where
// the install has them. The pictures are for looking at; the checks do not depend on them.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "fldata/repplan.h"
#include "fldata/reprules.h"
#include "fldata/savegame.h"
#include "fulldata.h"
#include "page_window.h"
#include "plugin/ui/reputation_view.h"
#include "plugin/ui/ui_common.h"

// GDI+ (used only to write PNG files) expects the min/max macros that NOMINMAX removes.
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <objidl.h>
#include <gdiplus.h>

namespace {

using namespace pages;
namespace rep = tv::ui::rep;
namespace style = tv::style;

// --- what is shown ----------------------------------------------------------------------------------------

struct World {
    const fl::Index* index = nullptr;
    fl::PatrolMap patrols;
    fl::RepRules rules;
};

const World& MiniWorld()
{
    static World world;
    if (world.index == nullptr) {
        world.index = &Mini();
        world.patrols = MiniPatrols();
        fl::LoadRepRules(Mini().files.dataDir, Mini().factions, Mini().universe, &world.rules);
    }
    return world;
}

// Null, after the skip has been reported, where no install is named.
const World* RealWorld()
{
    static World world;
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return nullptr;
    if (world.index == nullptr) {
        world.index = index;
        fl::LoadPatrols(*index, &world.patrols);
        fl::LoadRepRules(index->files.dataDir, index->factions, index->universe, &world.rules);
    }
    return &world;
}

bool LoadPlayer(const fl::Index& index, const std::filesystem::path& file, Player* player)
{
    fl::Pilot raw;
    fl::Visited visited;
    std::string error;
    if (!fl::LoadPilot(file, &raw, &error) || !fl::LoadVisited(file, &visited, &error))
        return false;
    player->pilot = fl::MakeSituation(index, raw);
    player->known = fl::MakeKnown(index.universe, visited);
    return true;
}

// The player of the newest real save; and the one of the save with the fewest bases landed on, as somebody who has
// just begun.
bool RealPlayers(const fl::Index& index, Player* now, Player* beginner)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return false;
    fl::SaveFile newest;
    if (!fl::NewestSave(folder, &newest) || !LoadPlayer(index, newest.path, now))
        return false;
    size_t fewest = static_cast<size_t>(-1);
    std::error_code ignored;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, ignored)) {
        fl::Visited visited;
        std::string error;
        if (entry.path().extension() != ".fl" || entry.path().filename() == "Restart.fl" || !fl::LoadVisited(entry.path(), &visited, &error))
            continue;
        Player one;
        if (visited.bases.size() < fewest && LoadPlayer(index, entry.path(), &one)) {
            fewest = visited.bases.size();
            *beginner = one;
        }
    }
    return fewest != static_cast<size_t>(-1);
}

// The same pilot with nearly everyone hostile.
fl::Situation Hated(const fl::Index& index, fl::Situation pilot, const char* spared)
{
    for (const fl::Faction& faction : index.factions.factions)
        pilot.standing[faction.nickname] = faction.nickname == spared ? 0.0 : -0.9;
    return pilot;
}

// --- how it looks -------------------------------------------------------------------------------------------

// A screen, as the page's part of the window on it: the window is 1000 x 660 times the scale, 80 x 60 smaller than
// the screen at the most, and its title, the pilot's line and the tab bar take about 93 of its height.
struct Size {
    const char* name;
    float width, height, scale;
};
const Size kSmall = {"800x600", 720.0f, 463.0f, 1.0f};
const Size kCommon = {"1920x1080", 1000.0f, 583.0f, 1.0f};
const Size kLeast = {"548x300", 548.0f, 223.0f, 1.0f};
const Size kLarge = {"2560x1600", 1481.0f, 864.0f, 1.48f};

const unsigned char* g_letters = nullptr;
int g_lettersWide = 0, g_lettersHigh = 0;

// The measures and colours of render/style.cpp (which needs the plugin), and the letters the window has: Agency FB
// from the install, else the system's.
void Look(float scale)
{
    ImGuiStyle& look = ImGui::GetStyle();
    look.WindowRounding = look.ChildRounding = look.PopupRounding = look.FrameRounding = 0.0f;
    look.ScrollbarRounding = look.GrabRounding = look.TabRounding = 0.0f;
    look.WindowBorderSize = look.ChildBorderSize = look.PopupBorderSize = look.FrameBorderSize = 1.0f;
    look.TabBorderSize = 0.0f;
    look.TabBarBorderSize = 1.0f;
    look.TabBarOverlineSize = 2.0f;
    look.SeparatorTextBorderSize = 1.0f;
    look.SeparatorTextPadding = ImVec2(0.0f, 3.0f);
    look.WindowPadding = ImVec2(8.0f, 8.0f);
    look.FramePadding = ImVec2(6.0f, 2.0f);
    look.ItemSpacing = ImVec2(8.0f, 5.0f);
    look.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    look.CellPadding = ImVec2(4.0f, 2.0f);
    look.ScrollbarSize = 12.0f;
    look.ScaleAllSizes(scale);
    const ImVec4 none = style::Rgb(0, 0, 0, 0.0f), frame = style::Rgb(58, 104, 138, 0.80f), faint = style::Rgb(40, 76, 104, 0.60f);
    ImVec4* const colours = look.Colors;
    colours[ImGuiCol_Text] = style::Text;
    colours[ImGuiCol_TextDisabled] = style::Dim;
    colours[ImGuiCol_WindowBg] = style::Rgb(5, 15, 28, 0.95f);
    colours[ImGuiCol_ChildBg] = none;
    colours[ImGuiCol_PopupBg] = style::Rgb(8, 24, 42, 0.97f);
    colours[ImGuiCol_Border] = frame;
    colours[ImGuiCol_FrameBg] = style::Rgb(12, 34, 54);
    colours[ImGuiCol_Button] = style::Rgb(18, 54, 82);
    colours[ImGuiCol_Header] = style::Rgb(44, 108, 146, 0.45f);
    colours[ImGuiCol_HeaderHovered] = style::Rgb(150, 220, 250, 0.26f);
    colours[ImGuiCol_Tab] = colours[ImGuiCol_TabDimmed] = style::Rgb(12, 34, 54);
    colours[ImGuiCol_TabSelected] = colours[ImGuiCol_TabDimmedSelected] = style::Rgb(24, 70, 104);
    colours[ImGuiCol_TabSelectedOverline] = colours[ImGuiCol_TabDimmedSelectedOverline] = style::Accent;
    colours[ImGuiCol_TableHeaderBg] = style::Rgb(16, 48, 74);
    colours[ImGuiCol_TableBorderStrong] = frame;
    colours[ImGuiCol_TableBorderLight] = faint;
    colours[ImGuiCol_TableRowBg] = none;
    colours[ImGuiCol_TableRowBgAlt] = style::Rgb(120, 190, 230, 0.05f);
    colours[ImGuiCol_ScrollbarBg] = style::Rgb(3, 10, 20, 0.60f);
    colours[ImGuiCol_ScrollbarGrab] = style::Rgb(40, 84, 116);
    colours[ImGuiCol_Separator] = frame;

    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFont* font = nullptr;
    const std::string install = fulldata::Variable("FLHDE_DIR");
    if (!install.empty()) {
        ImFontConfig config;
        config.RasterizerMultiply = 1.25f;
        font = io.Fonts->AddFontFromFileTTF((install + "\\DATA\\FONTS\\AGENCYR.TTF").c_str(), std::floor(19.2f * scale + 0.5f), &config);
    }
    char windows[MAX_PATH] = "";
    if (font == nullptr && GetWindowsDirectoryA(windows, MAX_PATH) > 0)
        font = io.Fonts->AddFontFromFileTTF((std::string(windows) + "\\Fonts\\segoeui.ttf").c_str(), std::floor(16.0f * scale + 0.5f));
    if (font == nullptr)
        io.Fonts->AddFontDefault();
    unsigned char* pixels = nullptr;
    io.Fonts->GetTexDataAsAlpha8(&pixels, &g_lettersWide, &g_lettersHigh);
    io.Fonts->SetTexID(1);
    g_letters = pixels;
}

float Letter(float u, float v)
{
    const float x = u * static_cast<float>(g_lettersWide) - 0.5f, y = v * static_cast<float>(g_lettersHigh) - 0.5f;
    const int left = static_cast<int>(std::floor(x)), top = static_cast<int>(std::floor(y));
    const float fx = x - static_cast<float>(left), fy = y - static_cast<float>(top);
    const auto at = [](int px, int py) {
        px = std::max(0, std::min(g_lettersWide - 1, px));
        py = std::max(0, std::min(g_lettersHigh - 1, py));
        return static_cast<float>(g_letters[static_cast<size_t>(py) * static_cast<size_t>(g_lettersWide) + static_cast<size_t>(px)]) / 255.0f;
    };
    const float above = at(left, top) * (1.0f - fx) + at(left + 1, top) * fx, below = at(left, top + 1) * (1.0f - fx) + at(left + 1, top + 1) * fx;
    return above * (1.0f - fy) + below * fy;
}

// What was drawn last, as a picture in the folder C3P_SHOTS names; nothing where it names none.
void Shoot(const std::string& name)
{
    const std::string folder = fulldata::Variable("C3P_SHOTS");
    if (folder.empty() || g_letters == nullptr)
        return;
    const ImDrawData& data = *ImGui::GetDrawData();
    const int width = static_cast<int>(data.DisplaySize.x), height = static_cast<int>(data.DisplaySize.y);
    std::vector<float> picture(static_cast<size_t>(width) * static_cast<size_t>(height) * 3);
    for (size_t i = 0; i < picture.size(); i += 3) {
        picture[i] = 0.10f;
        picture[i + 1] = 0.20f;
        picture[i + 2] = 0.30f;
    }
    for (const ImDrawList* const list : data.CmdLists)
        for (const ImDrawCmd& cmd : list->CmdBuffer) {
            if (cmd.UserCallback != nullptr)
                continue;
            const int clipLeft = std::max(0, static_cast<int>(std::floor(cmd.ClipRect.x))), clipTop = std::max(0, static_cast<int>(std::floor(cmd.ClipRect.y)));
            const int clipRight = std::min(width, static_cast<int>(std::ceil(cmd.ClipRect.z))), clipBottom = std::min(height, static_cast<int>(std::ceil(cmd.ClipRect.w)));
            for (unsigned int i = 0; i + 2 < cmd.ElemCount; i += 3) {
                const ImDrawVert* corner[3];
                ImVec4 colour[3];
                for (unsigned int k = 0; k < 3; ++k) {
                    corner[k] = &list->VtxBuffer[static_cast<int>(cmd.VtxOffset + list->IdxBuffer[static_cast<int>(cmd.IdxOffset + i + k)])];
                    colour[k] = ImGui::ColorConvertU32ToFloat4(corner[k]->col);
                }
                const ImVec2 a = corner[0]->pos, b = corner[1]->pos, c = corner[2]->pos;
                const float area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
                if (area == 0.0f)
                    continue;
                const int left = std::max(clipLeft, static_cast<int>(std::floor(std::min(a.x, std::min(b.x, c.x)))));
                const int right = std::min(clipRight, static_cast<int>(std::ceil(std::max(a.x, std::max(b.x, c.x)))));
                const int top = std::max(clipTop, static_cast<int>(std::floor(std::min(a.y, std::min(b.y, c.y)))));
                const int bottom = std::min(clipBottom, static_cast<int>(std::ceil(std::max(a.y, std::max(b.y, c.y)))));
                for (int y = top; y < bottom; ++y)
                    for (int x = left; x < right; ++x) {
                        const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                        const float wa = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) / area;
                        const float wb = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) / area;
                        const float wc = 1.0f - wa - wb;
                        if (wa < 0.0f || wb < 0.0f || wc < 0.0f)
                            continue;
                        const float u = corner[0]->uv.x * wa + corner[1]->uv.x * wb + corner[2]->uv.x * wc;
                        const float v = corner[0]->uv.y * wa + corner[1]->uv.y * wb + corner[2]->uv.y * wc;
                        const float alpha = (colour[0].w * wa + colour[1].w * wb + colour[2].w * wc) * Letter(u, v);
                        float* const pixel = &picture[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 3];
                        pixel[0] += (colour[0].x * wa + colour[1].x * wb + colour[2].x * wc - pixel[0]) * alpha;
                        pixel[1] += (colour[0].y * wa + colour[1].y * wb + colour[2].y * wc - pixel[1]) * alpha;
                        pixel[2] += (colour[0].z * wa + colour[1].z * wb + colour[2].z * wc - pixel[2]) * alpha;
                    }
            }
        }

    std::vector<DWORD> pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
    const auto part = [](float value) { return static_cast<DWORD>(std::max(0.0f, std::min(1.0f, value)) * 255.0f + 0.5f); };
    for (size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = 0xFF000000 | (part(picture[i * 3]) << 16) | (part(picture[i * 3 + 1]) << 8) | part(picture[i * 3 + 2]);
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return;
    {
        std::error_code ignored;
        std::filesystem::create_directories(folder, ignored);
        const std::filesystem::path path = std::filesystem::path(folder) / (name + ".png");
        Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE*>(pixels.data()));
        CLSID png;
        if (SUCCEEDED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png)))
            bitmap.Save(path.c_str(), &png, nullptr);
    }
    Gdiplus::GdiplusShutdown(token);
}

// Who is flying and what they know. Without a save the window has nobody, and nothing counts as visited unless
// everything is shown.
struct Cast {
    const fl::Situation* pilot = nullptr;
    const fl::Known* known = nullptr;  // null: everything is shown
    const fl::Known* visited = nullptr;
};

fl::Known NothingKnown(const fl::Index& index)
{
    fl::Known known;
    known.systems.assign(index.universe.systems.size(), 0);
    known.bases.assign(index.universe.bases.size(), 0);
    known.jumps.assign(index.universe.jumps.size(), 0);
    return known;
}

class Stage {
public:
    Stage(void (*page)(const ui::Frame&), const World& world, const fl::PatrolMap& patrols, const Cast& cast, const Size& size) : window(page, size.width, size.height)
    {
        window.frame.index = world.index;
        window.frame.patrols = &patrols;
        window.frame.repRules = &world.rules;
        window.frame.pilot = cast.pilot;
        window.frame.known = cast.known;
        window.frame.visited = cast.visited;
        window.frame.scale = size.scale;
        Look(size.scale);
    }
    Window window;
};

void Print(const std::string& label, const std::string& what, std::string text)
{
    if (text.size() > 2600)
        text = text.substr(0, 2600) + " [...]";
    std::printf("    [%s] %s: %s\n", label.c_str(), what.c_str(), text.c_str());
}

// Where the parts of a run's page begin ("The way", "Whom to square", "Fences and talk") against where the part of
// the page that scrolls ends: what is below that has to be scrolled to.
std::string PartsInSight()
{
    float x = 0.0f, y = 0.0f;
    if (!Window::PlaceOf("ui: black market: part 'The way'", &x, &y))
        return "the parts' bar is out of sight, or there is none";
    const float end = ImGui::GetIO().DisplaySize.y - ImGui::GetStyle().WindowPadding.y - ImGui::GetFrameHeightWithSpacing();
    char text[160];
    _snprintf_s(text, sizeof(text), _TRUNCATE, "the parts' bar is at %.0f, the page's own part ends at %.0f: %s, %.0f pixels (%.1f lines) for what is under the bar", y, end,
                y < end ? "in sight" : "out of sight", end - y - ImGui::GetFrameHeight() * 0.5f, (end - y - ImGui::GetFrameHeight() * 0.5f) / ImGui::GetTextLineHeightWithSpacing());
    return text;
}

// The Black Market page keeps what was picked by hand for as long as it is shown the same install. Shown another
// for one frame, it starts anew, as it does when the game starts.
void StartAnew(Window& window)
{
    static const fl::Index twin = Mini();
    static const fl::PatrolMap patrols = MiniPatrols();
    const ui::Frame kept = window.frame;
    window.frame.index = &twin;
    window.frame.patrols = &patrols;
    window.frame.pilot = nullptr;
    window.frame.known = nullptr;
    window.frame.visited = nullptr;
    window.frame.repRules = nullptr;
    window.Draw(1);
    window.frame = kept;
    stand_ins::Logged().clear();
}

// A row of the list that is further down than the window shows: the wheel over the list until the page says where
// the row is, which it does once all of it is in sight. Not a turn further: in a low window that takes it out of sight
// again, and what the page said of it before is where another row is by then. By half a notch at a time, or a list no
// higher than two rows could jump over one.
bool ClickRowBelow(Window& window, const std::string& what)
{
    float x = 0.0f, y = 0.0f;
    const auto turn = [&window] {
        ImGui::GetIO().AddMousePosEvent(150.0f, 120.0f);
        window.Draw(1);
        ImGui::GetIO().AddMouseWheelEvent(0.0f, -0.5f);
        window.Draw(3);
        window.frame.tabFrames = 0;  // as if the page had just come up: it says again where its rows are
        window.Draw(4);
    };
    for (int turns = 0; turns < 60 && !Window::PlaceOf(what, &x, &y); ++turns)
        turn();
    return window.Click(what);
}

// The Black Market page as it comes up for somebody, then the three parts of the run it shows, then the page of its
// first good.
void WalkBlackMarket(const std::string& label, const World& world, const fl::PatrolMap& patrols, const Cast& cast, const Size& size)
{
    Stage stage(ui::DrawBlackMarket, world, patrols, cast, size);
    Window& window = stage.window;
    StartAnew(window);
    const std::string name = label + "-bm-" + size.name;
    std::string text = Flat(window.Draw());
    std::printf("    [%s] %s\n    [%s] shows %s\n", name.c_str(), Said("ui: black market: ").c_str(), name.c_str(), Said("ui: black market: shows ").c_str());
    if (Said("ui: black market: list says: ") != "(no such line)")
        Print(name, "list says", Said("ui: black market: list says: "));
    Print(name, "as it comes up", text);
    Shoot(name + "-1-first");
    const bool run = Has(Said("ui: black market: shows "), "run '");
    if (run) {
        std::printf("    [%s] %s; cut columns: '%s'\n", name.c_str(), PartsInSight().c_str(), Cut("Way").c_str());
        if (window.Click("ui: black market: part 'Whom to square'")) {
            Print(name, "whom to square", Flat(window.Draw()));
            Shoot(name + "-2-square");
        }
        if (window.Click("ui: black market: part 'Fences and talk'")) {
            Print(name, "fences and talk", Flat(window.Draw()));
            Shoot(name + "-3-talk");
        }
        window.Click("ui: black market: part 'The way'");
    }
    const sm::Offers offers = sm::FindOffers(sm::MakeAsker(*world.index, &patrols, cast.known, cast.pilot));
    if (!offers.goods.empty() && window.Click("ui: black market: row '" + world.index->goodNames[static_cast<size_t>(offers.goods.front().good)] + "'")) {
        Print(name, "a good", Flat(window.Draw()));
        Shoot(name + "-4-good");
    }
    if (window.Click("ui: black market: row 'How smuggling works'"))
        Shoot(name + "-5-lessons");
}

// The Reputation page as it comes up, and then about each of those factions.
void WalkReputation(const std::string& label, const World& world, const Cast& cast, const Size& size, const std::vector<int>& factions)
{
    Stage stage(ui::DrawReputation, world, world.patrols, cast, size);
    Window& window = stage.window;
    const std::string name = label + "-rep-" + size.name;
    Print(name, "as it comes up", Flat(window.Draw()));
    std::printf("    [%s] cut columns: '%s'\n", name.c_str(), Cut("Faction").c_str());
    Shoot(name + "-1-first");
    for (const int faction : factions) {
        if (faction < 0 || cast.pilot == nullptr)
            continue;
        window.frame.shared->showFaction = faction;
        const std::string who = world.index->factionNames[static_cast<size_t>(faction)];
        Print(name, who, Flat(window.Draw()));
        Shoot(name + "-" + world.index->factions.factions[static_cast<size_t>(faction)].nickname);
        if (window.Click("ui: reputation: way 'Bribe'")) {
            Print(name, who + ", bribe unfolded", Flat(window.Draw()));
            Shoot(name + "-" + world.index->factions.factions[static_cast<size_t>(faction)].nickname + "-bribe");
            window.Click("ui: reputation: way 'Bribe'");
        }
    }
}

}  // namespace

// --- to look at: the states the stand-in does not show ----------------------------------------------------------

TEST(c3p_fable_look_at_the_mini_install)
{
    const World& world = MiniWorld();
    const fl::Index& index = *world.index;
    const Player docked = Now("log-last.fl"), beginner = Now("new-game.fl");
    const fl::Known nothing = NothingKnown(index);
    const fl::Situation hated = Hated(index, docked.pilot, "");
    const std::vector<int> factions = {index.factions.Find("li_n_grp"), index.factions.Find("li_p_grp")};

    const Cast nobody = {nullptr, &nothing, nullptr}, nobodyAll = {nullptr, nullptr, nullptr};
    const Cast fresh = {&beginner.pilot, &beginner.known, &beginner.known}, usual = {&docked.pilot, &docked.known, &docked.known};
    const Cast everything = {&docked.pilot, nullptr, &docked.known}, enemy = {&hated, &docked.known, &docked.known};
    const struct {
        const char* label;
        const Cast* cast;
        const Size* size;
    } states[] = {{"mini-nobody", &nobody, &kSmall},   {"mini-nobody-all", &nobodyAll, &kSmall}, {"mini-new", &fresh, &kSmall},   {"mini-hated", &enemy, &kSmall},
                  {"mini-all", &everything, &kSmall},  {"mini", &usual, &kLeast},                {"mini", &usual, &kCommon}, {"mini", &usual, &kLarge},
                  {"mini-hated", &enemy, &kLeast}};
    for (const auto& state : states) {
        WalkBlackMarket(state.label, world, world.patrols, *state.cast, *state.size);
        WalkReputation(state.label, world, *state.cast, *state.size, factions);
    }
}

TEST(c3p_fable_look_at_the_real_install)
{
    const World* const world = RealWorld();
    if (world == nullptr)
        return;
    const fl::Index& index = *world->index;
    Player now, beginner;
    if (!RealPlayers(index, &now, &beginner))
        return;
    std::printf("    the newest save: level %d, %d bases known; the beginner: level %d, %d bases known\n", now.pilot.rank,
                static_cast<int>(std::count(now.known.bases.begin(), now.known.bases.end(), static_cast<char>(1))), beginner.pilot.rank,
                static_cast<int>(std::count(beginner.known.bases.begin(), beginner.known.bases.end(), static_cast<char>(1))));
    const fl::Known nothing = NothingKnown(index);
    const fl::Situation hated = Hated(index, now.pilot, "gd_z_grp");
    const std::vector<int> factions = {index.factions.Find("li_n_grp"), index.factions.Find("li_p_grp"), index.factions.Find("fc_j_grp"), index.factions.Find("br_p_grp")};

    const Cast nobody = {nullptr, &nothing, nullptr}, nobodyAll = {nullptr, nullptr, nullptr};
    const Cast fresh = {&beginner.pilot, &beginner.known, &beginner.known}, usual = {&now.pilot, &now.known, &now.known};
    const Cast everything = {&now.pilot, nullptr, &now.known}, enemy = {&hated, &now.known, &now.known}, enemyAll = {&hated, nullptr, &now.known};
    const struct {
        const char* label;
        const Cast* cast;
        const Size* size;
    } states[] = {{"real", &usual, &kSmall},        {"real", &usual, &kCommon},        {"real", &usual, &kLeast},      {"real", &usual, &kLarge},
                  {"real-nobody", &nobody, &kSmall}, {"real-nobody-all", &nobodyAll, &kSmall}, {"real-new", &fresh, &kSmall}, {"real-hated", &enemy, &kSmall},
                  {"real-all", &everything, &kSmall}, {"real-all", &everything, &kCommon}, {"real-hated-all", &enemyAll, &kSmall}, {"real-all", &everything, &kLeast}};
    for (const auto& state : states) {
        WalkBlackMarket(state.label, *world, world->patrols, *state.cast, *state.size);
        WalkReputation(state.label, *world, *state.cast, *state.size, factions);
    }
}

// The longest warning there is about what a way takes off the ship: all three ways named, each with its number. On the
// real install with everything shown, since only there three ways differ: how much of the page is left under it, at
// the sizes of the window, and what the wheel brings.
TEST(c3p_fable_look_at_the_longest_warning_of_damage)
{
    const World* const world = RealWorld();
    if (world == nullptr)
        return;
    const fl::Index& index = *world->index;
    Player now, beginner;
    if (!RealPlayers(index, &now, &beginner))
        return;
    const auto named = [](const std::string& text) {
        int count = 0;
        for (size_t at = text.find(" way (about "); at != std::string::npos; at = text.find(" way (about ", at + 1))
            ++count;
        return count;
    };
    // The pilot as saved, put down where a run of that kind is on the list. Which ways differ hangs on who is hostile,
    // and so on the day's save: where it has no such run, the same pilot with nobody for or against them, who has many.
    fl::Situation pilot = now.pilot;
    std::string row, warning;
    fl::Situation neutral = now.pilot;
    for (const fl::Faction& faction : index.factions.factions)
        neutral.standing[faction.nickname] = 0.0;
    const struct { const char* name; fl::Situation pilot; } pilots[] = {{"as saved", now.pilot}, {"with neutral standings", neutral}};
    for (const auto& one : pilots) {
        if (!row.empty())
            break;
        int listed = 0, withThree = 0, withAny = 0;
        for (size_t base = 0; base < index.universe.bases.size(); ++base) {
            fl::Situation there = one.pilot;
            there.base = static_cast<int>(base);
            there.system = index.universe.bases[base].system;
            const sm::Asker asker = sm::MakeAsker(index, &world->patrols, nullptr, &there);
            const sm::Offers offers = sm::FindOffers(asker);
            for (const fl::RunOffer& offer : offers.open) {
                ++listed;
                bool any = false;
                for (const sm::Phrase& phrase : sm::RunWords(asker, offer)) {
                    if (!Has(phrase.text, "takes a lot off the ship on"))
                        continue;
                    any = true;
                    if (named(phrase.text) != 3)
                        continue;
                    ++withThree;
                    if (phrase.text.size() > warning.size()) {
                        warning = phrase.text;
                        pilot = there;
                        row = "ui: black market: row '" + index.baseNames[static_cast<size_t>(offer.run.buyBase)] + " > " + index.baseNames[static_cast<size_t>(offer.run.sellBase)] + "'";
                    }
                }
                withAny += any ? 1 : 0;
            }
        }
        std::printf("    the pilot %s, with everything shown, from every base: %d runs listed, %d with a warning of damage, %d of them with all three ways named apart\n", one.name, listed, withAny, withThree);
    }
    std::printf("    the longest: %s\n    its row: %s, the pilot at %s\n", warning.c_str(), row.c_str(), index.baseNames[static_cast<size_t>(pilot.base)].c_str());
    CHECK(!row.empty());
    if (row.empty())
        return;
    const Cast everything = {&pilot, nullptr, &now.known};
    for (const Size* const size : {&kSmall, &kCommon, &kLeast, &kLarge}) {
        Stage stage(ui::DrawBlackMarket, *world, world->patrols, everything, *size);
        Window& window = stage.window;
        StartAnew(window);
        window.Draw();
        const std::string name = std::string("damage-real-") + size->name;
        const bool there = ClickRowBelow(window, row);
        CHECK(there);
        std::printf("    [%s] %s\n", name.c_str(), Said("ui: black market: shows ").c_str());
        if (!there)
            continue;
        const std::string text = Flat(window.Draw());
        Print(name, "the run", text);
        std::printf("    [%s] %s; cut columns: '%s'\n", name.c_str(), PartsInSight().c_str(), Cut("Way").c_str());
        Shoot(name + "-1");
        CHECK(Has(text, warning));
        // What the wheel brings: three notches over the page.
        ImGui::GetIO().AddMousePosEvent(size->width * 0.75f, size->height * 0.5f);
        window.Draw(1);
        for (int notch = 0; notch < 3; ++notch) {
            ImGui::GetIO().AddMouseWheelEvent(0.0f, -1.0f);
            window.Draw(2);
        }
        window.Draw(6);
        Shoot(name + "-2-three-notches");
        const char* const ways[] = {"Shortest", "Balanced", "Quietest"};
        for (const char* const way : ways) {
            window.frame.tabFrames = 0;
            window.Draw(4);
            if (!window.PointAt(std::string("ui: black market: way ") + way))
                continue;
            window.Draw(40);
            Print(name, std::string("at the pointer on ") + way, Said(std::string("ui: black market: tooltip of way ") + way + ": "));
        }
    }
}

// --- every sentence, over many pilots and places -------------------------------------------------------------------

namespace {

// A sentence with its names and numbers taken out, so that what is said the same way counts once.
class Shapes {
public:
    explicit Shapes(const fl::Index& index)
    {
        const auto add = [this](const std::vector<std::string>& names, const char* mark) {
            for (const std::string& name : names)
                if (name.size() > 2)
                    m_names.push_back({name, mark});
        };
        add(index.factionNames, "<faction>");
        add(index.baseNames, "<base>");
        add(index.systemNames, "<system>");
        add(index.goodNames, "<good>");
        std::sort(m_names.begin(), m_names.end(), [](const auto& a, const auto& b) { return a.first.size() != b.first.size() ? a.first.size() > b.first.size() : a.first < b.first; });
    }
    void Add(const std::string& kind, const std::string& text)
    {
        if (text.empty())
            return;
        std::string shape = text;
        for (const auto& name : m_names)
            for (size_t at = shape.find(name.first); at != std::string::npos; at = shape.find(name.first, at + std::strlen(name.second)))
                shape.replace(at, name.first.size(), name.second);
        std::string plain;
        for (size_t i = 0; i < shape.size(); ++i) {
            const bool digit = shape[i] >= '0' && shape[i] <= '9';
            const bool inside = (shape[i] == ',' || shape[i] == '.') && i > 0 && i + 1 < shape.size() && shape[i - 1] >= '0' && shape[i - 1] <= '9' && shape[i + 1] >= '0' && shape[i + 1] <= '9';
            if (!digit && !inside)
                plain += shape[i];
            else if (plain.empty() || plain.back() != '#')
                plain += '#';
        }
        auto found = m_shapes.find(kind + ": " + plain);
        if (found == m_shapes.end())
            m_shapes[kind + ": " + plain] = {1, text};
        else
            ++found->second.first;
    }
    void Print() const
    {
        for (const auto& shape : m_shapes)
            std::printf("    %5d x %s\n            e.g. %s\n", shape.second.first, shape.first.c_str(), shape.second.second.c_str());
        std::printf("    %u shapes of sentence\n", static_cast<unsigned>(m_shapes.size()));
    }
    size_t Count() const { return m_shapes.size(); }

private:
    std::vector<std::pair<std::string, const char*>> m_names;
    std::map<std::string, std::pair<int, std::string>> m_shapes;
};

std::string Lower(std::string text)
{
    for (char& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool Navy(const fl::Faction& faction) { return Has(Lower(faction.nickname), "_n_grp"); }

struct Tally {
    int runs = 0, ways = 0, legs = 0, pages = 0;
    int openShut = 0;          // runs offered as open that need a base that does not take the pilot in
    int closedUnsaid = 0;      // runs that need such a base and do not say which, in the colour of what is forbidden
    int percent = 0;           // sentences with a per cent sign
    int hull = 0;              // sentences that call the number the hull's
    int silentEnemy = 0;       // a hostile faction flies in a system of the way, and "The way" does not name it there
    int greenBesideEnemy = 0;  // "No patrol that looks for it comes near." in green in such a system
    int lawWithoutScan = 0;    // somebody lawful who looks for the good, and nothing said of scans
    int navyBribe = 0;         // a bribe for a navy
    int lawfulBribeSilent = 0; // a bribe advised for a lawful faction without a word on scans in what stands there folded
    int damagedUnmarked = 0;   // a way named in the warning that the table would not mark, or the other way round
    int allThreeDamaged = 0, anyDamaged = 0, waysDamaged = 0;
    std::string example;
};

void Note(Tally* tally, int* count, const std::string& what)
{
    if (++*count == 1 || tally->example.size() < 1500)
        tally->example += "\n      " + what;
}

// Everything the Black Market's model says of the runs it offers this pilot, and what must hold of it.
void SweepRuns(const World& world, const fl::Situation* pilot, const fl::Known* known, Shapes* shapes, Tally* tally)
{
    const fl::Index& index = *world.index;
    const sm::Asker asker = sm::MakeAsker(index, &world.patrols, known, pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    const auto say = [&](const std::string& kind, const sm::Phrase& phrase) {
        shapes->Add(kind, phrase.text);
        if (Has(phrase.text, "%"))
            Note(tally, &tally->percent, phrase.text);
    };
    shapes->Add("why no runs", sm::WhyNoRuns(asker, offers).text);
    for (const fl::Contraband& good : offers.goods) {
        for (const sm::Phrase& phrase : sm::WhoLooks(index, good))
            say("good", phrase);
        const sm::Ends ends = sm::WhereItPays(asker, good);
        for (const sm::Phrase& phrase : ends.words)
            say("where it pays", phrase);
        // A base the page of a good names as the place to sell at takes the load, or the words say why not.
        if (ends.sellBase >= 0 && !sm::TakesLoad(asker, ends.sellBase)) {
            const std::string& name = index.baseNames[static_cast<size_t>(ends.sellBase)];
            if (std::none_of(ends.words.begin(), ends.words.end(), [&name](const sm::Phrase& phrase) { return Has(phrase.text, name); }))
                Note(tally, &tally->closedUnsaid, "where it pays: " + name + " named as the buyer of " + index.goodNames[static_cast<size_t>(good.good)] + " without a word");
        }
        if (good.sellBase < 0)
            shapes->Add("why not this", sm::WhyNotThis(asker, good));
        shapes->Add("fences", sm::FencesHeading(asker, good));
        shapes->Add("fences foot", sm::FencesFoot(good, 3));
    }
    for (const bool open : {true, false})
        for (const fl::RunOffer& offer : open ? offers.open : offers.closed) {
            ++tally->runs;
            const std::string title = index.baseNames[static_cast<size_t>(offer.run.buyBase)] + " > " + index.baseNames[static_cast<size_t>(offer.run.sellBase)];
            const std::vector<sm::Phrase> words = sm::RunWords(asker, offer);
            for (const sm::Phrase& phrase : words)
                say("run", phrase);
            say("run start", sm::StartWords(asker, offer));
            say("run back", sm::BackWords(asker, offer));
            shapes->Add("run tip", sm::RunTip(asker, offer));
            const bool takes = sm::TakesIn(asker, offer.run.buyBase) && sm::TakesLoad(asker, offer.run.sellBase);
            if (open && !takes)
                Note(tally, &tally->openShut, title);
            if (!takes) {
                bool said = false;
                for (const int base : {offer.run.buyBase, offer.run.sellBase})
                    if (base == offer.run.buyBase ? !sm::TakesIn(asker, base) : !sm::TakesLoad(asker, base))
                        said = said || std::any_of(words.begin(), words.end(), [&](const sm::Phrase& phrase) {
                                   return phrase.tone == sm::Tone::Bad && Has(phrase.text, index.baseNames[static_cast<size_t>(base)]);
                               });
                if (!said)
                    Note(tally, &tally->closedUnsaid, title);
            }
            int damaged = 0;
            for (const fl::WayChoice kind : {fl::WayChoice::Shortest, fl::WayChoice::Balanced, fl::WayChoice::Quietest}) {
                const fl::Way& way = offer.run.By(kind);
                if (!way.Found())
                    continue;
                ++tally->ways;
                const std::string wear = sm::WearLine(way);
                shapes->Add("wear", wear);
                if (Has(Lower(wear), "hull") && !Has(wear, "hull and equipment share it"))
                    Note(tally, &tally->hull, wear);
                const bool marked = way.hullDamage >= fl::kHullToSpare;  // as black_market_tab.cpp marks it
                damaged += marked ? 1 : 0;
                const std::string named = std::string("the ") + Lower(sm::WayName(kind)) + " way (";
                const bool warned = std::any_of(words.begin(), words.end(), [&](const sm::Phrase& phrase) {
                    return Has(phrase.text, "takes a lot off the ship on") && (Has(phrase.text, named) || Has(phrase.text, "on every way ("));
                });
                if (marked != warned)
                    Note(tally, &tally->damagedUnmarked, title + ", " + sm::WayName(kind) + ": " + wear);
                for (size_t leg = 0; leg < way.legs.size(); ++leg) {
                    ++tally->legs;
                    const int system = way.legs[leg].system;
                    std::string all;
                    bool green = false;
                    for (const sm::Phrase& phrase : sm::LegWords(asker, offer.run, kind, leg)) {
                        say("leg", phrase);
                        all += phrase.text + " ";
                        green = green || phrase.tone == sm::Tone::Good;
                        if (Has(Lower(phrase.text), "hull"))
                            Note(tally, &tally->hull, phrase.text);
                    }
                    for (const fl::ToSquare& one : way.toSquare) {
                        if (!one.hostile || std::find(one.systems.begin(), one.systems.end(), system) == one.systems.end())
                            continue;
                        if (!Has(all, index.factionNames[static_cast<size_t>(one.faction)]))
                            Note(tally, &tally->silentEnemy, title + ", " + index.systemNames[static_cast<size_t>(system)] + ": " + index.factionNames[static_cast<size_t>(one.faction)]);
                        if (green)
                            Note(tally, &tally->greenBesideEnemy, title + ", " + index.systemNames[static_cast<size_t>(system)]);
                    }
                }
                for (const fl::ToSquare& one : way.toSquare) {
                    std::string all;
                    for (const sm::Phrase& phrase : sm::SquareWords(asker, offer, one)) {
                        say("square", phrase);
                        all += phrase.text + " ";
                    }
                    const fl::Faction& faction = index.factions.factions[static_cast<size_t>(one.faction)];
                    if (one.stillScans && !Has(all, "scan"))
                        Note(tally, &tally->lawWithoutScan, title + ": " + faction.nickname);
                    if (pilot == nullptr)
                        continue;
                    fl::RepQuery query;
                    query.faction = one.faction;
                    query.pilot = pilot;
                    query.known = known;
                    const sm::Phrase bribe = sm::BribeWords(index, fl::PlanStanding(index, world.rules, query));
                    say("square bribe", bribe);
                    if (Navy(faction) && !bribe.text.empty() && bribe.text != "Nobody sells a bribe for them.")
                        Note(tally, &tally->navyBribe, faction.nickname + ": " + bribe.text);
                }
            }
            tally->allThreeDamaged += damaged == 3 ? 1 : 0;
            tally->anyDamaged += damaged > 0 ? 1 : 0;
            tally->waysDamaged += damaged;
        }
}

// Everything the Reputation page's model says of every faction to this pilot.
void SweepStandings(const World& world, const fl::Situation& pilot, const fl::Known* known, Shapes* shapes, Tally* tally)
{
    const fl::Index& index = *world.index;
    const std::vector<std::string> names = rep::NamesApart(index);
    for (const fl::Stake& stake : fl::FactionsAtStake(index, world.rules, pilot, known))
        shapes->Add("stake", rep::StakeText(index, names, stake, pilot));
    for (size_t f = 0; f < index.factions.factions.size(); ++f) {
        ++tally->pages;
        const rep::Page page = rep::MakePage(index, world.rules, names, pilot, known, static_cast<int>(f));
        shapes->Add("verdict", page.verdict);
        std::vector<const rep::Way*> ways = {&page.bribe, &page.jobs};
        for (const rep::Way& way : page.fights)
            ways.push_back(&way);
        for (const rep::Way& way : page.detours)
            ways.push_back(&way);
        if (Navy(index.factions.factions[f]) && (page.bribe.state != rep::Way::State::Closed || page.bribe.text != "Nobody sells a bribe for them."))
            Note(tally, &tally->navyBribe, page.name + ": " + page.bribe.text);
        for (const rep::Way* const way : ways) {
            const char* const kind = way->kind == fl::WayKind::Bribe ? "bribe" : way->kind == fl::WayKind::Jobs ? "jobs" : "fight";
            shapes->Add(std::string(kind) + " title", way->title);
            shapes->Add(std::string(kind) + " text", way->text);
            shapes->Add(std::string(kind) + " caution", way->caution);
            shapes->Add(std::string(kind) + " more", way->more);
            for (const std::string& note : way->notes)
                shapes->Add(std::string(kind) + " note", note);
            for (const rep::Place& place : way->places) {
                shapes->Add(std::string(kind) + " place", place.who);
                for (const rep::Hurdle& hurdle : place.first)
                    shapes->Add("hurdle", hurdle.text);
            }
            for (const std::string* const text : {&way->title, &way->text, &way->caution})
                if (Has(*text, "%"))
                    Note(tally, &tally->percent, *text);
            if (way->kind != fl::WayKind::Bribe || way->with < 0 || way->state == rep::Way::State::Closed)
                continue;
            const fl::Faction& with = index.factions.factions[static_cast<size_t>(way->with)];
            if (Navy(with))
                Note(tally, &tally->navyBribe, page.name + ": " + way->title);
            if (with.legality == fl::Legality::Lawful && !Has(way->title + " " + way->text + " " + way->caution, "scan"))
                Note(tally, &tally->lawfulBribeSilent, page.name + ": " + way->title + ": " + way->text);
        }
    }
}

void PrintTally(const char* who, const Tally& tally)
{
    std::printf("    %s: %d runs, %d ways (%d ways marked as damaging, in %d runs; %d runs with all three), %d systems flown through, %d pages of factions; open that is shut %d, shut and unsaid %d, "
                "per cent %d, called the hull's %d, enemy unnamed on the way %d, green beside an enemy %d, law without a word on scans %d, a navy's bribe %d, "
                "a lawful faction's bribe without a word on scans %d, marked otherwise than warned %d%s\n",
                who, tally.runs, tally.ways, tally.waysDamaged, tally.anyDamaged, tally.allThreeDamaged, tally.legs, tally.pages, tally.openShut, tally.closedUnsaid, tally.percent, tally.hull, tally.silentEnemy,
                tally.greenBesideEnemy, tally.lawWithoutScan, tally.navyBribe, tally.lawfulBribeSilent, tally.damagedUnmarked, tally.example.c_str());
}

void CheckTally(const Tally& tally)
{
    CHECK_EQ(tally.openShut, 0);
    CHECK_EQ(tally.closedUnsaid, 0);
    CHECK_EQ(tally.percent, 0);
    CHECK_EQ(tally.hull, 0);
    CHECK_EQ(tally.silentEnemy, 0);
    CHECK_EQ(tally.greenBesideEnemy, 0);
    CHECK_EQ(tally.lawWithoutScan, 0);
    CHECK_EQ(tally.navyBribe, 0);
    CHECK_EQ(tally.lawfulBribeSilent, 0);
    CHECK_EQ(tally.damagedUnmarked, 0);
}

}  // namespace

// What the pages may never say, over every base the real pilot could be docked at, as the pilot is, as somebody
// nearly everyone is hostile to, and as nobody at all; with what the pilot knows and with the whole install.
TEST(c3p_fable_what_the_pages_may_never_say)
{
    const World* const world = RealWorld();
    if (world == nullptr)
        return;
    const fl::Index& index = *world->index;
    Player now, beginner;
    if (!RealPlayers(index, &now, &beginner))
        return;

    // The install as the patrols' reader found it: is there anything it could not read?
    int unread = 0, nowhere = 0;
    for (const fl::SystemPatrols& system : world->patrols.systems)
        unread += system.known ? 0 : 1;
    for (const int place : world->patrols.arriveAt)
        nowhere += place < 0 ? 1 : 0;
    for (const int place : world->patrols.leaveAt)
        nowhere += place < 0 ? 1 : 0;
    for (const int place : world->patrols.baseAt)
        nowhere += place < 0 ? 1 : 0;
    std::printf("    this install: %d of %u systems whose patrols could not be read, %d ends of jumps or bases that are nowhere, %u warnings\n", unread,
                static_cast<unsigned>(world->patrols.systems.size()), nowhere, static_cast<unsigned>(world->patrols.warnings.size()));

    Shapes shapes(index);
    const struct {
        const char* who;
        fl::Situation pilot;
        const fl::Known* known;
        size_t step;  // every so many bases the pilot is put down at
    } casts[] = {{"as saved", now.pilot, &now.known, 1},
                 {"as saved, everything shown", now.pilot, nullptr, 6},
                 {"hated, everything shown", Hated(index, now.pilot, "gd_z_grp"), nullptr, 6},
                 {"hated by robbers only, everything shown", now.pilot, nullptr, 9},
                 {"a beginner", beginner.pilot, &beginner.known, 1}};
    for (const auto& cast : casts) {
        Tally tally;
        fl::Situation pilot = cast.pilot;
        if (std::string(cast.who) == "hated by robbers only, everything shown")
            for (const fl::Faction& faction : index.factions.factions)
                pilot.standing[faction.nickname] = faction.legality == fl::Legality::Unlawful ? -0.9 : 0.3;
        SweepStandings(*world, pilot, cast.known, &shapes, &tally);
        for (size_t base = 0; base < index.universe.bases.size(); base += cast.step) {
            if (cast.known != nullptr && !cast.known->Base(static_cast<int>(base)))
                continue;
            pilot.base = static_cast<int>(base);
            pilot.system = index.universe.bases[base].system;
            SweepRuns(*world, &pilot, cast.known, &shapes, &tally);
        }
        PrintTally(cast.who, tally);
        CheckTally(tally);
    }
    Tally nobody;
    SweepRuns(*world, nullptr, nullptr, &shapes, &nobody);
    PrintTally("nobody, everything shown", nobody);
    CheckTally(nobody);
    shapes.Print();
    CHECK(shapes.Count() > 40);
}

// The same on the mini install, whose patrols can be made unreadable: what could not be read is not called quiet.
TEST(c3p_fable_what_the_pages_may_never_say_on_the_mini_install)
{
    World world = MiniWorld();
    const fl::Index& index = *world.index;
    Shapes shapes(index);
    for (const char* const unread : {"", "Aa01", "Bb01", "Cc01"}) {
        world.patrols = *unread != '\0' ? Unread(MiniPatrols(), unread) : MiniPatrols();
        for (const char* const save : {"log-last.fl", "log-now.fl", "new-game.fl", "four-systems.fl"}) {
            const Player player = Now(save);
            for (const bool hated : {false, true}) {
                const fl::Situation pilot = hated ? Hated(index, player.pilot, "") : player.pilot;
                for (const fl::Known* const known : {static_cast<const fl::Known*>(&player.known), static_cast<const fl::Known*>(nullptr)}) {
                    Tally tally;
                    SweepStandings(world, pilot, known, &shapes, &tally);
                    SweepRuns(world, &pilot, known, &shapes, &tally);
                    CheckTally(tally);
                    if (!tally.example.empty())
                        PrintTally((std::string(save) + (hated ? ", hated" : "") + (known == nullptr ? ", everything shown" : "") + ", unread '" + unread + "'").c_str(), tally);
                }
            }
        }
    }
    shapes.Print();
}

// A base that turns the pilot away is not named as one that buys without a word of it: that holds for "Where it
// pays" and for the runs, and has to hold for the table of fences on a good's page as well. With the real pilot and
// everything shown. (Red letters are not a word of it: what is asked for here is that the part says "turn..." or
// "hostile" somewhere, as the other two do.)
TEST(c3p_fable_a_fence_that_turns_the_pilot_away_is_said_to)
{
    const World* const world = RealWorld();
    if (world == nullptr)
        return;
    const fl::Index& index = *world->index;
    Player now, beginner;
    if (!RealPlayers(index, &now, &beginner))
        return;
    const Cast everything = {&now.pilot, nullptr, &now.known};
    const sm::Asker asker = sm::MakeAsker(index, &world->patrols, nullptr, &now.pilot);
    const sm::Offers offers = sm::FindOffers(asker);
    Stage stage(ui::DrawBlackMarket, *world, world->patrols, everything, kCommon);
    Window& window = stage.window;
    StartAnew(window);
    window.Draw();
    int shut = 0, unsaid = 0;
    for (const fl::Contraband& good : offers.goods) {
        const std::string& name = index.goodNames[static_cast<size_t>(good.good)];
        CHECK(window.Click("ui: black market: row '" + name + "'"));
        const std::string text = Flat(window.Draw());
        const size_t from = text.find("--- Fences"), to = text.find("--- What people say");
        CHECK(from != std::string::npos && to != std::string::npos && from < to);
        if (from == std::string::npos || to == std::string::npos || from >= to)
            continue;
        const std::string part = text.substr(from, to - from);
        for (const fl::Dealer& fence : sm::Fences(good)) {
            const std::string& base = index.baseNames[static_cast<size_t>(fence.base)];
            if (!Has(part, base) || sm::TakesLoad(asker, fence.base))
                continue;
            ++shut;
            if (Has(part, "turn") || Has(part, "hostile"))
                continue;
            ++unsaid;
            std::printf("    %s: %s is listed as a fence and turns the pilot away; the part says: %s\n", name.c_str(), base.c_str(), part.c_str());
        }
    }
    std::printf("    fences listed that turn the pilot away: %d; without a word of it: %d\n", shut, unsaid);
    CHECK(shut > 0);  // else this shows nothing
    CHECK_EQ(unsaid, 0);
}

// On the page itself, folded as it comes up: a bribe advised for a lawful faction says that the law still scans.
TEST(c3p_fable_a_lawful_faction_s_bribe_says_so_while_folded)
{
    const World* const world = RealWorld();
    if (world == nullptr)
        return;
    const fl::Index& index = *world->index;
    Player now, beginner;
    if (!RealPlayers(index, &now, &beginner))
        return;
    const std::vector<std::string> names = rep::NamesApart(index);
    int advised = 0, silent = 0;
    for (const bool everything : {false, true}) {
        const Cast cast = {&now.pilot, everything ? nullptr : &now.known, &now.known};
        Stage stage(ui::DrawReputation, *world, world->patrols, cast, kSmall);
        for (size_t f = 0; f < index.factions.factions.size(); ++f) {
            const rep::Page page = rep::MakePage(index, world->rules, names, now.pilot, cast.known, static_cast<int>(f));
            if (index.factions.factions[f].legality != fl::Legality::Lawful || page.bribe.state == rep::Way::State::Closed)
                continue;
            ++advised;
            stage.window.frame.shared->showFaction = static_cast<int>(f);
            const std::string text = Flat(stage.window.Draw());
            if (!Has(Said("ui: reputation: page: "), "'" + page.name + "'")) {
                std::printf("    the page did not come up for %s\n", page.name.c_str());
                ++silent;
            } else if (!Has(text, "The law still scans your hold.")) {
                std::printf("    nothing of scans on the folded page of %s: %s\n", page.name.c_str(), page.bribe.text.c_str());
                ++silent;
            }
        }
    }
    std::printf("    bribes advised for a lawful faction itself, over what is known and everything: %d; pages that say nothing of scans while folded: %d\n", advised, silent);
    CHECK(advised > 0);
    CHECK_EQ(silent, 0);
}
