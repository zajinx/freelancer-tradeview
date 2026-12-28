// The names on the Map against the route drawn there: a name that lies on it can be read, and the route goes on behind it.
#include "testing.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fulldata.h"
#include "page_window.h"

namespace {

using namespace pages;

// What was drawn at that point of the window but letters and pictures: every plain triangle that covers it, one over
// the other, on the ground the window has.
ImVec4 Behind(float x, float y)
{
    const ImVec2 plain = ImGui::GetIO().Fonts->TexUvWhitePixel;
    ImVec4 seen(0.0f, 0.0f, 0.0f, 1.0f);
    for (const ImDrawList* const list : ImGui::GetDrawData()->CmdLists)
        for (const ImDrawCmd& command : list->CmdBuffer) {
            if (x < command.ClipRect.x || x >= command.ClipRect.z || y < command.ClipRect.y || y >= command.ClipRect.w)
                continue;
            for (unsigned i = 0; i + 2 < command.ElemCount; i += 3) {
                const ImDrawVert* corner[3];
                float weight[3];
                bool flat = true;
                for (int k = 0; k < 3; ++k) {
                    corner[k] = &list->VtxBuffer[static_cast<int>(command.VtxOffset + list->IdxBuffer[static_cast<int>(command.IdxOffset + i) + k])];
                    flat = flat && corner[k]->uv.x == plain.x && corner[k]->uv.y == plain.y;
                }
                if (!flat)
                    continue;
                const auto twice = [](const ImVec2& a, const ImVec2& b, float px, float py) { return (b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x); };
                const float area = twice(corner[0]->pos, corner[1]->pos, corner[2]->pos.x, corner[2]->pos.y);
                if (area == 0.0f)
                    continue;
                for (int k = 0; k < 3; ++k)
                    weight[k] = twice(corner[(k + 1) % 3]->pos, corner[(k + 2) % 3]->pos, x, y) / area;
                // A point on the seam of two triangles counts for one of them.
                if (weight[0] < 0.0f || weight[1] < 0.0f || weight[2] <= 0.0f)
                    continue;
                ImVec4 ink(0.0f, 0.0f, 0.0f, 0.0f);
                for (int k = 0; k < 3; ++k) {
                    const ImVec4 one = ImGui::ColorConvertU32ToFloat4(corner[k]->col);
                    ink = ImVec4(ink.x + one.x * weight[k], ink.y + one.y * weight[k], ink.z + one.z * weight[k], ink.w + one.w * weight[k]);
                }
                seen = ImVec4(seen.x + (ink.x - seen.x) * ink.w, seen.y + (ink.y - seen.y) * ink.w, seen.z + (ink.z - seen.z) * ink.w, 1.0f);
            }
        }
    return seen;
}

// How much of the route's yellow there is: 1 for all of it, 0 for the window's ground.
float Yellow(const ImVec4& seen)
{
    const ImVec4 ground = ImGui::GetStyleColorVec4(ImGuiCol_WindowBg);
    return std::clamp((seen.x - ground.x) / (tv::style::Accent.x - ground.x), 0.0f, 1.0f);
}

struct Name {
    std::string system;
    float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
    float most = 0.0f;  // of the route's yellow behind it
    int bright = 0;     // points of it with more than half
    int trace = 0;      // points with some
};

// Every name on the map, and what of the route lies behind it.
std::vector<Name> NamesOnTheMap(const fl::Index& index)
{
    std::vector<Name> names;
    for (const std::string& system : index.systemNames) {
        Name name;
        name.system = system;
        float x = 0.0f, y = 0.0f;
        if (std::sscanf(Said("ui: map: '" + system + "' centre at ").c_str(), "%f, %f; name at %f, %f to %f, %f", &x, &y, &name.left, &name.top, &name.right, &name.bottom) != 6 ||
            std::any_of(names.begin(), names.end(), [&system](const Name& other) { return other.system == system; }))
            continue;
        for (float py = name.top + 1.5f; py < name.bottom - 1.0f; py += 1.0f)  // the outermost points hold no letters: a dot can reach there
            for (float px = name.left + 1.5f; px < name.right - 1.0f; px += 1.0f) {
                const float yellow = Yellow(Behind(px, py));
                name.most = std::max(name.most, yellow);
                name.bright += yellow > 0.5f;
                name.trace += yellow > 0.08f;
            }
        names.push_back(name);
    }
    return names;
}

const Name* Of(const std::vector<Name>& names, const std::string& system)
{
    for (const Name& name : names)
        if (name.system == system)
            return &name;
    return nullptr;
}

}  // namespace

// Every system below the other in the middle of the map, and the name of one on the way too long to stand beside it:
// wherever it goes, the route comes through.
TEST(map_names_can_be_read_where_the_route_runs_behind_them)
{
    static fl::Index index;
    index = Mini();
    const int first = index.universe.FindSystem("Aa01"), middle = index.universe.FindSystem("Bb01"), last = index.universe.FindSystem("Cc01");
    for (fl::System& system : index.universe.systems)
        system.mapX = 8.0, system.mapY = 15.0;
    const auto put = [](fl::System& system, double x, double y) { system.mapX = x, system.mapY = y; };
    put(index.universe.systems[static_cast<size_t>(first)], 8.0, 3.0);
    put(index.universe.systems[static_cast<size_t>(middle)], 8.0, 8.0);
    put(index.universe.systems[static_cast<size_t>(last)], 8.0, 13.0);
    index.systemNames[static_cast<size_t>(middle)] = "Beta and all the space that there is to the left and right of it";

    Window window(ui::DrawMap, 700.0f, 560.0f);
    window.frame.index = &index;
    ui::Shared& shared = *window.frame.shared;
    shared.routeGood = index.goods.FindGood("commodity_gold");
    shared.routeFrom = index.universe.FindBase("Aa01_01_Base");
    shared.routeTo = index.universe.FindBase("Cc01_01_Base");
    shared.routeOwner = ui::kTabRoutes;
    shared.routeWay = {first, middle, last};
    window.Draw();
    const std::vector<Name> names = NamesOnTheMap(index);
    for (const Name& name : names)
        std::printf("    %-64s %.2f of the route's yellow at most, %d points bright, %d with some\n", name.system.c_str(), name.most, name.bright, name.trace);
    const Name* const crossed = Of(names, index.systemNames[static_cast<size_t>(middle)]);
    std::printf("    %s\n", Said("ui: map: '" + index.systemNames[static_cast<size_t>(middle)] + "' centre at ").c_str());
    CHECK(crossed != nullptr);
    if (crossed == nullptr)
        return;
    CHECK_EQ(crossed->bright, 0);
    CHECK(crossed->most < 0.35f);
    CHECK(crossed->trace > static_cast<int>(crossed->bottom - crossed->top));  // it can be followed from one side to the other
    // Beside the name it is as bright as ever.
    float x = 0.0f, y = 0.0f;
    CHECK(Window::PlaceOf("ui: map: route's first leg", &x, &y));
    CHECK(Yellow(Behind(x, y)) > 0.95f);
}

// The whole game at the sizes the window opens with: whatever route is picked, no name has it bright behind its letters.
TEST(fulldata_map_names_can_be_read_whatever_the_route)
{
    const fl::Index* const index = fulldata::Install();
    if (index == nullptr)
        return;
    const auto base = [index](const char* name) {
        for (size_t i = 0; i < index->baseNames.size(); ++i)
            if (index->baseNames[i] == name)
                return static_cast<int>(i);
        return -1;
    };
    int crossed = 0, names = 0;
    const struct { const char *from, *to; } routes[] = {{"Ruiz Base", "Cambridge Research Station"}, {"Planet Manhattan", "Planet New Tokyo"}, {"Planet Malta", "Planet New Berlin"}, {"Planet Leeds", "Planet Crete"}};
    for (const auto& route : routes) {
        Window window(ui::DrawMap, 1140.0f, 580.0f);
        window.frame.index = index;
        ui::Shared& shared = *window.frame.shared;
        shared.routeGood = index->goods.FindGood("commodity_gold");
        shared.routeFrom = base(route.from);
        shared.routeTo = base(route.to);
        CHECK(shared.routeFrom >= 0 && shared.routeTo >= 0);
        shared.routeOwner = ui::kTabRoutes;
        window.Draw();
        for (const Name& name : NamesOnTheMap(*index)) {
            ++names;
            crossed += name.trace > 0;
            if (name.trace > 0)
                std::printf("    %s > %s: %s, %.2f of the route's yellow at most, %d points bright\n", route.from, route.to, name.system.c_str(), name.most, name.bright);
            CHECK_EQ(name.bright, 0);
        }
    }
    std::printf("    %d names on four maps, the route behind %d of them\n", names, crossed);
    CHECK(names > 100 && crossed > 0);
}
