// The game's data, read once on a background thread, and what the newest save game says about
// the player (where they have been, who they are, what they fly), looked at again whenever asked.
#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "fldata/image.h"
#include "fldata/lore.h"
#include "fldata/modules.h"
#include "fldata/pilot.h"
#include "fldata/universe.h"
namespace fl { struct Index; }

namespace tv::data {

// The folder that holds Freelancer.exe and freelancer.ini, which names everything else. Empty if
// it could not be found.
std::filesystem::path GameExeFolder();

enum class State { NotStarted, Loading, Ready, Failed };

// Starts the background thread. Call once the game is drawing; later calls do nothing.
void Start();
State GetState();
// Null until the state is Ready. The index then stays where it is for the rest of the session.
const fl::Index* GetIndex();
const char* FailureText();

// What the newest save game says. `known` is what the trade tabs are limited to while
// show = visited; the pilot is there whichever way that is set.
struct Scope {
    fl::Known known;        // the parts of the universe the save lists as visited
    int version = 0;        // goes up each time a newer save game has been read
    bool haveSave = false;  // false: no save game could be read, so nothing counts as visited
    std::string saveName;   // "AutoSave.fl"
    std::string savedAt;    // when it was written, local time: "17:26", or "14 Dec 17:26" if that was not today
    unsigned systems = 0;   // how much is known
    unsigned bases = 0;
    bool havePilot = false; // false: the save could not be read for the pilot either
    fl::Situation pilot;    // who is flying, where, in what, as of that save
    int storyReached = -1;  // how far into the story they are (fl::StoryReached); -1 if not known
    fl::Modules modules;    // which levels of the ship's computer are aboard, and which pages are off for want of one
    bool storyPath = false; // the story is showing them the way to its next meeting (fl::StoryPathWaiting)
};

// Null until the data is ready.
std::shared_ptr<const Scope> GetScope();
// Has the background thread look for a newer save game. Returns at once.
void LookForNewerSave();

// The goods' pictures, read from the game's icon files after the index. Kept for the session.
struct IconSet {
    std::vector<fl::Image> pictures;
    std::vector<int> ofGood;  // per good of the index: which picture, or -1 for none
};
const IconSet* GetIcons();  // null until they have been read

// The picture behind the game's own universe map (the Sirius sector with its clouds and its
// grid), read from the game's files after the goods' pictures. Kept for the session.
const fl::Image* GetMapPicture();  // null until it has been looked for; empty (width 0) if it cannot be read

// What people at the bases say and what their news screens show. Read after the pictures and
// kept for the session.
const fl::Lore* GetLore();  // null until it has been read

// Every save game of the player, in the order they were played: the pilot's log.
struct CareerSave {
    std::string fileName;   // "AutoSave.fl"
    std::string written;    // local time: "2026-12-26 19:04"
    std::string title;      // what the save is called: the name the player typed, or the game's own
    fl::Situation pilot;    // the pilot as of that save
};
struct Career {
    std::vector<CareerSave> saves;
    int version = 0;        // goes up each time the saves have been read again
};
std::shared_ptr<const Career> GetCareer();  // null until the saves have been read

// The game's own interface sounds, ready to play: each a complete PCM WAV file in memory, already
// at the loudness it is to play at. Empty where the game has no such sound or it could not be read.
enum class Cue { Open, Close, Tab, Select, Hover };
constexpr int kCueCount = 5;
struct SoundSet {
    std::string wav[kCueCount];
    unsigned milliseconds[kCueCount] = {};
};
const SoundSet* GetSounds();  // null until they have been read, and for good if sounds are off
}  // namespace tv::data
