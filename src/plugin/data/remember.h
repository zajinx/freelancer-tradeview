// What the plugin's data thread does so that nothing the game saves is lost to the history (memory.h),
// even after the game has written over the file: every save is taken into the plugin's own memory
// (computer.db, see remembered.h) soon after it was written, whether anybody looks at the window or not.
// WorkOutHistory then makes the history of what is remembered and what is in the save folder together.
//
// For the data thread alone, as WorkOutHistory is.
#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>

namespace tv::data {

// Where computer.db is, or will be: the folder of the plugin's log. An empty path: nothing is remembered
// and no such file is looked at, which is how it is until this is called.
void RememberIn(const std::filesystem::path& folder);

// A look at the save folder, for every couple of seconds: it takes no more than listing the folder while
// nothing has changed. A save that is new there, and has been left alone for a second, is taken in.
// True if one was that the history did not have yet; or if the history was made without the memory, which somebody
// else had the file of just then, and it can be used again. Then the history is to be made anew.
bool RememberNewSaves(const std::filesystem::path& saveFolder);

// How long to wait for that look, going by when the last one was and not by how long nothing else has woken the thread:
// with the window open something does every second. 0: it is time. All in milliseconds.
constexpr uint32_t UntilNextLook(uint64_t last, uint64_t now, uint32_t every)
{
    return now - last >= every ? 0 : every - static_cast<uint32_t>(now - last);
}

// After a fault that was caught: if that was while the memory was in use, its file is still open, and stays so for
// everybody (a backup, a second copy of the game, the player who wants to delete it). Closes it, unless the fault
// was in SQLite itself. The memory is left alone from then on in either case. Does nothing if there was no such fault.
void LetGoOfMemory();

// How long a memory that could not be used is left in peace before the next look tries again: so long, unless the
// second says otherwise, which is for the tests.
constexpr std::chrono::milliseconds kRetryMemoryAfter = std::chrono::seconds(30);
void RetryMemoryAfter(std::chrono::milliseconds wait);

}  // namespace tv::data
