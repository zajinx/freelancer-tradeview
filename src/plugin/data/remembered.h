// The saves the plugin remembers: computer.db, in the plugin's own folder.
//
// The game keeps no history and writes over its autosave again and again. Here every save is kept as
// it was read, so that what was flown can be told long after the file itself is gone. What happened
// between the saves is not kept but worked out again each time: it depends on the install's prices and
// names, and on rules that get better.
//
// Kept of a save is its whole snapshot (fldata/snapshot.h). What a list of the saves needs has columns
// of its own; the rest is packed (snapshot_code.h), for most saves as the difference to the one before it.
// Which one a save follows is kept too: finding that out takes looking at many others.
//
// The file is not believed about how the saves hang together: only their bytes have a checksum. The list is put in
// order here, a save that follows what it cannot follow is given its place anew, and no way from one row to
// another is followed for longer than it can be.
//
// One thread at a time may use this, and it must not be the one the game draws on. Several copies
// of the game may use the same file at once.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "fldata/lineage.h"
#include "fldata/snapshot.h"
#include "store/db.h"

namespace tv::data {

class Remembered {
public:
    explicit Remembered(std::filesystem::path file) : file_(std::move(file)) {}

    // Opens the file, or makes it, and reads the list of what is in it. The first time in a session
    // everything in it is read once to see that it is sound: a file that is not is set aside and a new
    // one started (tv::store::Db::Open), and a save that does not read back is left out (LeftOut).
    // The text of the result is for the log, also after a success.
    store::Result Open();
    // Lets go of the file and of the list. Nothing is held between one use and the next.
    void Close();
    bool IsOpen() const { return db_.IsOpen(); }
    // Whether the file is to blame for what failed (tv::store::Examine). Only while it is closed.
    store::Result Examine() const;
    // The next Open() reads everything once more, as the first one did: after Status::Damaged.
    void CheckAgain() { checked_ = false; }

    // Every save, in the order of their stamps (as fl::ReadSnapshots has them). The snapshots in this list
    // have only what the columns hold: file, content, savedAt, written, gameSeconds, and of the pilot name,
    // system, base, money, rank, title, description, missionNum and secondsPlayed.
    const std::vector<fl::Snapshot>& List() const { return list_; }
    // The whole snapshot of one of the list. Status::Damaged if it does not read back although it did before: the next
    // Open() looks at all of them again, and leaves it out.
    store::Result Whole(int save, fl::Snapshot* out);
    // How they hang together: what fl::TraceLineage makes of the whole snapshots, but that the memory was there when
    // most were made and knows their order whatever the clock said (fl::Milestone::witnessed).
    // `current` is the career of the save made last of those that came from `folder` (FolderMark) or have one of
    // the contents in `here`; if there are none, or none are asked for, of all. Its line ends with that save: what was flown
    // on from there in another folder is a branch.
    fl::Lineage Lineage(uint32_t folder = 0, const std::unordered_set<uint64_t>& here = {}) const;
    int LeftOut() const { return static_cast<int>(broken_.size()); }

    // A save that was read from a file, and what the file was then: when it was last written
    // (fl::file_time_type's count) and how long.
    struct Arrival {
        fl::Snapshot save;
        int64_t written = 0;
        int64_t size = 0;
        uint32_t folder = 0;  // the save folder it was in, as FolderMark has it; 0: not said
        int64_t taken = 0;    // when it was read, in the same count; 0: now. (For the tests.)
    };
    // Whether the save in that file is one of the list, by the file's name, time and length; and which content it has.
    bool Knows(const std::string& file, int64_t written, int64_t size, uint64_t* content = nullptr) const;
    // Takes in those it does not have yet, and says how many those were. All of them, or none.
    store::Result Add(std::vector<Arrival> arrivals, int* added);

    // After a fault that was caught while this was being used: closes the file, if that can be done
    // (tv::store::Db::CloseAfterFault), and touches nothing else. This cannot be used again.
    bool CloseAfterFault() { return db_.CloseAfterFault(); }

    // The file, its folder left out, for the log.
    std::string Name() const;
    const std::filesystem::path& File() const { return file_; }

private:
    // What the list has beside the snapshot.
    struct Row {
        int64_t id = 0;
        int64_t parent = 0;  // the save it follows; 0 where a career begins
        int64_t base = 0;    // the save its bytes are the difference to; 0: they are whole
        int64_t written = 0, size = 0;
        int64_t taken = 0;   // when it was read
        uint32_t folder = 0;
    };

    store::Result GiveNumbers();
    store::Result Load();
    static bool WasHeldUp(const Row& row, const Row& other, const fl::Milestone& others);
    store::Result FindBroken();
    store::Result Settle();
    void LeaveOutBroken();
    int At(int64_t id) const;
    store::Result Bytes(int save, const std::string** out);
    store::Result FindParent(int save, const fl::Snapshot& whole, int64_t* parent);
    store::Result Insert(const Arrival& arrival);
    store::Result ParentsAfter(int save);
    store::Result ParentsOf(std::vector<int> saves);
    store::Result ParentOf(int save, bool* changed);
    store::Result WriteParent(int save);
    store::Result WriteReplaced();
    store::Result Mend(const std::vector<const Arrival*>& arrivals);

    std::filesystem::path file_;
    store::Db db_;
    store::Statement bytesOf_;
    bool prepared_ = false;
    int64_t version_ = 0;                   // changes when another copy of the game writes
    bool checked_ = false;                  // the file has been read through in this session
    bool thorough_ = false;                 // reading it through takes unpacking too: a save read back and did not unpack
    std::unordered_set<int64_t> broken_;    // saves that do not read back

    std::vector<fl::Snapshot> list_;
    std::vector<Row> rows_;                 // one for each of the list
    std::vector<fl::Milestone> stones_;     // and what the rule of lineage.h goes by
    fl::Clock clock_;
    bool clockMoved_ = false;               // since a save was taken in the others count as made at other times
    int64_t newest_ = 0;                    // the greatest id in the file
    std::vector<int64_t> replaced_;         // saves that have another parent here than in the file, where it cannot be right
    std::unordered_map<int64_t, int> at_;   // where in the list an id is
    std::unordered_map<uint64_t, int64_t> known_;  // the id of every content, those that are left out included

    // The bytes of the last few that were asked for: the next one asked for is mostly the difference to one of those.
    struct Kept {
        int64_t id = 0;
        std::string bytes;
    };
    std::vector<Kept> kept_;
    size_t nextKept_ = 0;
};

// The lineage that belongs to those parents, one for each snapshot in the order they were made; -1
// where a career begins. It is the second half of fl::TraceLineage.
fl::Lineage LineageOf(const std::vector<int>& parents);

// A number for a save folder, never 0, by which its saves are told from those of another install. It is
// not the path itself, which has the name of whoever plays in it: the file may be sent along with a report of a bug.
uint32_t FolderMark(const std::filesystem::path& folder);

}  // namespace tv::data
