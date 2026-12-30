// The window's tabs as one table: what each is called, which level of the ship's computer it needs, and what draws it.
// A new page is a Tab value (ui.h), an icon (tab_icons.cpp) and one line here.
#pragma once

#include <string>

#include "fldata/modules.h"
#include "ui.h"

namespace tv::ui {

struct TabEntry {
    int tab;                     // a Tab value
    const char* name;
    fl::Module module;           // the lowest level that has it; None: it needs none
    void (*draw)(const Frame&);  // null: the window itself draws it (Diagnostics)
};
// In the order they stand in the bar, which is that of the Tab values.
constexpr int kTabEntries = 9;
extern const TabEntry kTabs[kTabEntries];

const TabEntry* EntryOf(int tab);  // null if there is no such page

// --- pages that are switched off --------------------------------------------------------------------
// A page that needs a higher level than is aboard keeps its place in the bar, with a padlock at its icon, and shows what is
// missing and where it is sold (DrawLockedPage). What leads there from other pages:
//   - a name in a text or a table (a faction, which leads to Reputation) is plain text while its page is off;
//   - a button that says what it does ("Show on map") stays, and brings up the page that says what is missing.

// True only where the level is known to be missing (fl::FindModules): never where the install has none or nobody sells it, where no
// save could be read, or where frame.modules is null.
bool Locked(const Frame& frame, int tab);
// " or higher"; empty for the highest.
const char* OrHigher(fl::Module module);
// "The Map page needs the Ship's Computer Mk3 or higher aboard." Empty if the page is on.
std::string NeedsLine(const Frame& frame, int tab);
// The same beside the pointer, for one that rests on the page's tab: in the colour of text, whatever the tab's own is.
void NeedsTooltip(const Frame& frame, int tab);
// What a button that leads to that page says at the pointer: `usual` or, while the page is off, why nothing comes of it.
std::string LeadTip(const Frame& frame, int tab, const char* usual);
void DrawLockedPage(const Frame& frame, int tab);

// What a page has put on the map goes with it when the computer that had it is sold: a run of Black Market, also when it is
// the map that is off, as there would be nowhere to take it off again; and the route picked in Trade Routes when that page
// goes. A route stays picked while only the map is off, and is there when it is back. Call it once a frame, before
// KeepRunOnMapCurrent.
void KeepWithinModules(const Frame& frame);

}  // namespace tv::ui