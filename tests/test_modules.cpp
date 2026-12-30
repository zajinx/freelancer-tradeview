// The ship's computer in its six levels (src/fldata/modules.h): which of them an install knows, which a save has aboard,
// and which pages are locked for it.
#include "testing.h"

#include <algorithm>
#include <filesystem>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/flhash.h"
#include "fldata/modules.h"
#include "fldata/ini_reader.h"
#include "fldata/pilot.h"
#include "fulldata.h"
#include "modules_install.h"

namespace {

using fl::Module;

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    std::string error;
    if (!built)
        CHECK(built = fl::BuildIndex(MiniExe(), &index, &error));
    return index;
}

std::vector<uint32_t> Aboard(const char* save)
{
    fl::Pilot pilot;
    std::string text, error;
    CHECK(fl::LoadPilot(FixtureSaves() / save, &pilot, &error, &text));
    CHECK(!text.empty());
    return fl::ItemsAboard(text);
}

// The levels with that mark: "1 3".
std::string Names(const fl::Modules& modules, bool fl::Modules::One::*mark)
{
    std::string names;
    for (const fl::ModuleInfo& info : fl::kModules)
        if (modules.of[static_cast<int>(info.module)].*mark)
            names += (names.empty() ? "" : " ") + std::string(info.nickname).substr(std::string("tv_computer_mk").size());
    return names;
}
std::string Locked(const fl::Modules& modules) { return Names(modules, &fl::Modules::One::locked); }
std::string Known(const fl::Modules& modules) { return Names(modules, &fl::Modules::One::known); }
std::string Has(const fl::Modules& modules) { return Names(modules, &fl::Modules::One::aboard); }

std::vector<uint32_t> Ids(std::initializer_list<const char*> nicknames)
{
    std::vector<uint32_t> ids;
    for (const char* nickname : nicknames)
        ids.push_back(fl::CreateId(nickname));
    return ids;
}

}  // namespace

// Lowest first, each a level above the one before, and each with a page of its own to add.
TEST(modules_the_list_has_the_six_levels_in_their_order)
{
    std::set<std::string> texts;
    for (int i = 0; i < fl::kModuleCount; ++i) {
        const fl::ModuleInfo& info = fl::kModules[i];
        const std::string level = std::to_string(i + 1);
        CHECK_EQ(static_cast<int>(info.module), i);
        CHECK_EQ(fl::LevelOf(info.module), i + 1);
        CHECK_EQ(std::string(info.nickname), "tv_computer_mk" + level);
        CHECK_EQ(std::string(info.name), "Ship's Computer Mk" + level);
        CHECK_EQ(fl::LevelName(info.module), "Mk" + level);
        CHECK(std::string(info.does).size() > 40);
        texts.insert(info.does);
    }
    CHECK_EQ(texts.size(), static_cast<size_t>(fl::kModuleCount));
    CHECK_EQ(fl::LevelOf(Module::None), 0);
    // What the user's table has: Log, Trade Routes, Map, Reputation, Black Market, Market.
    const Module order[] = {Module::Log, Module::Trade, Module::Nav, Module::Rep, Module::Smuggle, Module::Market};
    for (int i = 0; i < fl::kModuleCount; ++i)
        CHECK_EQ(fl::LevelOf(order[i]), i + 1);
}

// Without the pack nothing is known and nothing locked, whatever the save has, or if there is none.
TEST(modules_an_install_without_them_locks_nothing)
{
    const std::vector<uint32_t> nothing, one = Ids({"tv_computer_mk3"});
    for (const std::vector<uint32_t>* aboard : {static_cast<const std::vector<uint32_t>*>(nullptr), &nothing, &one}) {
        const fl::Modules modules = fl::FindModules(Mini(), aboard, false);
        CHECK(!modules.AnyKnown());
        CHECK_EQ(Locked(modules), std::string());
        CHECK_EQ(modules.saveRead, aboard != nullptr);
    }
}

TEST(modules_an_install_with_all_six)
{
    const std::vector<uint32_t> nothing;
    const fl::Modules modules = fl::FindModules(modules_install::All(), &nothing, false);
    CHECK_EQ(Known(modules), std::string("1 2 3 4 5 6"));
    CHECK_EQ(Locked(modules), std::string("1 2 3 4 5 6"));
    CHECK(modules.Locked(Module::Nav) && modules.Locked(Module::Market) && !modules.Locked(Module::None));
    for (const fl::Modules::One& one : modules.of) {
        CHECK(one.good >= 0 && one.equipment >= 0);
        CHECK(modules_install::All().goods.goods[static_cast<size_t>(one.good)].nickname == modules_install::All().goods.equipment[static_cast<size_t>(one.equipment)].nickname);
    }
}

// What the install does not know could not be bought either: a page that needs that level stays on.
TEST(modules_an_install_with_some_of_them_locks_only_those)
{
    const std::vector<uint32_t> nothing;
    const fl::Modules modules = fl::FindModules(modules_install::Some(), &nothing, false);
    CHECK(modules.AnyKnown());
    CHECK_EQ(Known(modules), std::string("1 3"));
    CHECK_EQ(Locked(modules), std::string("1 3"));
}

// The rule itself, for every set of levels that can be aboard: every page up to the highest is on, those above it are off. The others
// that are aboard, below it, change nothing, and neither does which of them is fitted and which lies in the hold.
TEST(modules_the_highest_level_aboard_decides)
{
    for (int aboardBits = 0; aboardBits < 64; ++aboardBits)
        for (const bool highestFitted : {false, true}) {
            std::string save = "[Player]\r\n", above, has;
            int highest = 0;
            for (int level = 1; level <= 6; ++level)
                highest = aboardBits >> (level - 1) & 1 ? level : highest;
            for (int level = 1; level <= 6; ++level) {
                const std::string number = std::to_string(fl::CreateId("tv_computer_mk" + std::to_string(level)));
                if (aboardBits >> (level - 1) & 1) {
                    save += (level == highest) == highestFitted ? "equip = " + number + ", , 1\r\n" : "cargo = " + number + ", 1, , , 0\r\n";
                    has += (has.empty() ? "" : " ") + std::to_string(level);
                }
                if (level > highest)
                    above += (above.empty() ? "" : " ") + std::to_string(level);
            }
            const std::vector<uint32_t> aboard = fl::ItemsAboard(save);
            const fl::Modules modules = fl::FindModules(modules_install::All(), &aboard, false);
            CHECK_EQ(Has(modules), has);
            CHECK_EQ(modules.level, highest);
            CHECK_EQ(Locked(modules), above);
        }
}

// A level the install does not know, or that nobody sells there, is worth no less once it is aboard.
TEST(modules_a_level_the_install_does_not_have_counts_when_it_is_aboard)
{
    const std::vector<uint32_t> sixth = Ids({"tv_computer_mk6"}), second = Ids({"tv_computer_mk2"});
    CHECK_EQ(Locked(fl::FindModules(modules_install::Some(), &sixth, false)), std::string());
    const fl::Modules modules = fl::FindModules(modules_install::Some(), &second, false);
    CHECK_EQ(modules.level, 2);
    CHECK_EQ(Locked(modules), std::string("3"));  // that one is of the third level, and Mk2 is not enough
}

TEST(modules_fitted_in_the_hold_and_sold_again)
{
    std::vector<uint32_t> aboard = Aboard("modules/1-recorder-fitted.fl");
    fl::Modules modules = fl::FindModules(modules_install::All(), &aboard, false);
    CHECK(modules.saveRead);
    CHECK_EQ(Has(modules), std::string("1"));
    CHECK_EQ(Locked(modules), std::string("2 3 4 5 6"));

    aboard = Aboard("modules/2-nav-in-the-hold.fl");
    modules = fl::FindModules(modules_install::All(), &aboard, false);
    CHECK_EQ(Has(modules), std::string("1 3"));
    CHECK_EQ(Locked(modules), std::string("4 5 6"));  // Mk3 has Trade Routes in it, though nobody bought Mk2

    aboard = Aboard("modules/3-nav-sold-again.fl");
    modules = fl::FindModules(modules_install::All(), &aboard, false);
    CHECK_EQ(Has(modules), std::string("1"));
    CHECK_EQ(Locked(modules), std::string("2 3 4 5 6"));
    CHECK_EQ(Locked(fl::FindModules(modules_install::Some(), &aboard, false)), std::string("3"));
}

// modules = all: on, whatever the data and the save say, and with no save at all.
TEST(modules_all_of_them_on_if_the_player_wants_it)
{
    const std::vector<uint32_t> nothing;
    const fl::Modules modules = fl::FindModules(modules_install::All(), &nothing, true);
    CHECK_EQ(Known(modules), std::string("1 2 3 4 5 6"));
    CHECK_EQ(Locked(modules), std::string());
    CHECK_EQ(Locked(fl::FindModules(modules_install::All(), nullptr, true)), std::string());
}

// With the pack and no save that says so nobody knows what is aboard: no page is locked on that.
TEST(modules_without_a_save_lock_nothing)
{
    const fl::Modules modules = fl::FindModules(modules_install::Some(), nullptr, false);
    CHECK(!modules.saveRead);
    CHECK_EQ(Known(modules), std::string("1 3"));
    CHECK_EQ(Has(modules), std::string());
    CHECK_EQ(modules.level, 0);
    CHECK_EQ(Locked(modules), std::string());
}

// The pack by halves, in every way there is: of its three files one or two are gone, or freelancer.ini names only some of them, as
// after another mod has written that list anew. Only a level that can be bought and put aboard is asked for.
TEST(modules_half_a_pack_locks_nothing)
{
    const std::vector<uint32_t> nothing;
    for (const bool byLines : {false, true})
        for (int parts = 0; parts < 8; ++parts) {
            const std::string some = std::string(parts & 1 ? "equip " : "") + (parts & 2 ? "goods " : "") + (parts & 4 ? "market" : "");
            fl::Index index;
            std::string error;
            const std::string name = std::string("half-") + (byLines ? "lines-" : "files-") + std::to_string(parts);
            CHECK(fl::BuildIndex((byLines ? modules_install::Make("all", name, "equip goods market", some) : modules_install::Make("all", name, some)) / "EXE", &index, &error));
            const fl::Modules modules = fl::FindModules(index, &nothing, false);
            CHECK_EQ(Known(modules), std::string(parts & 3 ? "1 2 3 4 5 6" : ""));
            CHECK_EQ(Locked(modules), std::string(parts == 7 ? "1 2 3 4 5 6" : ""));
        }
}

// The same for one level among others: nobody has it, or traders only take it.
TEST(modules_one_that_no_base_sells_is_not_asked_for)
{
    const std::vector<uint32_t> nothing;
    fl::Index index = modules_install::All();
    const int first = index.goods.FindGood("tv_computer_mk1"), third = index.goods.FindGood("tv_computer_mk3");
    for (fl::BaseMarket& market : index.markets.bases) {
        market.goods.erase(std::remove_if(market.goods.begin(), market.goods.end(), [first](const fl::MarketGood& line) { return line.good == first; }), market.goods.end());
        for (fl::MarketGood& line : market.goods)
            line.sells = line.sells && line.good != third;
    }
    CHECK_EQ(Known(fl::FindModules(index, &nothing, false)), std::string("1 2 3 4 5 6"));
    CHECK_EQ(Locked(fl::FindModules(index, &nothing, false)), std::string("2 4 5 6"));
}

// Nor is one that is sold only where no ship can land (landing.h): its page could never be opened. One such base among others changes nothing.
TEST(modules_one_that_is_sold_only_where_nobody_can_land_is_not_asked_for)
{
    const std::vector<uint32_t> nothing;
    fl::Index index = modules_install::All();
    const auto shut = [&](const char* base) { index.universe.bases[static_cast<size_t>(index.universe.FindBase(base))].docks = 0; };
    CHECK_EQ(Locked(fl::FindModules(index, &nothing, false)), std::string("1 2 3 4 5 6"));
    shut("Dd01_01_Base");  // the only one with Mk4 and Mk6, and the third with Mk3
    CHECK_EQ(Known(fl::FindModules(index, &nothing, false)), std::string("1 2 3 4 5 6"));
    CHECK_EQ(Locked(fl::FindModules(index, &nothing, false)), std::string("1 2 3 5"));
    shut("Bb01_01_Base");
    CHECK_EQ(Locked(fl::FindModules(index, &nothing, false)), std::string("1 2 3"));
}

TEST(modules_items_aboard_are_those_of_the_player_alone)
{
    const std::vector<uint32_t> items = fl::ItemsAboard("[Before]\ncargo = one, 1\n[Player]\nequip = two, HpGun01, 1\nEQUIP = 2147483700\nequip =\ncargo = three, 2, , , 0\ncargo = four, 0\ncargo = five\n"
                                                        "cargo = 99999999999, 1\nbase_equip = six, , 1\nbase_cargo = seven, 1\n[MsnSolarSave]\nequip = eight, , 1\ncargo = nine, 1\n");
    CHECK(items == (std::vector<uint32_t>{fl::CreateId("two"), 2147483700u, fl::CreateId("three")}));
    CHECK(fl::ItemsAboard("[Player]\r\ncargo = 2186300868, 1, , , 0") == std::vector<uint32_t>{2186300868u});  // the last line, cut off after it
    CHECK(fl::ItemsAboard("").empty());
    CHECK(fl::ItemsAboard("no save at all").empty());
}

// A save that breaks off tells everything or nothing, wherever it does: never that something is missing which stood in what is lost.
TEST(modules_a_save_cut_off_anywhere_tells_all_or_nothing)
{
    for (const char* save : {"modules/3-nav-sold-again.fl", "pilot-docked.fl"}) {
        fl::Pilot pilot;
        std::string text, error;
        CHECK(fl::LoadPilot(FixtureSaves() / save, &pilot, &error, &text));
        std::vector<uint32_t> whole, some;
        CHECK(fl::ReadAboard(text, &whole));
        CHECK(!whole.empty() && whole == fl::ItemsAboard(text));
        size_t tells = 0;
        for (size_t length = 0; length < text.size(); ++length) {
            some = {1u};
            const bool told = fl::ReadAboard(std::string_view(text).substr(0, length), &some);
            tells += told;
            if (some != (told ? whole : std::vector<uint32_t>()) || told != (length >= text.find("[mPlayer]") + 8)) {  // "[mPlayer": the reader needs no more
                CHECK_EQ(length, text.size());
                break;
            }
        }
        CHECK(tells > 0 && tells < text.size());
    }
    std::vector<uint32_t> none;
    CHECK(!fl::ReadAboard("[mPlayer]\nsys_visited = 1\n", &none));
    CHECK(!fl::ReadAboard("[mPlayer]\nsys_visited = 1\n[Player]\nequip = 5, , 1\n", &none));
    CHECK(none.empty());
}

// Of the saves in a folder the one is asked first that everything else in the plugin goes by.
TEST(modules_the_first_save_asked_is_the_newest)
{
    fl::SaveFile newest, spoke;
    std::vector<uint32_t> aboard;
    CHECK(fl::NewestSave(FixtureSaves() / "modules", &newest));
    CHECK(fl::NewestAboard(FixtureSaves() / "modules", nullptr, &aboard, &spoke));
    CHECK(spoke.path == newest.path && spoke.written == newest.written && spoke.size == newest.size);
    CHECK(!aboard.empty());
    CHECK(!fl::NewestAboard(FixtureSaves() / "modules", &newest, &aboard, &spoke));  // and none is newer than that
    CHECK(aboard.empty());
    CHECK(!fl::NewestAboard(FixtureSaves() / "no such folder", nullptr, &aboard, &spoke));
    CHECK(!fl::NewestAboard(std::filesystem::path(), nullptr, &aboard, &spoke));
}

// The pilot's own saves: every one the game has written tells, and so does what a new game begins with.
TEST(modules_every_real_save_tells)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return;
    int saves = 0;
    std::error_code ec;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, ec)) {
        if (!fl::EqualsNoCase(fl::PathText(entry.path().extension()), ".fl"))
            continue;
        fl::Pilot pilot;
        std::string text, error;
        std::vector<uint32_t> aboard;
        CHECK(fl::LoadPilot(entry.path(), &pilot, &error, &text));
        CHECK(fl::ReadAboard(text, &aboard));
        CHECK(!aboard.empty());
        ++saves;
    }
    CHECK(saves > 0);
}

// A save the original game scrambled has the same things aboard as the same save in plain text.
TEST(modules_a_scrambled_save_has_the_same_aboard)
{
    const std::vector<uint32_t> plain = Aboard("pilot-docked.fl");
    CHECK(plain.size() > 4);
    CHECK(Aboard("pilot-docked-scrambled.fl") == plain);
}

// It sits beside real armor. Whatever the dealer does with the old one when a better one is bought, takes it back or lays one of the two in
// the hold, the better one counts.
TEST(modules_beside_real_armor_and_wherever_the_dealer_puts_it)
{
    const char* const saves[] = {
        "equip = 2723858309, , 1\r\nequip = 3172439495, , 1\r\n",                         // the old one taken back
        "equip = 2723858309, , 1\r\nequip = 3172429255, , 1\r\ncargo = 3172439495, 1, , , 0\r\n",  // the old one still fitted
        "equip = 3172439495, , 1\r\ncargo = 3172429255, 1, , , 0\r\n",                    // the old one in the hold
        "cargo = 2635534791, 1, , 0.618437, 0\r\ncargo = 3172439495, 1, , , 0\r\ncargo = 3172429255, 2, , , 0\r\n",  // moved to another ship
    };
    for (const char* const save : saves) {
        const std::vector<uint32_t> aboard = fl::ItemsAboard(std::string("[Player]\r\n") + save + "cargo = 2596081674, 6, , , 0\r\n");
        const fl::Modules modules = fl::FindModules(modules_install::All(), &aboard, false);
        CHECK_EQ(modules.level, 4);
        CHECK_EQ(Locked(modules), std::string("5 6"));
    }
}

// The numbers the game writes into a save for them.
TEST(modules_the_numbers_a_save_has_for_them)
{
    const uint32_t numbers[] = {2635534791u, 3172429255u, 2635561415u, 3172439495u, 2635563463u, 3172466119u};
    for (const fl::ModuleInfo& info : fl::kModules)
        CHECK_EQ(fl::CreateId(info.nickname), numbers[static_cast<int>(info.module)]);
}

// The game has been seen to write such a number without a sign. With one it would be the same item all the same, and paid for.
TEST(modules_a_number_with_a_sign_is_the_same_module)
{
    CHECK(fl::ItemsAboard("[Player]\nequip = -1659432505, , 1\ncargo = -1659405881, 1, , , 0\n") == Ids({"tv_computer_mk1", "tv_computer_mk3"}));
    for (const fl::ModuleInfo& info : fl::kModules) {
        const std::string number = std::to_string(static_cast<int32_t>(fl::CreateId(info.nickname)));
        CHECK(number[0] == '-');
        const std::vector<uint32_t> aboard = fl::ItemsAboard("[Player]\r\ncargo = " + number + ", 1, , , 0\r\n");
        const fl::Modules modules = fl::FindModules(modules_install::All(), &aboard, false);
        CHECK(!modules.Locked(info.module));
        CHECK_EQ(modules.level, fl::LevelOf(info.module));
    }
    CHECK(fl::ItemsAboard("[Player]\nequip = -1\nequip = -2147483648\nequip = -2147483649\nequip = -4294967297\nequip = -0\n") == (std::vector<uint32_t>{0xFFFFFFFFu, 0x80000000u}));
    CHECK(fl::ItemsAboard("[Player]\nequip = -\nequip = -12a\nequip = 1-2\n") == Ids({"-", "-12a", "1-2"}));  // names, if odd ones
}

// Capitals make no difference to the game, neither in its data nor in a save.
TEST(modules_are_told_by_nickname_whatever_its_letters)
{
    const std::vector<uint32_t> aboard = fl::ItemsAboard("[Player]\nequip = TV_Computer_MK3, , 1\n");
    CHECK_EQ(Has(fl::FindModules(modules_install::All(), &aboard, false)), std::string("3"));
}

// Whatever kind of thing a pack makes of a level: a good with another name than the thing it stands for, either way
// round, or a thing no base can trade.
TEST(modules_a_good_may_be_called_otherwise_than_its_equipment)
{
    fl::Index index;
    const auto equipment = [&index](const char* nickname) {
        fl::Equipment one;
        one.nickname = nickname;
        index.goods.equipmentIndex[nickname] = static_cast<int>(index.goods.equipment.size());
        index.goods.equipment.push_back(one);
    };
    const auto good = [&index](const char* nickname, const char* what) {
        fl::Good one;
        one.nickname = nickname;
        one.equipment = what;
        index.goods.goodIndex[nickname] = static_cast<int>(index.goods.goods.size());
        index.goods.goods.push_back(one);
    };
    equipment("some_gun");
    equipment("tv_computer_mk3");
    equipment("chip_two");
    equipment("tv_computer_mk4");
    good("some_gun", "some_gun");
    good("three_for_sale", "tv_computer_mk3");
    good("tv_computer_mk2", "chip_two");
    index.markets.bases.resize(1);
    for (int i = 0; i < 3; ++i) {
        fl::MarketGood line;
        line.good = i;
        line.sells = true;
        index.markets.bases[0].goods.push_back(line);
    }
    std::vector<uint32_t> aboard = Ids({"some_gun"});
    fl::Modules modules = fl::FindModules(index, &aboard, false);
    CHECK_EQ(Known(modules), std::string("2 3 4"));
    CHECK_EQ(Locked(modules), std::string("2 3"));
    CHECK_EQ(modules.of[static_cast<int>(Module::Nav)].good, 1);
    CHECK_EQ(modules.of[static_cast<int>(Module::Trade)].equipment, 2);
    CHECK_EQ(modules.of[static_cast<int>(Module::Rep)].good, -1);
    aboard = Ids({"three_for_sale", "chip_two"});
    modules = fl::FindModules(index, &aboard, false);
    CHECK_EQ(Has(modules), std::string("2 3"));
    CHECK_EQ(Locked(modules), std::string());
}

// The game's own words where it has any, else ours; never a nickname.
TEST(modules_names_and_descriptions)
{
    const std::vector<uint32_t> nothing;
    const fl::Index& index = modules_install::All();
    const fl::Modules modules = fl::FindModules(index, &nothing, false);
    CHECK_EQ(fl::ModuleName(index, modules, Module::Nav), std::string("Alpha Computer Mk3"));
    CHECK_EQ(fl::ModuleText(index, modules, Module::Nav), std::string("Charts for every ship. It shows where the lanes go."));  // its name, which the card begins with, is not said again
    CHECK_EQ(fl::ModuleName(index, modules, Module::Log), std::string("Ship's Computer Mk1"));
    CHECK_EQ(fl::ModuleText(index, modules, Module::Log), std::string(fl::kModules[static_cast<int>(Module::Log)].does));
    CHECK_EQ(fl::ModuleText(index, modules, Module::Trade), std::string(fl::kModules[static_cast<int>(Module::Trade)].does));
    CHECK_EQ(fl::ModuleName(index, modules, Module::None), std::string());
    const fl::Modules none = fl::FindModules(Mini(), &nothing, false);
    CHECK_EQ(fl::ModuleName(Mini(), none, Module::Market), std::string("Ship's Computer Mk6"));
}