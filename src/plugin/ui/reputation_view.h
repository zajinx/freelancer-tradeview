// What the Reputation page says, worked out without drawing anything: the rows of its list, the
// sentences about what matters now, the ways to better standing in words, and where the chart's
// points go. reputation_tab.cpp draws it.
//
// Every number comes from the planner (fldata/repplan.h), the game's rules (fldata/reprules.h), the
// save game or the history. What of that is sure and what is not is in kGroundRules, which the page
// shows to whoever asks for it.
#pragma once

#include <string>
#include <vector>

#include "data/memory.h"
#include "fldata/repplan.h"
#include "fldata/starmap.h"

namespace tv::ui::rep {

// --- numbers in words --------------------------------------------------------------------------------
// "-0.70"; with a third figure where two would round it over to hostile or friendly: "-0.598".
std::string Points(double standing);
// A change with its sign, with two figures that count: "+0.14", "-0.012", "+0.0037".
std::string Signed(double change);
// The same for a column of them, where hundredths are enough unless there is less than that to say:
// "+0.14", "-0.01", "+0.004". Empty for no change.
std::string SignedShort(double change);
std::string TimeText(double seconds);    // "8 h 19 min", "15 min"

// --- the list ---------------------------------------------------------------------------------------
// The factions' names. Two of the game's can have the same one: the later is then "Liberty Navy (2)". One without a
// name is "an unknown faction" (fl::kUnknownFaction) in what is said of the others.
std::vector<std::string> NamesApart(const fl::Index& index);

// How a faction's regard changed from the save before to the newest one, on the line being played.
// (One made within the same minute of flying is not before it.)
struct Since {
    bool known = false;  // there are two saves to compare
    double change = 0.0;
    int before = -1;     // the save before, as a place in History::moments
};
Since SinceTheSaveBefore(const data::History* history, int faction);

struct Row {
    int faction = -1;
    std::string name;
    double standing = 0.0;
    fl::Attitude attitude = fl::Attitude::Neutral;
    bool listed = true;  // the save lists it; one that it does not list counts as 0
    Since since;
};
enum class SortBy { Name, Standing, Change };
// Every faction the save lists that has a name, without the campaign's own (Faction::story), which the game's
// list leaves out too. And `picked`, whichever it is, if it has a name.
// `filter`: part of a name, any case.
std::vector<Row> MakeRows(const fl::Index& index, const std::vector<std::string>& names, const fl::Situation& pilot, const data::History* history,
                          int picked, const std::string& filter, SortBy by, bool descending);

// --- what matters now -------------------------------------------------------------------------------
// One sentence or two about a faction whose regard matters to the pilot as things are.
std::string StakeText(const fl::Index& index, const std::vector<std::string>& names, const fl::Stake& stake, const fl::Situation& pilot);

// --- the ways to better standing -------------------------------------------------------------------------
struct Hurdle {
    std::string text;  // "First: 6,255 more credits (you have 12,345)."
    int faction = -1;  // whose regard it is about, if it is about one: that faction's page says how to raise it
};

struct Place {
    int system = -1;
    int base = -1;          // -1 for ships in space
    std::string name;       // the base, or "In Alpha" if there is none
    std::string where;      // the base's system; empty if there is no base
    std::string distance;      // "you are here", "this system", "2 jumps"; empty if it is not known where the pilot is
    std::string who;        // who sells it, or who has the job; empty for ships
    double cost = 0.0;
    std::vector<Hurdle> first;
};

struct Effect {             // what doing it once does to another faction
    int faction = -1;
    std::string name, change;
    std::string after;      // where that leaves it: "0.35", "-0.66 hostile"
    fl::Attitude attitude = fl::Attitude::Neutral;  // the one it leaves it at
    double by = 0.0;
};

struct Way {
    enum class State {
        Open,     // the pilot can go and do it
        Blocked,  // something has to come first
        Closed,   // there is no such way, none that is known, or no use for it: `text` says which
    };
    fl::WayKind kind = fl::WayKind::Bribe;
    int with = -1;             // whose bribe, jobs or ships
    State state = State::Closed;
    std::string title;         // "Bribe", "Jobs from them", "Fight Junkers"
    std::string gain;          // "+1.30", "+0.10 each"; empty where there is none
    std::string text;          // what it costs and how far it gets
    std::string caution;       // what it does that the pilot may not want; empty if nothing stands out
    std::vector<Place> places; // best first
    std::string more;          // how many further ones there are; empty if none
    std::vector<Effect> effects;     // biggest first
    std::vector<std::string> notes;  // what else to know about it
};

struct Page {
    int faction = -1;
    std::string name;
    double standing = 0.0;
    fl::Attitude attitude = fl::Attitude::Neutral;
    bool listed = true;
    std::string verdict;       // said above the ways if there is something to say about all of them
    Way bribe, jobs;
    std::vector<Way> fights, detours;  // best first; no fights at all: one that is Closed and says why
    int moreFights = 0, moreDetours = 0;
};
Page MakePage(const fl::Index& index, const fl::RepRules& rules, const std::vector<std::string>& names, const fl::Situation& pilot,
              const fl::Known* known, int faction);

// What the page's numbers rest on, a sentence each.
extern const char* const kGroundRules[];
extern const int kGroundRulesCount;

// Whether the rules hold anything at all: a stand-in for files that could not be read does not.
bool Usable(const fl::RepRules& rules);

// --- the chart -------------------------------------------------------------------------------------------
struct Chart {
    std::vector<fl::DrawPoint> points;  // one for each save of History::line
    double seconds = 0.0, secondsStep = 0.0;  // the axis from 0 to the longest time played, and its marks
    float friendly = 0.0f, zero = 0.0f, hostile = 0.0f;  // the heights of 0.6, 0 and -0.6
};
// A faction's standing over the time played, from -1 at the bottom of `area` to 1 at its top.
Chart MakeChart(const data::History& history, int faction, const fl::DrawBox& area, int timeMarks);
// Where a word of that width can stand between two heights of the chart without the line running
// through it: the word's left edge, `inset` from the left end if that is free, else from the right,
// else in the middle. -1 if none is.
float RoomForName(const Chart& chart, const fl::DrawBox& area, float width, float top, float bottom, float inset);

}  // namespace tv::ui::rep
