// What is picked outlives the game: it is written to a file whenever it changes, and picked again when the game is next started
// (data/kept_pick.h). That is whatever owns the map: the route or the load of Trade Routes, or the run of Black Market.
#pragma once

#include <string>

#include "data/kept_pick.h"
#include "fldata/smuggle.h"
#include "ui.h"

namespace tv::ui {

// What is picked, by the numbers of the index.
struct PickNow {
    data::KeptPick::Kind kind = data::KeptPick::Kind::None;
    int good = -1, from = -1, to = -1;  // `from` is -1 for a load from the hold
    int units = 0;
    int goodBack = -1, unitsBack = 0;
    int hold = 0;
    double credits = 0.0;
    bool gatesOnly = false;
    fl::WayChoice way = fl::WayChoice::Balanced;

    bool operator==(const PickNow& other) const
    {
        return kind == other.kind && good == other.good && from == other.from && to == other.to && units == other.units && goodBack == other.goodBack && unitsBack == other.unitsBack &&
               hold == other.hold && credits == other.credits && gatesOnly == other.gatesOnly && way == other.way;
    }
};

// Of the two pages, each for what is its own: what of it is picked and owns the map, if anything is; and picking that again. The latter
// answers with why it cannot be, in words for the log, or with nothing; the pages' own rules for what stays picked decide.
bool RouteOnTheMap(const Frame& frame, PickNow* now);
std::string PickRouteAgain(const Frame& frame, const PickNow& was);
bool RunOnTheMap(const Frame& frame, PickNow* now);
std::string PickRunAgain(const Frame& frame, const PickNow& was);

// One for as long as the game runs.
class PickKeeper {
public:
    // Once a frame, before the pages and before the functions that keep a pick up to date (ui.h): picks again what was picked when the game
    // was left. That happens once, as soon as the save is one of the same pilot's; until then the file waits for them.
    void PickAgain(const Frame& frame);
    // Once a frame, after the pages: has what is picked now written down, if that is something else than before.
    void KeepWhatIsPicked(const Frame& frame);

private:
    bool m_waiting = true;  // what was picked before the game was left has not been dealt with yet
    int m_askedFor = -1;    // the save it did not belong to
    PickNow m_known;        // what is in the file, or on its way there; nothing while that waits
};

}  // namespace tv::ui
