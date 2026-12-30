#include "tab_icons.h"

#include <algorithm>
#include <cmath>

namespace tv::ui {
namespace {

// Every icon is drawn on a grid of 13 by 13 places, 0 to 12 each way with 6 in the middle: at a side of
// 13 pixels a place is a pixel. At other sizes each place goes to the nearest one on whole pixels, counted
// from the middle, so that what is even stays even.
class Pen {
public:
    Pen(ImDrawList* canvas, ImVec2 corner, float side, ImU32 colour) : m_canvas(canvas), m_colour(colour), m_side(side)
    {
        const int pixels = static_cast<int>(side);
        const int stroke = std::max(1, static_cast<int>(side / 12.0f + 0.5f));
        m_reach = (pixels - stroke) / 2 * 2;  // from the first line's middle to the last one's; even, so that there is a middle
        m_stroke = static_cast<float>(stroke);
        const float middle = static_cast<float>((pixels - m_reach - stroke) / 2) + static_cast<float>(m_reach + stroke) * 0.5f;
        m_middle = ImVec2(corner.x + middle, corner.y + middle);
    }

    // A level or upright line, its ends included.
    void Line(float x0, float y0, float x1, float y1)
    {
        const ImVec2 a = At(x0, y0), b = At(x1, y1);
        const float half = m_stroke * 0.5f;
        m_canvas->AddRectFilled(ImVec2(std::min(a.x, b.x) - half, std::min(a.y, b.y) - half), ImVec2(std::max(a.x, b.x) + half, std::max(a.y, b.y) + half), m_colour);
    }

    // A line at a slant. (Each is drawn on its own: Dear ImGui would draw the corner between two out to a point.)
    void Slant(float x0, float y0, float x1, float y1)
    {
        // A hair longer than from end to end: an end that lies right on the middle of a pixel would have
        // that pixel drawn at one end of a line and not at the other.
        const ImVec2 a = At(x0, y0), b = At(x1, y1);
        const float more = 0.1f / std::hypot(b.x - a.x, b.y - a.y);
        const ImVec2 beyond((b.x - a.x) * more, (b.y - a.y) * more);
        const ImVec2 ends[] = {ImVec2(a.x - beyond.x, a.y - beyond.y), ImVec2(b.x + beyond.x, b.y + beyond.y)};
        m_canvas->AddPolyline(ends, 2, m_colour, ImDrawFlags_None, m_stroke);
    }

    void Box(float left, float top, float right, float bottom)
    {
        Line(left, top, right, top);
        Line(left, bottom, right, bottom);
        Line(left, top, left, bottom);
        Line(right, top, right, bottom);
    }

    // A filled square, three places wide or a little less: no wider, or it outweighs the lines beside it.
    // One at place 1 stays inside the box.
    void Mark(float x, float y)
    {
        const ImVec2 at = At(x, y);
        const float half = std::min(FromMiddle(1) - FromMiddle(0), std::max(1.0f, std::floor((m_side * 3.0f / 13.0f - m_stroke) * 0.5f))) + m_stroke * 0.5f;
        m_canvas->AddRectFilled(ImVec2(at.x - half, at.y - half), ImVec2(at.x + half, at.y + half), m_colour);
    }

private:
    ImVec2 At(float x, float y) const { return ImVec2(m_middle.x + FromMiddle(x), m_middle.y + FromMiddle(y)); }
    float FromMiddle(float place) const { return std::round((place - 6.0f) * static_cast<float>(m_reach) / 12.0f); }

    ImDrawList* m_canvas;
    ImU32 m_colour;
    float m_side;
    int m_reach = 0;
    float m_stroke = 1.0f;
    ImVec2 m_middle;
};

}  // namespace

void DrawTabIcon(ImDrawList* canvas, int tab, ImVec2 corner, float side, ImU32 colour)
{
    Pen pen(canvas, corner, side, colour);
    switch (tab) {
    case kTabRoutes:  // out with one cargo, back with another
        pen.Line(0, 3, 12, 3);
        pen.Slant(9, 0, 12, 3);
        pen.Slant(9, 6, 12, 3);
        pen.Line(0, 9, 12, 9);
        pen.Slant(3, 6, 0, 9);
        pen.Slant(3, 12, 0, 9);
        break;
    case kTabStations:  // a station in space: a hub with a mast, and a panel on either side
        pen.Box(0, 3, 3, 9);
        pen.Box(9, 3, 12, 9);
        pen.Line(3, 6, 9, 6);
        pen.Line(6, 1, 6, 11);
        pen.Mark(6, 6);
        break;
    case kTabItems:  // a crate, seen from one corner
        pen.Slant(0, 3, 6, 0);
        pen.Slant(12, 3, 6, 0);
        pen.Slant(0, 3, 6, 6);
        pen.Slant(12, 3, 6, 6);
        pen.Slant(0, 9, 6, 12);
        pen.Slant(12, 9, 6, 12);
        pen.Line(0, 3, 0, 9);
        pen.Line(6, 6, 6, 12);
        pen.Line(12, 3, 12, 9);
        break;
    case kTabMap:  // a map that has been folded twice
        for (const float edge : {0.0f, 10.0f}) {
            pen.Slant(0, edge + 2, 4, edge);
            pen.Slant(4, edge, 8, edge + 2);
            pen.Slant(8, edge + 2, 12, edge);
        }
        pen.Line(0, 2, 0, 12);
        pen.Line(4, 0, 4, 10);
        pen.Line(8, 2, 8, 12);
        pen.Line(12, 0, 12, 10);
        break;
    case kTabReputation:  // a balance: what each side thinks of the pilot
        pen.Line(6, 0, 6, 12);
        pen.Line(3, 12, 9, 12);
        pen.Line(1, 2, 11, 2);
        for (const float pan : {0.0f, 8.0f}) {
            pen.Slant(pan + 2, 2, pan, 7);
            pen.Slant(pan + 2, 2, pan + 4, 7);
            pen.Line(pan, 7, pan + 4, 7);
        }
        break;
    case kTabBlackMarket:  // a mask over the eyes
        pen.Line(0, 3, 12, 3);
        pen.Line(0, 3, 0, 6);
        pen.Line(12, 3, 12, 6);
        pen.Slant(0, 6, 2, 9);
        pen.Slant(12, 6, 10, 9);
        pen.Line(2, 9, 4, 9);
        pen.Line(8, 9, 10, 9);
        pen.Slant(4, 9, 6, 7);
        pen.Slant(8, 9, 6, 7);
        pen.Line(3, 5, 4, 5);
        pen.Line(8, 5, 9, 5);
        break;
    case kTabLog:  // entries, each with its mark
        for (const float y : {1.0f, 6.0f, 11.0f}) {
            pen.Mark(1, y);
            pen.Line(5, y, 12, y);
        }
        break;
    case kTabMarket:  // a price as it goes up and down
        pen.Line(0, 0, 0, 12);
        pen.Line(0, 12, 12, 12);
        pen.Slant(3, 9, 5, 5);
        pen.Slant(5, 5, 8, 8);
        pen.Slant(8, 8, 12, 1);
        pen.Line(9, 1, 12, 1);
        pen.Line(12, 1, 12, 4);
        break;
    case kTabDiagnostics:  // a pulse
        pen.Line(0, 6, 3, 6);
        pen.Slant(3, 6, 5, 1);
        pen.Slant(5, 1, 8, 11);
        pen.Slant(8, 11, 10, 6);
        pen.Line(10, 6, 12, 6);
        break;
    default:
        break;
    }
}

void DrawLockedTabIcon(ImDrawList* canvas, int tab, ImVec2 corner, float side, ImU32 colour, ImU32 padlock)
{
    // In whole pixels: how wide the lock is, how thick its bow, how tall its body, and the clear space around it.
    const float stroke = std::max(1.0f, std::floor(side / 12.0f + 0.5f));
    const float width = std::max(7.0f, std::floor(side * 0.52f + 0.5f)), body = std::floor(width * 0.55f + 0.5f), bow = std::max(3.0f, width - body);
    const ImVec2 end(corner.x + side, corner.y + side), lock(end.x - width, end.y - body - bow), clear(lock.x - stroke, lock.y - stroke);
    // What is left of the icon: all of it at the left of the lock, and what is over the lock.
    canvas->PushClipRect(corner, ImVec2(clear.x, end.y), true);
    DrawTabIcon(canvas, tab, corner, side, colour);
    canvas->PopClipRect();
    canvas->PushClipRect(ImVec2(clear.x, corner.y), ImVec2(end.x, clear.y), true);
    DrawTabIcon(canvas, tab, corner, side, colour);
    canvas->PopClipRect();

    const float left = lock.x + stroke, right = end.x - stroke, shoulder = lock.y + bow;
    canvas->AddRectFilled(ImVec2(lock.x, shoulder), end, padlock);
    canvas->AddRectFilled(ImVec2(left + stroke, lock.y), ImVec2(right - stroke, lock.y + stroke), padlock);  // the bow, its corners left out
    canvas->AddRectFilled(ImVec2(left, lock.y + stroke), ImVec2(left + stroke, shoulder), padlock);
    canvas->AddRectFilled(ImVec2(right - stroke, lock.y + stroke), ImVec2(right, shoulder), padlock);
}

TabFit FitTabBar(const float* names, int count, float room, const TabMeasures& usual)
{
    const float tabs = static_cast<float>(count), spaces = tabs * 3.0f - 1.0f;  // two around each tab, one between two of them
    const float icons = usual.icon * tabs;
    float all = 0.0f, longest = 0.0f;
    for (int i = 0; i < count; ++i) {
        all += usual.gap + names[i];
        longest = std::max(longest, names[i]);
    }
    TabFit fit;
    fit.around = usual.around;
    fit.between = usual.between;
    const auto taken = [&](float held) { return held + fit.around * 2.0f * tabs + fit.between * (tabs - 1.0f); };
    fit.named = taken(icons + all) <= room || icons + all + spaces * usual.least <= room;
    fit.apart = fit.named ? 0.0f : usual.around * 2.0f + usual.between;
    const float held = icons + (fit.named ? all : 0.0f), wanted = held + (fit.named ? 0.0f : fit.apart + longest);
    if (taken(wanted) > room)
        fit.around = fit.between = std::max(1.0f, std::floor((room - wanted) / spaces));
    fit.taken = taken(held);
    fit.fits = fit.taken <= room;
    fit.beside = fit.named ? 0.0f : std::max(0.0f, room - fit.taken - fit.apart);
    return fit;
}

}  // namespace tv::ui
