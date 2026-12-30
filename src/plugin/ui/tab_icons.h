// The tabs' icons, drawn line by line (no icon font, no picture files), and how the tabs share the
// room of their bar: an icon and a name each, or, where that is too much, the icons alone.
#pragma once

#include "imgui.h"
#include "ui.h"

namespace tv::ui {

// The icon of a tab (a Tab value) in the square box with that top left corner, in one colour. Corner
// and side are whole pixels: every level and upright line then fills whole pixels too, at any size. All
// eight have the same stroke, which grows with the side. Made for sides of 12 and more.
void DrawTabIcon(ImDrawList* canvas, int tab, ImVec2 corner, float side, ImU32 colour);
// The same for a page that is switched off (tabs.h): a padlock, in a colour of its own, stands in the icon's lower right
// corner, and the icon makes room for it.
void DrawLockedTabIcon(ImDrawList* canvas, int tab, ImVec2 corner, float side, ImU32 colour, ImU32 padlock);

// What the tabs are made of, in whole pixels.
struct TabMeasures {
    float icon = 0.0f;     // side of an icon
    float gap = 0.0f;      // between an icon and the name beside it
    float around = 0.0f;   // usual room on either side of what a tab holds
    float between = 0.0f;  // usual room between two tabs
    float least = 0.0f;    // the least of both with which every tab still gets its name
};

// How a bar's room is shared out.
struct TabFit {
    float around = 0.0f;   // room on either side of what a tab holds
    float between = 0.0f;  // and between two tabs
    bool named = false;    // every tab has its name beside its icon; otherwise none has
    float taken = 0.0f;    // what all of them take together
    bool fits = false;     // which is no more than there is
    float apart = 0.0f;    // where they have no names: from the last of them to the name of the page that is up...
    float beside = 0.0f;   // ...and how wide that can be
};

// Icons and names while they fit, moving closer together before the names go. Where they do not fit, all
// names go at once, also that of the tab that is up: so no tab ever moves because another comes up, and a second
// press lands where the first did. The name of the page is then written beside the tabs, which move closer
// together if it needs that. Depends on the room and the names alone.
TabFit FitTabBar(const float* names, int count, float room, const TabMeasures& usual);

}  // namespace tv::ui
