// The tabs' icons and how the tabs share their bar (src/plugin/ui/tab_icons.h). The icons are drawn
// through Dear ImGui as in the window and turned into pixels here, without a graphics device. That also
// makes the sheets to judge them by, in build\x86\test-results\tab-icons: all nine at four sizes, each
// with its name beside it, in the system's font and (with -GameDir) in the game's.
#include "testing.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "fulldata.h"
#include "imgui.h"
#include "plugin/render/style.h"
#include "plugin/ui/tab_icons.h"

// GDI+ (used only to write PNG files) expects the min/max macros that NOMINMAX removes.
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#include <objidl.h>
#include <gdiplus.h>

// Dear ImGui's assertions (tv_imconfig.h) are failures here.
extern "C" void TvImGuiAssertFail(const char* expression, const char* file, int line) { testing::Fail(file, line, expression); }

namespace {

namespace ui = tv::ui;
namespace style = tv::style;

const char* const kNames[] = {"Trade Routes", "Stations", "Items", "Map", "Reputation", "Black Market", "Log", "Market", "Diagnostics"};
constexpr int kTabs = ui::kTabDiagnostics + 1;
static_assert(sizeof(kNames) / sizeof(kNames[0]) == kTabs, "one name for each tab");

// --- drawing without a graphics device -------------------------------------------------------------

struct Picture {
    int width = 0, height = 0;
    std::vector<ImVec4> pixels;
    const ImVec4& At(int x, int y) const { return pixels[static_cast<size_t>(y) * width + x]; }
};

// What the letters' texture holds at a place, between its pixels mixed as the graphics card mixes them.
float Sample(const unsigned char* texture, int width, int height, double u, double v)
{
    const double x = u * width - 0.5, y = v * height - 0.5;
    const int left = static_cast<int>(std::floor(x)), top = static_cast<int>(std::floor(y));
    const double dx = x - left, dy = y - top;
    const auto at = [&](int column, int row) {
        column = std::max(0, std::min(width - 1, column));
        row = std::max(0, std::min(height - 1, row));
        return texture[static_cast<size_t>(row) * width + column] / 255.0;
    };
    return static_cast<float>((at(left, top) * (1 - dx) + at(left + 1, top) * dx) * (1 - dy) + (at(left, top + 1) * (1 - dx) + at(left + 1, top + 1) * dx) * dy);
}

double Cross(const ImVec2& a, const ImVec2& b, double x, double y)
{
    return (static_cast<double>(b.x) - a.x) * (y - a.y) - (static_cast<double>(b.y) - a.y) * (x - a.x);
}

// A pixel whose middle lies on the edge between two triangles belongs to one of them.
bool Inside(double side, const ImVec2& a, const ImVec2& b)
{
    return side > 0.0 || (side == 0.0 && (b.y < a.y || (b.y == a.y && b.x > a.x)));
}

void DrawTriangle(ImDrawVert a, ImDrawVert b, ImDrawVert c, const ImVec4& clip, const unsigned char* texture, int textureWidth, int textureHeight, Picture* out)
{
    double area = Cross(a.pos, b.pos, c.pos.x, c.pos.y);
    if (area == 0.0)
        return;
    if (area < 0.0) {
        std::swap(b, c);
        area = -area;
    }
    const int left = std::max({0, static_cast<int>(clip.x), static_cast<int>(std::floor(std::min({a.pos.x, b.pos.x, c.pos.x})))});
    const int top = std::max({0, static_cast<int>(clip.y), static_cast<int>(std::floor(std::min({a.pos.y, b.pos.y, c.pos.y})))});
    const int right = std::min({out->width, static_cast<int>(clip.z), static_cast<int>(std::ceil(std::max({a.pos.x, b.pos.x, c.pos.x}))) + 1});
    const int bottom = std::min({out->height, static_cast<int>(clip.w), static_cast<int>(std::ceil(std::max({a.pos.y, b.pos.y, c.pos.y}))) + 1});
    const ImVec4 ca = ImGui::ColorConvertU32ToFloat4(a.col), cb = ImGui::ColorConvertU32ToFloat4(b.col), cc = ImGui::ColorConvertU32ToFloat4(c.col);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const double px = x + 0.5, py = y + 0.5;
            const double wa = Cross(b.pos, c.pos, px, py), wb = Cross(c.pos, a.pos, px, py), wc = Cross(a.pos, b.pos, px, py);
            if (!Inside(wa, b.pos, c.pos) || !Inside(wb, c.pos, a.pos) || !Inside(wc, a.pos, b.pos))
                continue;
            const auto mix = [&](double va, double vb, double vc) { return (va * wa + vb * wb + vc * wc) / area; };
            const float alpha = static_cast<float>(mix(ca.w, cb.w, cc.w)) *
                                Sample(texture, textureWidth, textureHeight, mix(a.uv.x, b.uv.x, c.uv.x), mix(a.uv.y, b.uv.y, c.uv.y));
            ImVec4& pixel = out->pixels[static_cast<size_t>(y) * out->width + x];
            pixel.x += (static_cast<float>(mix(ca.x, cb.x, cc.x)) - pixel.x) * alpha;
            pixel.y += (static_cast<float>(mix(ca.y, cb.y, cc.y)) - pixel.y) * alpha;
            pixel.z += (static_cast<float>(mix(ca.z, cb.z, cc.z)) - pixel.z) * alpha;
        }
    }
}

// Dear ImGui with these letters, for as long as it lives.
class Drawing {
public:
    explicit Drawing(const std::filesystem::path& font = std::filesystem::path(), const std::vector<float>& sizes = {})
    {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.LogFilename = nullptr;
        for (const float size : sizes)
            fonts.push_back(io.Fonts->AddFontFromFileTTF(font.u8string().c_str(), size));
        if (sizes.empty())
            io.Fonts->AddFontDefault();
        io.Fonts->GetTexDataAsAlpha8(&m_texture, &m_width, &m_height);
        io.Fonts->SetTexID(1);
    }
    ~Drawing() { ImGui::DestroyContext(); }
    Drawing(const Drawing&) = delete;
    Drawing& operator=(const Drawing&) = delete;

    template <class Draw>
    Picture Make(int width, int height, ImVec4 ground, Draw draw)
    {
        ImGui::GetIO().DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
        ImGui::NewFrame();
        draw(ImGui::GetBackgroundDrawList());
        ImGui::Render();
        Picture picture;
        picture.width = width;
        picture.height = height;
        picture.pixels.assign(static_cast<size_t>(width) * height, ground);
        for (const ImDrawList* list : ImGui::GetDrawData()->CmdLists)
            for (const ImDrawCmd& command : list->CmdBuffer)
                for (unsigned i = 0; i + 2 < command.ElemCount; i += 3) {
                    const auto corner = [&](unsigned n) { return list->VtxBuffer[static_cast<int>(command.VtxOffset + list->IdxBuffer[static_cast<int>(command.IdxOffset + i + n)])]; };
                    DrawTriangle(corner(0), corner(1), corner(2), command.ClipRect, m_texture, m_width, m_height, &picture);
                }
        return picture;
    }

    std::vector<ImFont*> fonts;

private:
    unsigned char* m_texture = nullptr;
    int m_width = 0, m_height = 0;
};

// --- one icon ---------------------------------------------------------------------------------------

constexpr int kMargin = 4;  // around the icon's box, to see whether anything lands outside

// How strongly each pixel is drawn, 0 to 1, in the box and the margin around it.
struct Ink {
    int side = 0;
    std::vector<float> strength;
    float At(int x, int y) const { return strength[static_cast<size_t>(y + kMargin) * (side + 2 * kMargin) + (x + kMargin)]; }  // 0, 0 is the box's corner
    float Total() const
    {
        float sum = 0.0f;
        for (const float one : strength)
            sum += one;
        return sum;
    }
};

Ink Draw(Drawing& drawing, int tab, int side)
{
    const int all = side + 2 * kMargin;
    const Picture picture = drawing.Make(all, all, ImVec4(0, 0, 0, 1), [&](ImDrawList* canvas) {
        ui::DrawTabIcon(canvas, tab, ImVec2(static_cast<float>(kMargin), static_cast<float>(kMargin)), static_cast<float>(side), IM_COL32_WHITE);
    });
    Ink ink;
    ink.side = side;
    for (const ImVec4& pixel : picture.pixels)
        ink.strength.push_back(pixel.x);
    return ink;
}

constexpr int kSmallest = 12, kLargest = 48;  // sides looked at, one by one

std::string Which(int tab, int side) { return std::string(kNames[tab]) + " at " + std::to_string(side) + " pixels"; }

void Expect(bool ok, int line, const std::string& what)
{
    ++testing::g_checks;
    if (!ok)
        testing::Fail(__FILE__, line, what);
}

// --- the bar ----------------------------------------------------------------------------------------

// Nine names about as wide as the real ones in the system's font, and the measures that go with it.
const float kWidths[kTabs] = {76, 48, 33, 25, 62, 77, 21, 37, 63};
constexpr float kLongest = 77, kAllWidths = 442;
ui::TabMeasures Usual()
{
    ui::TabMeasures usual;
    usual.icon = 13;
    usual.gap = 5;
    usual.around = usual.between = 6;
    usual.least = 3;
    return usual;
}
constexpr float kSpaces = 3 * kTabs - 1;               // two around each tab, one between two of them
constexpr float kFull = kAllWidths + (13 + 5) * kTabs;  // icons and names, without any room around them

}  // namespace

TEST(TabIcons_each_is_drawn_and_stays_inside_its_box)
{
    Drawing drawing;
    for (int side = kSmallest; side <= kLargest; ++side)
        for (int tab = 0; tab < kTabs; ++tab) {
            const Ink ink = Draw(drawing, tab, side);
            float outside = 0.0f, inside = 0.0f;
            int left = side, right = -1, top = side, bottom = -1;
            for (int y = -kMargin; y < side + kMargin; ++y)
                for (int x = -kMargin; x < side + kMargin; ++x) {
                    const bool in = x >= 0 && y >= 0 && x < side && y < side;
                    (in ? inside : outside) += ink.At(x, y);
                    if (in && ink.At(x, y) > 0.5f) {
                        left = std::min(left, x);
                        right = std::max(right, x);
                        top = std::min(top, y);
                        bottom = std::max(bottom, y);
                    }
                }
            Expect(outside < 0.02f, __LINE__, Which(tab, side) + " reaches outside its box");
            Expect(inside > 0.1f * static_cast<float>(side * side) && inside < 0.6f * static_cast<float>(side * side), __LINE__,
                   Which(tab, side) + " covers " + std::to_string(inside / static_cast<float>(side * side)) + " of its box");
            Expect(right - left >= side * 3 / 4 && bottom - top >= side * 2 / 5, __LINE__, Which(tab, side) + " does not fill its box");
        }
}

// Lines on whole pixels: what is made of level and upright lines alone is there in full or not at all, in
// every pixel. The others have slanted lines too, whose edges are soft (the pulse is little else).
TEST(TabIcons_lines_fill_whole_pixels)
{
    Drawing drawing;
    for (int side = kSmallest; side <= kLargest; ++side)
        for (int tab = 0; tab < kTabs; ++tab) {
            const Ink ink = Draw(drawing, tab, side);
            int drawn = 0, full = 0;
            for (const float strength : ink.strength) {
                drawn += strength > 0.02f;
                full += strength > 0.98f;
            }
            const bool straight = tab == ui::kTabStations || tab == ui::kTabLog;
            Expect(drawn > 0 && (straight ? full == drawn : full * 6 >= drawn), __LINE__,
                   Which(tab, side) + ": " + std::to_string(full) + " of " + std::to_string(drawn) + " pixels are drawn in full");
        }
}

// Rounding to whole pixels must not make one side of an even shape larger than the other.
TEST(TabIcons_even_shapes_stay_even)
{
    Drawing drawing;
    for (int side = kSmallest; side <= kLargest; ++side)
        for (const int tab : {ui::kTabRoutes, ui::kTabStations, ui::kTabItems, ui::kTabReputation, ui::kTabBlackMarket}) {
            const Ink ink = Draw(drawing, tab, side);
            // The box can be a pixel larger than what is drawn, at the right and at the bottom.
            int width = 0, height = 0;
            for (int y = 0; y < side; ++y)
                for (int x = 0; x < side; ++x)
                    if (ink.At(x, y) > 0.02f) {
                        width = std::max(width, x + 1);
                        height = std::max(height, y + 1);
                    }
            float worst = ink.Total() > 0.0f ? 0.0f : 1.0f;
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                    worst = std::max(worst, std::fabs(ink.At(x, y) - ink.At(width - 1 - x, tab == ui::kTabRoutes ? height - 1 - y : y)));
            Expect(worst < 0.1f, __LINE__, Which(tab, side) + " is not the same on both sides (" + std::to_string(worst) + ")");
        }
}

TEST(TabIcons_no_two_look_alike)
{
    Drawing drawing;
    for (const int side : {12, 13, 15, 16, 24}) {
        std::vector<Ink> all;
        for (int tab = 0; tab < kTabs; ++tab)
            all.push_back(Draw(drawing, tab, side));
        for (int a = 0; a < kTabs; ++a)
            for (int b = a + 1; b < kTabs; ++b) {
                float apart = 0.0f;
                for (size_t i = 0; i < all[a].strength.size(); ++i)
                    apart += std::fabs(all[a].strength[i] - all[b].strength[i]);
                Expect(apart > 0.5f * std::max(all[a].Total(), all[b].Total()) && apart > 0.0f, __LINE__, Which(a, side) + " is much like " + kNames[b]);
            }
    }
}

TEST(TabIcons_take_the_colour_they_are_given)
{
    Drawing drawing;
    const ImVec4 ground = style::Rgb(12, 34, 54), colour = style::Accent;
    const Picture picture = drawing.Make(13, 13, ground, [&](ImDrawList* canvas) {
        ui::DrawTabIcon(canvas, ui::kTabLog, ImVec2(0, 0), 13.0f, ImGui::GetColorU32(colour));
    });
    int drawn = 0;
    for (const ImVec4& pixel : picture.pixels) {
        const bool plain = std::fabs(pixel.x - ground.x) + std::fabs(pixel.y - ground.y) + std::fabs(pixel.z - ground.z) < 0.01f;
        const bool inked = std::fabs(pixel.x - colour.x) + std::fabs(pixel.y - colour.y) + std::fabs(pixel.z - colour.z) < 0.01f;
        CHECK(plain || inked);
        drawn += inked;
    }
    CHECK(drawn > 30);
}

TEST(TabBar_every_tab_has_its_name_where_there_is_room)
{
    const float usual = kFull + kSpaces * 6;
    for (const float room : {usual, usual + 1, 2000.0f}) {
        const ui::TabFit fit = ui::FitTabBar(kWidths, kTabs, room, Usual());
        CHECK(fit.fits && fit.named);
        CHECK_EQ(fit.around, 6.0f);
        CHECK_EQ(fit.between, 6.0f);
        CHECK_EQ(fit.taken, usual);
        CHECK_EQ(fit.beside, 0.0f);  // the page's name is in its tab, and not written a second time
    }
}

TEST(TabBar_moves_closer_together_before_the_names_go)
{
    ui::TabFit fit = ui::FitTabBar(kWidths, kTabs, kFull + kSpaces * 6 - 1, Usual());
    CHECK(fit.fits && fit.named);
    CHECK_EQ(fit.around, 5.0f);
    fit = ui::FitTabBar(kWidths, kTabs, kFull + kSpaces * 3, Usual());
    CHECK(fit.fits && fit.named);
    CHECK_EQ(fit.around, 3.0f);
    CHECK_EQ(fit.taken, kFull + kSpaces * 3);
}

// One pixel less, and no tab has its name any more, the one that is up included: it would push those after
// it aside each time another comes up. The usual room is back, and the page's name goes beside the tabs.
TEST(TabBar_then_no_tab_keeps_its_name)
{
    const float room = kFull + kSpaces * 3 - 1;
    const ui::TabFit fit = ui::FitTabBar(kWidths, kTabs, room, Usual());
    CHECK(fit.fits && !fit.named);
    CHECK_EQ(fit.around, 6.0f);
    CHECK_EQ(fit.between, 6.0f);
    CHECK_EQ(fit.taken, 13.0f * kTabs + kSpaces * 6);
    CHECK_EQ(fit.beside, room - fit.taken - fit.apart);
    CHECK(fit.apart >= fit.around + fit.between);  // it is not taken for the next tab
}

// 640 x 480: the bar is 532 pixels wide there, and the names alone all but fill it.
TEST(TabBar_in_a_640_by_480_window)
{
    const ui::TabFit fit = ui::FitTabBar(kWidths, kTabs, 532, Usual());
    CHECK(fit.fits && !fit.named);
    CHECK_EQ(fit.around, 6.0f);
    CHECK_EQ(fit.taken, 13.0f * kTabs + kSpaces * 6);
    CHECK(fit.beside >= kLongest);
}

// From far too narrow to far too wide.
TEST(TabBar_holds_for_every_width)
{
    bool namedBefore = false;
    for (int room = 20; room <= 1200; ++room) {
        const ui::TabFit fit = ui::FitTabBar(kWidths, kTabs, static_cast<float>(room), Usual());
        CHECK(fit.named || !namedBefore);  // names that are there in a narrow bar are there in a wider one
        namedBefore = fit.named;
        float taken = 13.0f * kTabs + fit.around * 2 * kTabs + fit.between * (kTabs - 1);
        for (int i = 0; i < kTabs; ++i)
            taken += fit.named ? 5 + kWidths[i] : 0;
        CHECK_EQ(fit.taken, taken);
        CHECK_EQ(fit.fits, taken <= static_cast<float>(room));
        CHECK(fit.fits || !fit.named);                   // a name is never what makes them too wide
        CHECK(fit.fits || room < 13 * kTabs + kSpaces);  // only where the icons alone, a pixel apart, are too wide
        // The page's name has room beside them for as long as they can move closer together for it.
        CHECK(fit.named || fit.beside >= kLongest || fit.around == 1.0f);
        CHECK(fit.beside >= 0.0f && (fit.beside == 0.0f || fit.taken + fit.apart + fit.beside == static_cast<float>(room)));
        CHECK(fit.around >= 1.0f && fit.around <= 6.0f && fit.around == std::floor(fit.around) && fit.between == std::floor(fit.between));
    }
    CHECK(namedBefore);
}

// Without the Diagnostics tab, as a player has it.
TEST(TabBar_with_eight_tabs)
{
    const float full = kFull - 63 - 18;
    CHECK(ui::FitTabBar(kWidths, 8, full + 23 * 6, Usual()).named);
    CHECK_EQ(ui::FitTabBar(kWidths, 8, full + 23 * 6, Usual()).around, 6.0f);
    CHECK(!ui::FitTabBar(kWidths, 8, full + 23 * 3 - 1, Usual()).named);
    CHECK(kLongest == *std::max_element(kWidths, kWidths + kTabs));
}

// --- the sheets -------------------------------------------------------------------------------------

namespace {

bool SavePng(const Picture& picture, int zoom, const std::filesystem::path& path)
{
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return false;
    bool saved = false;
    {
        const int width = picture.width * zoom, height = picture.height * zoom;
        std::vector<DWORD> pixels(static_cast<size_t>(width) * height);
        const auto part = [](float value) { return static_cast<DWORD>(std::max(0.0f, std::min(1.0f, value)) * 255.0f + 0.5f); };
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x) {
                const ImVec4& pixel = picture.At(x / zoom, y / zoom);
                pixels[static_cast<size_t>(y) * width + x] = 0xFF000000 | (part(pixel.x) << 16) | (part(pixel.y) << 8) | part(pixel.z);
            }
        Gdiplus::Bitmap bitmap(width, height, width * 4, PixelFormat32bppRGB, reinterpret_cast<BYTE*>(pixels.data()));
        CLSID png;
        saved = SUCCEEDED(CLSIDFromString(L"{557CF406-1A04-11D3-9A73-0000F81EF32E}", &png)) && bitmap.Save(path.c_str(), &png, nullptr) == Gdiplus::Ok;
    }
    Gdiplus::GdiplusShutdown(token);
    return saved;
}

// All nine at 12, 16, 24 and 32 pixels with their names beside them, each name in letters of the size
// that goes with its icon. Left as a tab that is not up, right as the one that is.
void MakeSheet(const char* name, const std::filesystem::path& font, float lettersPerIcon)
{
    const std::vector<int> sides = {12, 16, 24, 32};
    std::vector<float> letters;
    for (const int side : sides)
        letters.push_back(std::floor(static_cast<float>(side) * lettersPerIcon + 0.5f));
    Drawing drawing(font, letters);
    const int columns[] = {8, 118, 256, 448, 700};  // where each size begins, and where the half ends
    constexpr int kRow = 44;
    const Picture sheet = drawing.Make(columns[4] * 2, kRow * kTabs, style::Rgb(12, 34, 54), [&](ImDrawList* canvas) {
        canvas->AddRectFilled(ImVec2(static_cast<float>(columns[4]), 0), ImVec2(static_cast<float>(columns[4] * 2), static_cast<float>(kRow * kTabs)),
                              ImGui::GetColorU32(style::Rgb(24, 70, 104)));  // the two tabs' colours in style.cpp
        for (int up = 0; up < 2; ++up)
            for (int tab = 0; tab < kTabs; ++tab)
                for (size_t i = 0; i < sides.size(); ++i) {
                    const float side = static_cast<float>(sides[i]), x = static_cast<float>(columns[i] + up * columns[4]), middle = static_cast<float>(tab * kRow + kRow / 2);
                    const ImU32 colour = ImGui::GetColorU32(up != 0 ? style::Accent : style::Text);
                    ui::DrawTabIcon(canvas, tab, ImVec2(x, middle - side / 2), side, colour);
                    canvas->AddText(drawing.fonts[i], letters[i], ImVec2(x + side + std::floor(side * 0.4f), middle - std::floor(letters[i] / 2)), colour, kNames[tab]);
                }
    });
    const std::filesystem::path folder = std::filesystem::path(TV_TAB_ICON_SHEETS).make_preferred();
    std::error_code ignored;
    std::filesystem::create_directories(folder, ignored);
    CHECK(SavePng(sheet, 1, folder / (std::string("sheet-") + name + ".png")));
    CHECK(SavePng(sheet, 3, folder / (std::string("sheet-") + name + "-enlarged.png")));
    std::printf("    %s\n", (folder / (std::string("sheet-") + name + ".png")).u8string().c_str());
}

}  // namespace

TEST(TabIcons_sheet_in_the_plain_look)
{
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    MakeSheet("plain-look", std::filesystem::path(windows) / "Fonts" / "segoeui.ttf", 1.25f);
}

TEST(TabIcons_sheet_in_the_games_look)
{
    const std::string install = fulldata::Variable("FLHDE_DIR");
    if (install.empty()) {
        testing::Skip("FLHDE_DIR is not set");
        return;
    }
    MakeSheet("game-look", std::filesystem::path(install) / "DATA" / "FONTS" / "AGENCYR.TTF", 1.25f);
}

// --- a page that is switched off --------------------------------------------------------------------

namespace {

// Red is the icon, green the padlock.
Picture DrawLocked(Drawing& drawing, int tab, int side)
{
    const int all = side + 2 * kMargin;
    return drawing.Make(all, all, ImVec4(0, 0, 0, 1), [&](ImDrawList* canvas) {
        ui::DrawLockedTabIcon(canvas, tab, ImVec2(static_cast<float>(kMargin), static_cast<float>(kMargin)), static_cast<float>(side), IM_COL32(255, 0, 0, 255), IM_COL32(0, 255, 0, 255));
    });
}

}  // namespace

// The padlock is there in full pixels, in the lower right corner, clear of the icon, and what is left of the icon is the
// icon as it always is, enough of it to be told from the others.
TEST(TabIcons_a_locked_one_has_a_padlock_in_its_corner)
{
    Drawing drawing;
    for (int side = kSmallest; side <= kLargest; ++side)
        for (int tab = 0; tab < kTabs; ++tab) {
            const Picture picture = DrawLocked(drawing, tab, side);
            const Ink whole = Draw(drawing, tab, side);
            float outside = 0.0f, lock = 0.0f, icon = 0.0f;
            int mixed = 0, touching = 0, changed = 0, soft = 0, left = side, top = side, right = -1, bottom = -1;
            const auto at = [&](int x, int y) { return picture.At(x + kMargin, y + kMargin); };
            for (int y = -kMargin; y < side + kMargin; ++y)
                for (int x = -kMargin; x < side + kMargin; ++x) {
                    const ImVec4 pixel = at(x, y);
                    if (x < 0 || y < 0 || x >= side || y >= side) {
                        outside += pixel.x + pixel.y;
                        continue;
                    }
                    lock += pixel.y;
                    icon += pixel.x;
                    mixed += pixel.x > 0.02f && pixel.y > 0.02f;
                    changed += pixel.x > 0.02f && std::fabs(pixel.x - whole.At(x, y)) > 0.02f;
                    if (pixel.y <= 0.02f)
                        continue;
                    soft += pixel.y < 0.98f;
                    left = std::min(left, x);
                    top = std::min(top, y);
                    right = std::max(right, x);
                    bottom = std::max(bottom, y);
                    for (const auto& [dx, dy] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}})
                        touching += at(x + dx, y + dy).x > 0.02f;
                }
            Expect(outside < 0.02f, __LINE__, Which(tab, side) + ": the padlock reaches outside the box");
            Expect(right == side - 1 && bottom == side - 1 && left >= side / 4 && top >= side / 5, __LINE__,
                   Which(tab, side) + ": the padlock is from " + std::to_string(left) + ", " + std::to_string(top) + " to " + std::to_string(right) + ", " + std::to_string(bottom));
            Expect(soft == 0 && lock > 25.0f, __LINE__, Which(tab, side) + ": " + std::to_string(soft) + " pixels of the padlock are not drawn in full");
            Expect(mixed == 0 && touching == 0, __LINE__, Which(tab, side) + ": the padlock touches the icon");
            Expect(changed == 0 && icon > 0.3f * whole.Total(), __LINE__, Which(tab, side) + ": of the icon there is left " + std::to_string(icon / whole.Total()));
        }
}

TEST(TabIcons_sheet_of_the_locked_ones)
{
    wchar_t windows[MAX_PATH] = L"";
    GetWindowsDirectoryW(windows, MAX_PATH);
    const std::vector<int> sides = {13, 16, 20, 24, 32};
    std::vector<float> letters;
    for (const int side : sides)
        letters.push_back(std::floor(static_cast<float>(side) * 1.25f + 0.5f));
    Drawing drawing(std::filesystem::path(windows) / "Fonts" / "segoeui.ttf", letters);
    const int columns[] = {8, 128, 270, 440, 640, 890};
    constexpr int kRow = 44;
    // Left the page is on, in the middle it is off, right it is off and the one that is up.
    const Picture sheet = drawing.Make(columns[5] * 3, kRow * kTabs, style::Rgb(12, 34, 54), [&](ImDrawList* canvas) {
        canvas->AddRectFilled(ImVec2(static_cast<float>(columns[5] * 2), 0), ImVec2(static_cast<float>(columns[5] * 3), static_cast<float>(kRow * kTabs)), ImGui::GetColorU32(style::Rgb(24, 70, 104)));
        for (int look = 0; look < 3; ++look)
            for (int tab = 0; tab < kTabs; ++tab)
                for (size_t i = 0; i < sides.size(); ++i) {
                    const float side = static_cast<float>(sides[i]), x = static_cast<float>(columns[i] + look * columns[5]), middle = static_cast<float>(tab * kRow + kRow / 2);
                    const ImU32 colour = ImGui::GetColorU32(look == 0 ? style::Text : look == 1 ? style::Off : style::Accent);
                    const ImVec2 corner(x, middle - std::floor(side / 2));
                    if (look == 0)
                        ui::DrawTabIcon(canvas, tab, corner, side, colour);
                    else
                        ui::DrawLockedTabIcon(canvas, tab, corner, side, colour, look == 1 ? ImGui::GetColorU32(style::Text) : colour);
                    canvas->AddText(drawing.fonts[i], letters[i], ImVec2(x + side + std::floor(side * 0.4f), middle - std::floor(letters[i] / 2)), colour, kNames[tab]);
                }
    });
    const std::filesystem::path folder = std::filesystem::path(TV_TAB_ICON_SHEETS).make_preferred();
    std::error_code ignored;
    std::filesystem::create_directories(folder, ignored);
    CHECK(SavePng(sheet, 1, folder / "sheet-locked.png"));
    CHECK(SavePng(sheet, 2, folder / "sheet-locked-enlarged.png"));
}
