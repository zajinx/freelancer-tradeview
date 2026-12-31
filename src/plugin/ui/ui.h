// The window's tabs. Each draws itself inside the current Dear ImGui tab and keeps its own
// state between frames. They read the index and never change it.
#pragma once

#include <string>
#include <vector>

#include "imgui.h"
#include "live/waypoints_run.h"
namespace fl { struct Index; class AskedPrices; struct Known; struct Situation; struct Lore; struct RepRules; struct PatrolMap; struct Mention; struct Modules; }
namespace tv::data { struct Career; struct Economy; struct History; struct PricesSet; }

namespace tv::ui {

// The tabs, in the order they stand in the bar.
// How large the window opens where the screen has room for it, in units (see Frame::scale). With the whole game shown that is
// wide enough for every column of Trade Routes with the longest names there are.
constexpr float kWindowWidth = 1140.0f, kWindowHeight = 660.0f;

enum Tab { kTabRoutes, kTabStations, kTabItems, kTabMap, kTabReputation, kTabBlackMarket, kTabLog, kTabMarket, kTabDiagnostics };

// What the map draws, for telling whether it is still the same.
struct Drawn {
    int good = -1, from = -1, to = -1;  // `from` is -1 for a load that is aboard
    std::vector<int> way, jumps;

    bool operator==(const Drawn& other) const
    {
        return good == other.good && from == other.from && to == other.to && way == other.way && jumps == other.jumps;
    }
};

// What came of a press that had to do with the game's waypoints, in words. Empty: nothing to say.
struct WaypointsNote {
    std::string text;
    bool warns = false;
};

// What one tab hands to another. Everything is -1 while there is nothing to hand over.
struct Shared {
    // The route picked in Trade Routes, or the run in Black Market, which the map draws: the good,
    // the base it is bought at and the base it is sold at.
    int routeGood = -1;
    int routeFrom = -1;
    int routeTo = -1;
    // Where the load is aboard already there is no base it is bought at: routeFrom is -1, and this is the system the way begins
    // in (Universe::systems), the one the pilot is in as of the newest save. Else -1.
    int routeFromHere = -1;
    // A request to show something on its own page. The tab that owns the page takes the request
    // and sets it back to -1; showTab asks the window to bring a tab up (a Tab value).
    // The systems that route's way out leads through, both ends included, found under the Trade
    // Routes tab's own travel rules (gates only, closed connections). Empty when no route is
    // picked or no way is known; the Map tab draws this way and no other.
    std::vector<int> routeWay;
    bool routeByGates = false;  // it was found for a pilot who takes jump gates alone
    // Whose route that is: kTabRoutes, or kTabBlackMarket for a run with contraband. That tab alone
    // writes the fields above and keeps them up to date; the other leaves them as they are, until
    // the player asks for one of its own: then it puts itself here and fills them all. kNobody: the player
    // has taken it off the map, which stays empty, whatever is still picked, until they ask for one again.
    static constexpr int kNobody = -1;
    int routeOwner = kTabRoutes;
    // The jumps routeWay takes, one for each step from system to system (Universe::jumps), where it is
    // one of them in particular: between many systems there is a gate and a hole. Empty: any will do.
    std::vector<int> routeJumps;
    std::string routeNote;  // which of several ways it is, as the map says it: "the quietest way"; empty: there is only the one
    int showBase = -1;  // Stations: this base's page
    int showSystem = -1;  // Stations: the bases of this system
    int showGood = -1;  // Items: this good's page
    int showHold = -1;  // Trade Routes: who takes this good, of which the pilot has some aboard
    int showFaction = -1;  // Reputation: this faction (Factions::factions)
    int markSystem = -1;  // Map: this system, until the pointer is on another or the map is left
    int showTab = -1;
    // Between the Map's button "Set waypoints" and the running game, and what the pages say of it (ui_common.h has the functions).
    live::GameWaypoints waypoints;
    int waypointsOf = kNobody;       // whose way was handed over last, as in routeOwner
    std::string waypointsFirst;      // the base it leads to before what the map draws begins; empty: it begins with that
    int waypointsAskedOn = kTabMap;  // the page the last button was pressed on: it says what came of it
    WaypointsNote note;              // that page's, about what the map drew then
    Drawn noteFor;
    bool noteOfSet = false;          // that they were set
};

struct Frame {
    const fl::Index* index;      // never null here
    const fl::Known* known;      // what the player has visited; null when everything is shown
    const fl::Known* visited;    // the same, also when everything is shown; null if no save could be read
    int knownVersion;            // changes whenever a newer save game has been read (known, pilot and story alike)
    const fl::Situation* pilot;  // who is flying, where and in what, as of the newest save; null if no save could be read
    int storyReached;            // how far into the story the pilot is (fl::StoryReached); -1 if not known
    bool storyPath;              // the story is showing them the way to its next meeting, as of the same save
    const fl::Lore* lore;        // rumours and news; null until they have been read
    const data::Career* career;  // every save, for the log; null until they have been read
    // What the career adds up to: flights, ledger, standings over time (data/memory.h). Null until it
    // has been worked out; without any save it is there and empty. Its version says when it has changed.
    // It may be another one in the next frame, so keep no pointer into it.
    const data::History* history;
    // The living market (data/economy.h), and what came of setting its prices in the game: null as long as nothing has been
    // worked out, or told. As with the history, keep no pointer into them.
    const data::Economy* economy;
    const data::PricesSet* pricesSet;
    // What the traders ask now where that is not what the game's files say (data::GetPricesInForce decides); null: the files' prices
    // everywhere. For fl::PriceNow and whatever has an `asked`. What a page has reckoned with it is to be reckoned anew when the version
    // is another. As with the history, keep no pointer into it beyond that.
    const fl::AskedPrices* asked;
    int askedVersion;
    // For the Reputation and the Black Market page (data/page_data.h). Null until each has been read,
    // the same for the rest of the session after that; empty, never null, where it could not be read.
    const fl::RepRules* repRules;              // what moves a standing, who sells bribes and has jobs
    const fl::PatrolMap* patrols;              // who patrols where: what fl::Exposure needs
    const std::vector<fl::Mention>* mentions;  // rumours that name a good the law scans for
    Shared* shared;              // never null
    float scale;                 // size of text and controls relative to a 1080-line screen
    float iconSize;              // side of a good's picture in a list row, in pixels; 0 when there are no pictures
    float largeIconSize;         // side of a good's picture shown on its own
    ImTextureID mapPicture;      // the picture behind the game's own universe map (square); 0 if there is none
    int tabFrames;               // frames this tab's contents have been drawn since it was last brought up (1 on the first)
    bool diagnostics;            // log what happened and where the controls are, for tests and for reading the log
    bool multiplayer;            // the running game is one with others, so the pilot of the save is not the one being flown; false also where that is not known
    const fl::Modules* modules;  // which levels of the ship's computer are aboard, and so which pages are off (tabs.h); null: none is
};

// The route picked in Trade Routes, as other tabs see it in Shared, brought up to date with the
// save game that was read last. It is kept as it was picked, whatever has become of the pilot's
// money and whereabouts, by the way there is now; it is let go of when the player of that save does
// not know its bases, or its cargo is not traded there. Call it once a frame before the tabs,
// whichever of them is up. It draws nothing, and does nothing while no route is picked or no newer
// save has been read.
void KeepPickedRouteCurrent(const Frame& frame);
// Empties the map at the player's word: what it draws goes, a run of Black Market too, and the route picked in Trade
// Routes is let go of, so that it does not come up from underneath.
void ClearTheMap(const Frame& frame);
// Lets go of the route picked in Trade Routes, if there is one, and takes it off the map if it is there.
void LetGoOfPickedRoute(const Frame& frame);

// The same for the run that Black Market has put on the map, by the way that was chosen for it. Call
// it before the other: a run that is let go of leaves the map to the route picked in Trade Routes.
void KeepRunOnMapCurrent(const Frame& frame);

void DrawTradeRoutes(const Frame& frame);
void DrawStations(const Frame& frame);
void DrawItems(const Frame& frame);
void DrawMap(const Frame& frame);
void DrawReputation(const Frame& frame);
void DrawBlackMarket(const Frame& frame);
void DrawLog(const Frame& frame);
void DrawMarket(const Frame& frame);

}  // namespace tv::ui
