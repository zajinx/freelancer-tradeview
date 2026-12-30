// The ship's computer: a thing a pilot buys and has aboard, sold in six levels, Mk1 to Mk6. Each level switches on one
// page of the window more than the one below it. The levels come with a data pack that a player may add to the game. An
// install without that pack knows none of them, and then no page needs one.
//
// They are told by their nicknames alone: what kind of item they are (a repair droid, a gun, a commodity) does not matter here.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "index.h"
#include "savegame.h"

namespace fl {

// A level by the page it adds, lowest first: Mk1 has the Log, Mk2 Trade Routes too, and so on.
enum class Module { None = -1, Log, Trade, Nav, Rep, Smuggle, Market };
constexpr int kModuleCount = 6;
constexpr int LevelOf(Module module) { return static_cast<int>(module) + 1; }  // 1 to 6; 0 for None
std::string LevelName(int level);                                              // "Mk3"
inline std::string LevelName(Module module) { return LevelName(LevelOf(module)); }

struct ModuleInfo {
    Module module;
    const char* nickname;
    const char* name;  // what it is called where the game's data has no name for it
    const char* does;  // what it is for, where the game's data does not describe it
};
// All six, each at the place its number says.
extern const ModuleInfo kModules[kModuleCount];

// What there is to know about the levels in one install and one save.
struct Modules {
    struct One {
        bool known = false;   // this install's data has the item
        int good = -1;        // what a base sells it as (GoodsData::goods); -1 if there is no such good
        int equipment = -1;   // GoodsData::equipment; -1 if there is no such entry
        bool sold = false;    // at least one base sells it where a ship can land (landing.h)
        bool aboard = false;  // the pilot has it, fitted or in the hold, as of the save that was read; also where this install has none
        bool locked = false;  // its page is off (see FindModules)
        bool operator==(const One& other) const;
    };
    One of[kModuleCount];
    int level = 0;            // the highest that is aboard, 1 to 6; 0: none, or not known. It decides
    bool saveRead = false;    // false: no save has said yet what is aboard
    bool older = false;       // the newest save could not be read: this is as of an older one
    bool operator==(const Modules& other) const;

    // None, and any page that needs no module, is never locked.
    bool Locked(Module module) const { return module != Module::None && of[static_cast<int>(module)].locked; }
    bool AnyKnown() const;
};

// Everything the player of a save has on board, by hash: what is fitted to the ship (equip) and what is in the hold
// (cargo, if there is any of it). Both lists are in [Player]; both write a thing as the hash of its nickname or, in
// Restart.fl and saves made by hand, as the nickname itself. The hash is taken with a sign too: the game has been seen to
// write it without, but one that was paid for must not lock a page over a sign.
// Not read are base_equip and base_cargo, which only a server keeps: no save of a single player has them, and they
// tell of what was aboard when the pilot landed, sold since or not.
std::vector<uint32_t> ItemsAboard(std::string_view saveText);

// The same, but only from a save that tells: what it says of the player has to be there to its end, which is where [mPlayer]
// begins. Of a save that breaks off before that nobody can say what is missing from it. False then, and *out is empty.
bool ReadAboard(std::string_view saveText, std::vector<uint32_t>* out);

// What is aboard as of the newest save in the folder that tells. Newest first as NewestSave has it: not Restart.fl, and one dated ahead
// of the clock after all the others. `than`: only saves newer than that one are asked; it need not be there any more. *save
// is the one that spoke. False if none does.
bool NewestAboard(const std::filesystem::path& folder, const SaveFile* than, std::vector<uint32_t>* aboard, SaveFile* save);

// Works out which pages are locked. `aboard`: what is aboard, from a save that tells; null if there is none. `all`: the player
// wants every page without buying anything.
//
// The highest level aboard decides, whatever else is aboard and whichever of them is fitted: every page up to it is on. What the
// dealer does with the old computer when a better one is bought makes no difference so.
//
// A page is locked only on positive knowledge, and every doubt leaves it open. All of this has to be so: the install has the
// very level that adds the page, as a good and as the equipment that is; at least one base that a ship can land at sells it; a save said
// what is aboard; and that is no level as high. Half a pack, a level nobody can get to, or a save nobody can read, would else lock a
// page that nothing opens.
Modules FindModules(const Index& index, const std::vector<uint32_t>* aboard, bool all);

// What that level is called and what it does, in the words of the game's data, or ours where it has none.
std::string ModuleName(const Index& index, const Modules& modules, Module module);
std::string ModuleText(const Index& index, const Modules& modules, Module module);

}  // namespace fl