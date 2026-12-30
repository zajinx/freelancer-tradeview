// The pilot's history: what happened on every flight of the career being played, what trade brought,
// how every faction's regard went, and what was flown and then gone back on.
//
// It is worked out from the player's save games (fldata: snapshot.h, lineage.h, events.h, ledger.h)
// on the background thread that reads them, at the same moments as the pilot's log (Career in
// game_data.h), and handed out finished: a History never changes once it is there. The saves are
// only ever read.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "fldata/economy.h"
#include "fldata/events.h"
#include "fldata/ledger.h"

namespace tv::data {

struct History {
    int version = 0;  // goes up each time the history has been worked out again

    // Where the saves behind it came from.
    enum class Source {
        Saves,     // the files in the save folder: a file that was written over since is not in it
        Database,  // those, and the ones the plugin has remembered itself
    };
    Source source = Source::Saves;
    // Why what the plugin has remembered is not in it, for the player to read: a sentence or two. Empty if it is, and if it is
    // switched off. (Source::Saves alone does not tell the two apart.)
    std::string withoutMemory;
    // Saves that could not be read, a sentence each. Those the plugin has remembered itself and cannot read back any
    // more are in one sentence, the last, however many they are (`leftOut`): there is no file to name.
    std::vector<std::string> problems;
    int leftOut = 0;

    // Every save there is, of every career, in the order of their stamps. Whatever refers to a save
    // here does it by its place in this list: `line`, OffLine, fl::Flight::first and last.
    struct Moment {
        std::string file;            // "AutoSave.fl"
        std::string title;           // the name the player typed, or the game's own; empty if it has neither
        uint64_t savedAt = 0;        // fl::Snapshot::savedAt
        std::string written;         // the same to read: "2026-12-26 19:04"; empty if not known
        double secondsPlayed = 0.0;
        double credits = 0.0;
        int level = 0;
        fl::Place place;
        int career = -1;             // which career it belongs to, by number
        bool onLine = false;         // on that career's line, so not gone back on
        // By the computer's clock it was made before the save it follows here. The clock was taken to be wrong about that, which is
        // likely and not known: the flight may have been flown again, and what it follows given up. See Flight::againstClock.
        bool againstClock = false;
        // Known for the saves of the career being played, those gone back on included; the saves of
        // another career are never read whole.
        std::string shipName;        // as in fl::Situation: the game's name for it, or its nickname; empty if not known
        int kills = -1;              // ships destroyed until then; -1 if not known
        int missionsDone = -1;       // and missions done
    };
    std::vector<Moment> moments;
    int careers = 0;                 // how many the saves tell of

    // --- the career being played: that of the save made last, of those from the folder the game uses ----
    std::string pilot;               // the pilot's name
    int career = -1;                 // its number; -1 if there are no saves
    std::vector<int> line;           // its saves, from the first by way of the one made last to where that leads

    // The flights along that line, in the order they were flown. The last one can be under way still
    // (Flight::State::InSpace), or be no flight yet but what was done at the base (OnBase).
    std::vector<fl::Flight> flights;
    fl::Ledger ledger;               // over the whole line
    fl::EconomyPast past;            // what the living market (economy.h) has to know of it, as of its last save

    // How every faction regarded the pilot: standing[f][i] is that of Factions::factions[f] in the save
    // moments[line[i]], whose secondsPlayed says where that goes on a chart. 0 for a faction the save
    // does not list, as in fl::Situation::Standing.
    std::vector<std::vector<double>> standing;

    // What was flown and then gone back on: an older save was loaded. None of it is in the flights,
    // the ledger or the standings above.
    struct OffLine {
        int from = -1;                    // the save it left from, on the line or on another of these
        std::vector<int> moments;         // the saves made on it, in the order they were made
        std::vector<fl::Flight> flights;  // from there on
    };
    std::vector<OffLine> offLine;    // in the order they began
    int flightsOffLine = 0;          // how many flights those have; what was only done at a base is not one
};

// Null until the history has been worked out for the first time. One without saves (`moments` is empty)
// stands for "there is none": no save game yet, or none that could be read.
std::shared_ptr<const History> GetHistory();

// --- for the background thread, and for the tests ------------------------------------------------------

// The history those snapshots make. They have to be in the order they were made, as fl::ReadSnapshots
// gives them. Leaves version, source and problems as they are in a new History.
History MakeHistory(const fl::Catalog& catalog, const std::vector<fl::Snapshot>& snapshots);

// Gathers the snapshots, works the history out and publishes it. The folder may be empty: none was
// found, which makes an empty history. The index has to stay where it is from the first call on.
void WorkOutHistory(const fl::Index& index, const std::filesystem::path& saveFolder);

// After working it out has failed: if there is no history at all yet, an empty one takes its place, so
// that nothing waits for it. One that is there stays.
void StandInForHistory();

}  // namespace tv::data
