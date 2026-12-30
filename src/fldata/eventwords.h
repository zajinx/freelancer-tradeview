// What happened on a flight, in plain words: the events of events.h as lines a pilot can read.
//
// Every line rests on one or more events, and says no more than they do:
//   - An amount "exactly" is of listed prices that come out to the last credit, "about" is of listed
//     prices that do not, and one with neither was read from the save games.
//   - "probably" goes before what was worked out and cannot be checked: the way flown, and the base a trade
//     was made at, unless the credits come out with that base and with no other (Event::PlaceIsKnown). Under the heading
//     of the base itself it is "probably here". What is known and what is likely are never told in one line.
//   - What the save games do not tell (what a repair cost, what a mission paid) is said to be missing.
// Things of one kind that happened at one place are told together, so that forty events make
// a dozen lines, and the small print (small changes in standing, pages of the diary) is folded away
// behind the line it belongs to. Nothing here draws or reads files.
#pragma once

#include <string>
#include <unordered_set>
#include <vector>

#include "events.h"
#include "ledger.h"

namespace fl {

// What a line is about: what the log can be asked to leave out.
enum class Topic { Travel, Trade, Missions, Combat, Standing, Ship };
constexpr int kTopics = 6;
const char* TopicName(Topic topic);  // "Travel"
const char* TopicNote(Topic topic);  // what that takes in: "Take-offs and landings, jumps, places found."

// A few words of a line. A name knows whose it is, so that it can lead to that thing's own page.
struct Piece {
    enum class Leads { Nowhere, Base, System, Good, Faction };
    enum class Tone { Plain, Quiet, Gain, Loss };
    std::string text;               // UTF-8
    Leads leads = Leads::Nowhere;
    int index = -1;                 // into the index's list of those; -1 only if it leads nowhere
    Tone tone = Tone::Plain;
};
using Words = std::vector<Piece>;
std::string TextOf(const Words& words);

struct EventLine {
    Topic topic = Topic::Travel;
    Words words;
    // What it did to the credits, "about +1,485"; empty if it did nothing to them, or nothing that is known.
    double credits = 0.0;
    std::string amount;
    std::vector<std::string> shares;  // what the amount is made of where that is several things: "3 Drail: about +1,485"
    std::vector<Words> folded;        // the small print, a line each
};
std::string TextOf(const EventLine& line);  // "Sold 30 Gold [exactly +4,500]"

// The lines of one time of a flight, under what began it.
struct Chapter {
    When when = When::Overall;
    Words title;               // "Took off from Planet Manhattan"
    Words place;               // where that is, for when the travel is left out: "In flight"
    bool titleIsEvent = false; // the title says something that happened, and stands without any lines too
    std::vector<EventLine> lines;
};

struct FlightWords {
    std::string route;    // "Planet Manhattan > Planet Pittsburgh", "Planet Pittsburgh and back"
    std::string time;     // "1 h 05 min"
    std::string credits;  // "+2,000": without what is in `onward`; "about +2,000" if that is an estimate
    // For a flight at whose end something was bought (Flight::boughtToGoOn); both empty for any other.
    std::string onward;      // "-38,599", "about -38,599"
    std::string onwardNote;  // a sentence or two that say what that is, and what the two come to
    std::string jumps;    // "2 jumps"; empty for none
    std::vector<Chapter> chapters;
};

// The chapters with only the topics whose place in `shown` is true, and without those that leaves empty.
std::vector<Chapter> Only(const std::vector<Chapter>& chapters, const bool (&shown)[kTopics]);

// "8 h 19 min", "15 min"
std::string PlayedText(double seconds);
// "+2,000", "-950", "0"
std::string ChangeText(double credits);
// A place by its base, "Planet Leeds", or "in space, Leeds"; "an unknown place" for one the install does not have.
std::string PlaceText(const Place& place);

// Puts flights into words. Keep the catalog (and its index) alive while this is used.
class Narrator {
public:
    explicit Narrator(const Catalog& catalog);

    FlightWords Tell(const Flight& flight) const;

    // A good's name; where another sort of thing goes by the same one (a launcher and what it fires),
    // with what this one is: "Drone Mine (ammunition)".
    std::string GoodName(const Thing& good, Ware ware) const;

private:
    const Catalog& catalog_;
    std::unordered_set<std::string> shared_;  // names that more than one sort of thing goes by
};

// Where the credits came from and where they went: what the ledger adds up, one entry for each purpose
// that has any. First what brought credits in, then what cost some, the most first either way. The ledger's
// first credits and all of these make its last.
struct Purpose {
    const char* name;  // "Goods sold"
    const char* note;  // what that takes in, a sentence
    double credits = 0.0;
    bool about = false;  // some of it was worked out from the listed prices, or is left over from that (Ledger::Guessed)
};
std::vector<Purpose> PurposesOf(const Ledger& ledger);

}  // namespace fl
