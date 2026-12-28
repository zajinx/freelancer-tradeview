// What the line at the top of the window says: who is flying and, at its right-hand end, how far the pages
// reach. Words alone; overlay.cpp measures and draws them.
#pragma once

#include <string>
#include <vector>

namespace tv::ui {

struct HeadState {
    bool read = false;      // the game's files and its newest save have been looked at
    bool failed = false;    // the game's files could not be read, so neither will be
    bool showAll = false;   // show = all in TradeView.ini
    bool haveSave = false;  // there is a save that could be read
    std::string pilot;      // who flies what and where, in full; empty if the save does not say
    std::string saveName, savedAt;  // "AutoSave.fl", "17:26"
    unsigned bases = 0, systems = 0;  // what the player knows of the universe, as of that save
};

struct HeadLine {
    enum class Tone { Plain, Dim, Warning };
    std::string left;                // empty where there is nothing to say
    Tone tone = Tone::Plain;
    std::vector<std::string> right;  // the same in several lengths, the longest first
    std::string more;                // for the pointer: both in full
};

HeadLine MakeHeadLine(const HeadState& state);

}  // namespace tv::ui
