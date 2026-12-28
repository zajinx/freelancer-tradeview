#include "icons.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <vector>

#include "data/game_data.h"
#include "imgui_impl_dx8.h"
#include "log.h"

namespace tv::icons {
namespace {

constexpr int kLargeSide = 64;        // the size the game's own icons come in
constexpr int kMaxTextureSide = 2048;

// Many pictures on one texture, in a grid. Every picture has one more pixel of its own edge all
// round it, so that filtering never reaches into a neighbour.
struct Sheet {
    ImTextureID texture = 0;
    int cell = 0;  // side of one picture
    int columns = 0;
    int width = 0, height = 0;
};

Sheet g_rows, g_large;
const data::IconSet* g_set = nullptr;  // what the sheets were made from
bool g_failed = false;
ImTextureID g_map = 0;
bool g_mapSettled = false;  // made, or known not to be there to make
bool MakeSheet(const data::IconSet& set, int cell, Sheet* sheet)
{
    const int count = static_cast<int>(set.pictures.size());
    const int step = cell + 2;
    int width = 64;
    while (width < kMaxTextureSide && (width / step) * (width / step) < count)
        width *= 2;
    const int columns = width / step;
    if (columns == 0)
        return false;
    const int rows = (count + columns - 1) / columns;
    int height = 64;
    while (height < rows * step)
        height *= 2;
    if (height > kMaxTextureSide)
        return false;

    std::vector<unsigned char> pixels(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0);
    for (int i = 0; i < count; ++i) {
        const fl::Image scaled = fl::Resized(set.pictures[static_cast<size_t>(i)], cell, cell);
        if (scaled.rgba.empty())
            continue;
        const int left = (i % columns) * step, top = (i / columns) * step;
        for (int y = 0; y < step; ++y) {
            const int sourceY = std::clamp(y - 1, 0, cell - 1);
            for (int x = 0; x < step; ++x) {
                const int sourceX = std::clamp(x - 1, 0, cell - 1);
                std::memcpy(&pixels[(static_cast<size_t>(top + y) * static_cast<size_t>(width) + static_cast<size_t>(left + x)) * 4],
                            scaled.At(sourceX, sourceY), 4);
            }
        }
    }
    sheet->texture = ImGui_ImplDX8_CreateTexture(pixels.data(), width, height);
    sheet->cell = cell;
    sheet->columns = columns;
    sheet->width = width;
    sheet->height = height;
    return sheet->texture != 0;
}

void Drop()
{
    ImGui_ImplDX8_DestroyTexture(g_rows.texture);
    ImGui_ImplDX8_DestroyTexture(g_large.texture);
    g_rows = Sheet();
    g_large = Sheet();
    g_set = nullptr;
}

}  // namespace

float RowSize(float lineHeight)
{
    const data::IconSet* set = data::GetIcons();
    if (g_failed || (set != nullptr && set->pictures.empty()))
        return 0.0f;
    return std::floor(lineHeight * 1.75f + 0.5f);
}

void Prepare(float rowSize)
{
    const data::IconSet* set = data::GetIcons();
    if (g_failed || set == nullptr || set->pictures.empty() || rowSize < 1.0f)
        return;
    // A row taller than the icons themselves gets them at their own size, stretched in drawing.
    const int cell = std::clamp(static_cast<int>(rowSize), 8, kLargeSide);
    if (g_set == set && g_rows.texture != 0 && g_rows.cell == cell)
        return;

    Drop();
    bool made = false;
    try {
        made = MakeSheet(*set, cell, &g_rows) && MakeSheet(*set, kLargeSide, &g_large);
    } catch (const std::exception&) {
        made = false;
    }
    if (!made) {
        Drop();
        g_failed = true;
        Log("ui: icons: the textures for the pictures could not be made; the lists stay without pictures");
        return;
    }
    g_set = set;
    Log("ui: icons: %u pictures on two textures: %d x %d for the rows (%d px each) and %d x %d (%d px each)",
        static_cast<unsigned>(set->pictures.size()), g_rows.width, g_rows.height, g_rows.cell, g_large.width, g_large.height, g_large.cell);
}

bool Find(int good, bool large, Picture* out)
{
    const Sheet& sheet = large ? g_large : g_rows;
    if (g_set == nullptr || sheet.texture == 0 || good < 0 || static_cast<size_t>(good) >= g_set->ofGood.size())
        return false;
    const int picture = g_set->ofGood[static_cast<size_t>(good)];
    if (picture < 0)
        return false;
    const int step = sheet.cell + 2;
    const float left = static_cast<float>((picture % sheet.columns) * step + 1), top = static_cast<float>((picture / sheet.columns) * step + 1);
    out->texture = sheet.texture;
    out->uv0 = ImVec2(left / static_cast<float>(sheet.width), top / static_cast<float>(sheet.height));
    out->uv1 = ImVec2((left + static_cast<float>(sheet.cell)) / static_cast<float>(sheet.width),
                      (top + static_cast<float>(sheet.cell)) / static_cast<float>(sheet.height));
    return true;
}

ImTextureID MapPicture()
{
    if (g_mapSettled)
        return g_map;
    const fl::Image* picture = data::GetMapPicture();
    if (picture == nullptr)
        return 0;  // not looked for yet
    g_mapSettled = true;
    if (picture->width <= 0 || picture->height <= 0)
        return 0;  // the game has none that can be read; the data thread has said so
    g_map = ImGui_ImplDX8_CreateTexture(picture->rgba.data(), picture->width, picture->height);
    if (g_map == 0)
        Log("ui: map: the texture for the game's map picture could not be made; the map is drawn without it");
    else
        Log("ui: map: the game's map picture is on a texture, %d x %d", picture->width, picture->height);
    return g_map;
}

void Forget()
{
    g_rows = Sheet();
    g_large = Sheet();
    g_set = nullptr;
    g_failed = false;
    g_map = 0;
    g_mapSettled = false;
}
}  // namespace tv::icons
