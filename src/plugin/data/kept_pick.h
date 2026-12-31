// What the player has picked, kept in a small file beside the log until the game is started again: a route of Trade Routes, a
// load they have aboard and where it is to go, or a run of Black Market. The file is there as long as something is picked, and
// is deleted with the pick. The data thread alone touches it; the window hands over what is picked and gets back what was.
#pragma once

#include <filesystem>
#include <memory>
#include <string>

namespace tv::data {

// By the nicknames of the game's files, for the numbers of an index are another's after a mod has been installed.
struct KeptPick {
    enum class Kind { None, Route, RoundTrip, Hold, Run };
    Kind kind = Kind::None;
    std::string pilot;  // whose it is: the name in the save that was the newest then; empty if there was none
    std::string good, from, to;  // `from` is empty for a load from the hold: it goes from where the pilot is
    int units = 0;               // of a route; a load is as large as it is
    std::string goodBack;        // of a round trip; empty if nothing was worth carrying back
    int unitsBack = 0;
    int hold = 0;                // what the units were worked out with
    double credits = 0.0;
    bool gatesOnly = false;      // the setting it was found under
    std::string way;             // of a run: "shortest", "quietest", "balanced"

    bool operator==(const KeptPick& other) const;
};

// As it stands in the file, and back. False, with the reason, for anything that is not such a file, whole and of this version.
std::string KeptPickText(const KeptPick& pick);
bool ReadKeptPickText(const std::string& text, KeptPick* pick, std::string* problem);

// No file is no pick, and no problem.
bool LoadKeptPick(const std::filesystem::path& file, KeptPick* pick, std::string* problem);
// Writes it beside itself first, so that there is always a whole one; without a pick the file goes.
bool SaveKeptPick(const std::filesystem::path& file, const KeptPick& pick, std::string* problem);

// --- between the window and the data thread (game_data.cpp) ----------------------------------------------
// What was picked when the game was left. Null until it has been looked for, which is done before the index is there.
std::shared_ptr<const KeptPick> GetKeptPick();
// Has the data thread keep this one from now on. Returns at once.
void StoreKeptPick(const KeptPick& pick);

}  // namespace tv::data
