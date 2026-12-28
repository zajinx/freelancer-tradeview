#include "style.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "config.h"
#include "data/game_data.h"
#include "fldata/format.h"
#include "fldata/universe.h"
#include "log.h"

namespace tv::style {
namespace {

namespace fs = std::filesystem;

ImFont* g_heading = nullptr;
ImFont* g_title = nullptr;
ImFont* g_figures = nullptr;

// Every character the game's texts are written in; the list is the data library's, where it is
// checked against the texts themselves.
static_assert(sizeof(ImWchar) == sizeof(unsigned short), "the text ranges are 16-bit characters");
const ImWchar* const kGlyphs = fl::kTextRanges;
const ImWchar kDigits[] = {'0', '9', 0};
const ImWchar kFigures[] = {' ', '9', 0};  // space ( ) % + , - . / and the digits
const ImWchar kTitleGlyphs[] = {0x0020, 0x007E, 0};

// Height of a line of text at scale 1. Agency FB is a narrow face: at 1.2 times the height of
// Segoe UI its words come out as wide as Segoe UI's, with the small letters a quarter taller.
constexpr float kSystemFontPixels = 16.0f;
constexpr float kGameFontPixels = 19.2f;
constexpr float kTitlePixels = 22.0f;
// Agency FB's figures differ in width (a 1 is half a 0), which would leave the digits of a price
// column out of line. In the figure font all of them get the room of the widest, the 0; this is
// its share of the height.
constexpr float kDigitWidth = 0.3666f;
// The regular face is drawn in thin strokes, which come out faint at these sizes: a little stronger.
constexpr float kStrength = 1.25f;

float Whole(float value)
{
    return static_cast<float>(static_cast<int>(value + 0.5f));
}

unsigned Number(const std::string& bytes, size_t at, int count)
{
    unsigned value = 0;
    for (int i = 0; i < count; ++i)
        value = (value << 8) | static_cast<unsigned char>(bytes[at + static_cast<size_t>(i)]);
    return value;
}

// The sum a TrueType file carries for each of its tables: its bytes as big-endian 32-bit numbers,
// filled up with zeros at the end, added up.
unsigned TableSum(const std::string& bytes, size_t offset, size_t length)
{
    unsigned sum = 0;
    for (size_t i = 0; i < length; ++i)
        sum += static_cast<unsigned>(static_cast<unsigned char>(bytes[offset + i])) << (24 - 8 * (i % 4));
    return sum;
}

// Whether these bytes can be handed to Dear ImGui's font reader, which trusts what it is given
// and would fault on a damaged file: it must say it is TrueType, and every table it lists must
// lie inside it and add up to the sum listed with it.
bool SoundTrueType(const std::string& bytes)
{
    if (bytes.size() < 12 || Number(bytes, 0, 4) != 0x00010000)
        return false;
    const size_t tables = Number(bytes, 4, 2);
    if (bytes.size() < 12 + tables * 16)
        return false;
    unsigned needed = 0;
    for (size_t i = 0; i < tables; ++i) {
        const size_t entry = 12 + i * 16;
        const size_t offset = Number(bytes, entry + 8, 4), length = Number(bytes, entry + 12, 4);
        if (offset > bytes.size() || length > bytes.size() - offset)
            return false;
        // (The head table holds a sum over the whole file, put in after its own was made.)
        if (std::memcmp(&bytes[entry], "head", 4) != 0 && TableSum(bytes, offset, length) != Number(bytes, entry + 4, 4))
            return false;
        for (const char* name : {"cmap", "glyf", "head", "hhea", "hmtx", "loca", "maxp"})
            needed += std::memcmp(&bytes[entry], name, 4) == 0;
    }
    return needed == 7;
}

bool ReadFont(const fs::path& path, std::string* bytes, std::string* problem)
{
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        *problem = path.u8string() + " is not there";
        return false;
    }
    bytes->assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
    if (!SoundTrueType(*bytes)) {
        *problem = path.u8string() + " is damaged or not a TrueType font";
        return false;
    }
    return true;
}

// Dear ImGui makes its own copy of the bytes.
ImFont* Add(std::string& bytes, float pixels, const ImWchar* glyphs, bool merge, float strength = 1.0f, float leastWidth = 0.0f)
{
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    config.MergeMode = merge;
    config.GlyphMinAdvanceX = leastWidth;
    config.RasterizerMultiply = strength;
    return ImGui::GetIO().Fonts->AddFontFromMemoryTTF(bytes.data(), static_cast<int>(bytes.size()), pixels, &config, glyphs);
}

fs::path SystemFontFile()
{
    wchar_t windows[MAX_PATH] = L"";
    const UINT length = GetWindowsDirectoryW(windows, MAX_PATH);
    return length > 0 && length < MAX_PATH ? fs::path(windows) / L"Fonts" / L"segoeui.ttf" : fs::path();
}

// What the game's own interface uses. DATA\FONTS\fonts.ini gives Agency FB to headings, buttons,
// item names, the map and ordinary text (and Arial Unicode MS, a 23 MB file, to lists, tooltips
// and player names). It loads Agency FB's regular and bold files; the bold is ours for headings.
bool LoadGameFonts(float scale, float* pixels, std::string* problem)
{
    const fs::path exeDir = data::GameExeFolder();
    fl::GameFiles files;
    if (exeDir.empty() || !fl::LocateGameFiles(exeDir, &files, problem)) {
        if (problem->empty())
            *problem = "the game's folder could not be found";
        return false;
    }
    std::string regular, bold;
    if (!ReadFont(files.dataDir / "FONTS" / "AGENCYR.TTF", &regular, problem) || !ReadFont(files.dataDir / "FONTS" / "AGENCYB.TTF", &bold, problem))
        return false;

    ImFontAtlas& atlas = *ImGui::GetIO().Fonts;
    *pixels = Whole(kGameFontPixels * scale);
    bool added = Add(regular, *pixels, kGlyphs, false, kStrength) != nullptr;  // the first one is the ordinary font
    // Seven of the dashes and quotes are not in Agency FB. They come from the system's font; of a
    // glyph that is there twice the first one stays.
    std::string system, ignored;
    if (added && ReadFont(SystemFontFile(), &system, &ignored))
        Add(system, *pixels, kGlyphs, true);
    if (added) {
        g_heading = Add(bold, *pixels, kGlyphs, false);
        g_title = Add(bold, Whole(kTitlePixels * scale), kTitleGlyphs, false);
        g_figures = Add(regular, *pixels, kDigits, false, kStrength, *pixels * kDigitWidth);
        added = g_heading != nullptr && g_title != nullptr && g_figures != nullptr && Add(regular, *pixels, kFigures, true, kStrength) != nullptr;
    }
    if (!added || !atlas.Build()) {
        g_heading = g_title = g_figures = nullptr;
        atlas.Clear();
        *problem = "its letters could not be drawn";
        return false;
    }
    return true;
}

}  // namespace

ImFont* HeadingFont()
{
    return g_heading;
}

ImFont* TitleFont()
{
    return g_title;
}

ImFont* FigureFont()
{
    return g_figures;
}

LoadedFont LoadFonts(float scale)
{
    LoadedFont loaded = {"Agency FB", 0.0f};
    if (g_cfg.gameFont) {
        std::string problem;
        bool ok = false;
        try {
            ok = LoadGameFonts(scale, &loaded.pixels, &problem);
        } catch (const std::exception& e) {
            problem = e.what();
        }
        if (ok)
            return loaded;
        Log("overlay: the game's font is not used (%s); the window has the system's", problem.c_str());
    }

    // A system font at the right pixel size stays sharp; the built-in bitmap font does not scale.
    ImGuiIO& io = ImGui::GetIO();
    loaded = {"Segoe UI", Whole(kSystemFontPixels * scale)};
    const fs::path file = SystemFontFile();
    if (GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES &&
        io.Fonts->AddFontFromFileTTF(file.u8string().c_str(), loaded.pixels, nullptr, kGlyphs) != nullptr)
        return loaded;
    io.Fonts->AddFontDefault();
    io.FontGlobalScale = scale;
    loaded.name = "built-in";
    return loaded;
}

void Apply(float scale)
{
    ImGui::StyleColorsDark();  // for whatever a later version of Dear ImGui adds and is not named below
    ImGuiStyle& style = ImGui::GetStyle();

    // --- shapes: square corners, thin frames ----------------------------------------------------
    style.WindowRounding = style.ChildRounding = style.PopupRounding = style.FrameRounding = 0.0f;
    style.ScrollbarRounding = style.GrabRounding = style.TabRounding = 0.0f;
    style.WindowBorderSize = style.ChildBorderSize = style.PopupBorderSize = style.FrameBorderSize = 1.0f;
    style.TabBorderSize = 0.0f;
    style.TabBarBorderSize = 1.0f;
    style.TabBarOverlineSize = 2.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.SeparatorTextPadding = ImVec2(0.0f, 3.0f);
    style.WindowPadding = ImVec2(8.0f, 8.0f);
    style.FramePadding = ImVec2(6.0f, 2.0f);
    style.ItemSpacing = ImVec2(8.0f, 5.0f);
    style.ItemInnerSpacing = ImVec2(6.0f, 4.0f);
    style.CellPadding = ImVec2(4.0f, 2.0f);
    style.ScrollbarSize = 12.0f;
    style.ScaleAllSizes(scale);

    // --- colours: dark navy panels, steel-blue frames --------------------------------------------
    const ImVec4 none = Rgb(0, 0, 0, 0.0f);
    const ImVec4 frame = Rgb(58, 104, 138, 0.80f), faintFrame = Rgb(40, 76, 104, 0.60f);
    const ImVec4 lit = Rgb(44, 108, 146), pressed = Rgb(70, 148, 190);

    ImVec4* const colours = style.Colors;
    colours[ImGuiCol_Text] = Text;
    colours[ImGuiCol_TextDisabled] = Dim;
    colours[ImGuiCol_TextLink] = Bright;
    colours[ImGuiCol_TextSelectedBg] = Rgb(60, 130, 176, 0.55f);

    colours[ImGuiCol_WindowBg] = Rgb(5, 15, 28, 0.95f);
    colours[ImGuiCol_ChildBg] = none;
    colours[ImGuiCol_PopupBg] = Rgb(8, 24, 42, 0.97f);
    colours[ImGuiCol_Border] = frame;
    colours[ImGuiCol_BorderShadow] = none;
    colours[ImGuiCol_TitleBg] = Rgb(14, 44, 70, 0.97f);
    colours[ImGuiCol_TitleBgActive] = Rgb(14, 44, 70, 0.97f);
    colours[ImGuiCol_TitleBgCollapsed] = Rgb(14, 44, 70, 0.97f);
    colours[ImGuiCol_MenuBarBg] = Rgb(10, 32, 52);

    colours[ImGuiCol_FrameBg] = Rgb(12, 34, 54);
    colours[ImGuiCol_FrameBgHovered] = Rgb(22, 62, 92);
    colours[ImGuiCol_FrameBgActive] = Rgb(28, 78, 112);
    colours[ImGuiCol_Button] = Rgb(18, 54, 82);
    colours[ImGuiCol_ButtonHovered] = lit;
    colours[ImGuiCol_ButtonActive] = pressed;
    colours[ImGuiCol_CheckMark] = Accent;
    colours[ImGuiCol_SliderGrab] = Rgb(84, 150, 188);
    colours[ImGuiCol_SliderGrabActive] = Accent;

    // Selected rows and fold-out headings; under the pointer they light up towards white.
    colours[ImGuiCol_Header] = Rgb(44, 108, 146, 0.45f);
    colours[ImGuiCol_HeaderHovered] = Rgb(150, 220, 250, 0.26f);
    colours[ImGuiCol_HeaderActive] = Rgb(150, 220, 250, 0.40f);

    colours[ImGuiCol_Tab] = colours[ImGuiCol_TabDimmed] = Rgb(12, 34, 54);
    colours[ImGuiCol_TabHovered] = lit;
    colours[ImGuiCol_TabSelected] = colours[ImGuiCol_TabDimmedSelected] = Rgb(24, 70, 104);
    colours[ImGuiCol_TabSelectedOverline] = colours[ImGuiCol_TabDimmedSelectedOverline] = Accent;

    colours[ImGuiCol_TableHeaderBg] = Rgb(16, 48, 74);
    colours[ImGuiCol_TableBorderStrong] = frame;
    colours[ImGuiCol_TableBorderLight] = faintFrame;
    colours[ImGuiCol_TableRowBg] = none;
    colours[ImGuiCol_TableRowBgAlt] = Rgb(120, 190, 230, 0.05f);

    colours[ImGuiCol_ScrollbarBg] = Rgb(3, 10, 20, 0.60f);
    colours[ImGuiCol_ScrollbarGrab] = Rgb(40, 84, 116);
    colours[ImGuiCol_ScrollbarGrabHovered] = Rgb(84, 150, 188);
    colours[ImGuiCol_ScrollbarGrabActive] = Text;
    colours[ImGuiCol_Separator] = frame;
    colours[ImGuiCol_SeparatorHovered] = colours[ImGuiCol_SeparatorActive] = Text;
    colours[ImGuiCol_ResizeGrip] = Rgb(40, 76, 104, 0.35f);
    colours[ImGuiCol_ResizeGripHovered] = colours[ImGuiCol_ResizeGripActive] = Text;

    colours[ImGuiCol_PlotLines] = colours[ImGuiCol_PlotHistogram] = Text;
    colours[ImGuiCol_PlotLinesHovered] = colours[ImGuiCol_PlotHistogramHovered] = Accent;
    colours[ImGuiCol_DragDropTarget] = Accent;
    colours[ImGuiCol_NavCursor] = Text;
    colours[ImGuiCol_NavWindowingHighlight] = Text;
    colours[ImGuiCol_NavWindowingDimBg] = colours[ImGuiCol_ModalWindowDimBg] = Rgb(2, 8, 16, 0.60f);
}

}  // namespace tv::style
