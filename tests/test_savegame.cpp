#include "testing.h"

#include <windows.h>

#include <chrono>
#include <fstream>
#include <iterator>

#include "fixture_install.h"
#include "fixture_saves.h"
#include "fldata/flhash.h"

namespace {

namespace fs = std::filesystem;

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void Write(const fs::path& path, const std::string& bytes, std::chrono::minutes age)
{
    {
        std::ofstream out(path, std::ios::binary);
        out << bytes;
    }
    fs::last_write_time(path, fs::file_time_type::clock::now() - age);
}

// An empty folder of its own for a test, under the build's mini install.
fs::path Scratch(const char* name)
{
    const fs::path folder = MiniInstall() / "scratch" / name;
    std::error_code ec;
    fs::remove_all(folder, ec);
    fs::create_directories(folder, ec);
    return folder;
}

fl::Visited Read(const char* name)
{
    fl::Visited visited;
    std::string error;
    CHECK(fl::LoadVisited(FixtureSaves() / name, &visited, &error));
    return visited;
}

fl::Universe MiniUniverse()
{
    fl::GameFiles files;
    fl::Universe universe;
    std::string error;
    fl::LocateGameFiles(MiniExe(), &files, &error);
    fl::LoadUniverse(files, &universe, &error);
    return universe;
}

int JumpIndex(const fl::Universe& universe, const char* nickname)
{
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        if (universe.jumps[i].nickname == nickname)
            return static_cast<int>(i);
    return -1;
}

}  // namespace

TEST(save_lists_the_systems_entered_the_bases_landed_on_and_the_holes_found)
{
    const fl::Visited two = Read("two-systems.fl");
    CHECK_EQ(two.systems.size(), size_t(2));
    CHECK(two.systems.count(fl::CreateId("Aa01")) == 1 && two.systems.count(fl::CreateId("Bb01")) == 1);
    CHECK_EQ(two.bases.size(), size_t(2));
    CHECK(two.bases.count(fl::CreateId("Aa01_01_Base")) == 1 && two.bases.count(fl::CreateId("Bb01_01_Base")) == 1);
    CHECK_EQ(two.holes.size(), size_t(0));

    const fl::Visited four = Read("four-systems.fl");
    CHECK_EQ(four.systems.size(), size_t(4));
    CHECK_EQ(four.bases.size(), size_t(4));
    CHECK_EQ(four.holes.size(), size_t(1));
    CHECK(four.holes.count(fl::CreateId("Cc01_to_Dd01_hole")) == 1);
}

TEST(save_scrambled_the_way_the_original_game_writes_it_reads_the_same)
{
    const std::string scrambled = Bytes(FixtureSaves() / "two-systems-scrambled.fl");
    CHECK(scrambled.compare(0, 4, "FLS1") == 0);
    CHECK(fl::DecodeSave(scrambled) == Bytes(FixtureSaves() / "two-systems.fl"));

    const fl::Visited plain = Read("two-systems.fl");
    const fl::Visited decoded = Read("two-systems-scrambled.fl");
    CHECK(decoded.systems == plain.systems);
    CHECK(decoded.bases == plain.bases);
    CHECK_EQ(decoded.bases.size(), size_t(2));
}

TEST(save_decoding_leaves_plain_text_as_it_is)
{
    CHECK_EQ(fl::DecodeSave("\r\n[Player]\r\nname = Trent\r\n"), std::string("\r\n[Player]\r\nname = Trent\r\n"));
    CHECK_EQ(fl::DecodeSave(""), std::string(""));
    CHECK_EQ(fl::DecodeSave("FLS"), std::string("FLS"));  // too short to be the mark and anything else
}

TEST(save_of_a_new_game_has_nothing_visited)
{
    fl::Visited visited;
    visited.bases.insert(1);  // whatever was there before is replaced
    std::string error;
    CHECK(fl::LoadVisited(FixtureSaves() / "new-game.fl", &visited, &error));
    CHECK(visited.systems.empty() && visited.bases.empty() && visited.holes.empty());
}

TEST(save_that_is_some_other_file_is_refused)
{
    fl::Visited visited;
    std::string error;
    CHECK(!fl::LoadVisited(FixtureSaves() / "not-a-save.fl", &visited, &error));
    CHECK(!error.empty());
    error.clear();
    CHECK(!fl::LoadVisited(FixtureSaves() / "no-such-file.fl", &visited, &error));
    CHECK(!error.empty());
    CHECK(!fl::ParseVisited("", &visited, &error));
}

TEST(newest_save_is_the_one_written_last)
{
    const fs::path folder = Scratch("newest");
    const std::string save = Bytes(FixtureSaves() / "two-systems.fl");
    Write(folder / "Save1a01.fl", save, std::chrono::minutes(90));
    Write(folder / "AutoSave.fl", save + "\r\n", std::chrono::minutes(10));
    Write(folder / "Save1a02.fl", save, std::chrono::minutes(30));
    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    CHECK_EQ(newest.path.filename().string(), std::string("AutoSave.fl"));
    CHECK_EQ(newest.size, static_cast<uintmax_t>(save.size() + 2));
    CHECK(fs::file_time_type::clock::now() - newest.written > std::chrono::minutes(9));
    CHECK(fs::file_time_type::clock::now() - newest.written < std::chrono::minutes(11));
}

TEST(newest_save_is_not_one_dated_in_the_future)
{
    // A save copied from a machine whose clock runs ahead, or left over from before the clock was
    // set back, would otherwise win over everything the game writes until the clock catches up.
    const fs::path folder = Scratch("future");
    Write(folder / "Save1.fl", "x", std::chrono::minutes(-24 * 60));
    Write(folder / "AutoSave.fl", "xy", std::chrono::minutes(1));
    Write(folder / "Save2.fl", "x", std::chrono::minutes(40));
    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    CHECK_EQ(newest.path.filename().string(), std::string("AutoSave.fl"));
    // Where every save is dated ahead, the latest of them still stands, as it always did.
    const fs::path ahead = Scratch("all-future");
    Write(ahead / "Save1.fl", "x", std::chrono::minutes(-120));
    Write(ahead / "Save2.fl", "x", std::chrono::minutes(-300));
    CHECK(fl::NewestSave(ahead, &newest));
    CHECK_EQ(newest.path.filename().string(), std::string("Save2.fl"));
}

TEST(newest_save_never_counts_restart_fl_or_other_files)
{
    const fs::path folder = Scratch("restart");
    Write(folder / "Save1a02.fl", "x", std::chrono::minutes(30));
    Write(folder / "restart.FL", "x", std::chrono::minutes(1));  // newer, and not spelled the usual way
    Write(folder / "notes.txt", "x", std::chrono::minutes(0));
    fs::create_directories(folder / "Folder.fl");
    fl::SaveFile newest;
    CHECK(fl::NewestSave(folder, &newest));
    CHECK_EQ(newest.path.filename().string(), std::string("Save1a02.fl"));
}

TEST(newest_save_says_when_there_is_none)
{
    fl::SaveFile newest;
    CHECK(!fl::NewestSave(Scratch("empty"), &newest));
    CHECK(!fl::NewestSave(MiniInstall() / "scratch" / "no-such-folder", &newest));
    const fs::path onlyRestart = Scratch("only-restart");
    Write(onlyRestart / "Restart.fl", "x", std::chrono::minutes(1));
    CHECK(!fl::NewestSave(onlyRestart, &newest));
}

// Windows allows file names that are no valid text: half of a pair of UTF-16 units, for one. A file
// like that in the save folder must not cost the player everything else in the window.
TEST(newest_save_can_have_a_name_that_is_no_valid_text)
{
    const fs::path folder = Scratch("odd-name");
    const fs::path odd = folder / (std::wstring(L"Save") + static_cast<wchar_t>(0xD83D) + L".fl");
    Write(folder / "Save1.fl", "x", std::chrono::minutes(30));
    Write(odd, "xy", std::chrono::minutes(1));
    CHECK(fs::exists(odd));
    fl::SaveFile newest;
    std::string threw;
    bool found = false;
    try {
        found = fl::NewestSave(folder, &newest);
    } catch (const std::exception& e) {
        threw = e.what();
    }
    CHECK_EQ(threw, std::string());
    CHECK(found && newest.path == odd);
}

TEST(save_with_such_a_name_that_cannot_be_read_is_refused_with_a_reason)
{
    const fs::path folder = Scratch("odd-name-unreadable");
    const std::wstring name = std::wstring(L"Save") + static_cast<wchar_t>(0xD83D);
    Write(folder / (name + L".fl"), "[Something]\r\nelse = 1\r\n", std::chrono::minutes(1));
    for (const fs::path& file : {folder / (name + L".fl"), folder / (name + L"2.fl")}) {  // not a save game; not there at all
        fl::Visited visited;
        std::string error, threw;
        bool read = true;
        try {
            read = fl::LoadVisited(file, &visited, &error);
        } catch (const std::exception& e) {
            threw = e.what();
        }
        CHECK_EQ(threw, std::string());
        CHECK(!read);
        CHECK(error.find("Save\xEF\xBF\xBD") != std::string::npos);  // the bad place comes out as U+FFFD
    }
}

TEST(save_folder_is_in_my_games_under_documents)
{
    const fs::path exe = Scratch("exe-plain");  // no flplusplus.ini: the original game's folder name
    CHECK(fl::SaveFolder(exe, "C:/Users/someone/Documents") ==
          fs::path("C:/Users/someone/Documents") / "My Games" / "Freelancer" / "Accts" / "SinglePlayer");
}

TEST(save_folder_follows_flplusplus_ini)
{
    const fs::path named = Scratch("exe-named");
    Write(named / "flplusplus.ini", "; Settings file\r\n[flplusplus]\r\nlod_scale = 15\r\nsave_folder_name = FreelancerHD\r\nsave_in_directory = false\r\n",
          std::chrono::minutes(1));
    CHECK(fl::SaveFolder(named, "D:/Docs") == fs::path("D:/Docs") / "My Games" / "FreelancerHD" / "Accts" / "SinglePlayer");

    const fs::path inGame = Scratch("exe-in-game") / "EXE";
    fs::create_directories(inGame);
    Write(inGame / "flplusplus.ini", "[flplusplus]\r\nsave_folder_name = Whatever\r\nsave_in_directory = true\r\n", std::chrono::minutes(1));
    CHECK(fs::weakly_canonical(fl::SaveFolder(inGame, "D:/Docs")) ==
          fs::weakly_canonical(inGame.parent_path() / "SAVE" / "Accts" / "SinglePlayer"));
}

// The ini may have been written by a text editor that knows nothing of UTF-8. A name that is no
// valid UTF-8 is then in the system's own code page, which is also how flplusplus reads the file.
TEST(save_folder_name_may_be_in_the_systems_own_code_page)
{
    const auto folder = [](const char* scratch, const std::string& name, std::string* threw) {
        const fs::path exe = Scratch(scratch);
        Write(exe / "flplusplus.ini", "[flplusplus]\r\nsave_folder_name = " + name + "\r\n", std::chrono::minutes(1));
        try {
            return fl::SaveFolder(exe, "D:/Docs");
        } catch (const std::exception& e) {
            *threw = e.what();
            return fs::path();
        }
    };
    wchar_t grave[4] = L"";
    CHECK_EQ(MultiByteToWideChar(CP_ACP, 0, "\xE8", 1, grave, 4), 1);
    std::string threw;
    CHECK(folder("exe-ansi", "Pi\xE8" "ce", &threw) == fs::path("D:/Docs") / "My Games" / (std::wstring(L"Pi") + grave[0] + L"ce") / "Accts" / "SinglePlayer");
    CHECK_EQ(threw, std::string());
    CHECK(folder("exe-utf8", "Pi\xC3\xA8" "ce", &threw) == fs::path("D:/Docs") / "My Games" / L"Pi\u00E8ce" / "Accts" / "SinglePlayer");
    CHECK_EQ(threw, std::string());
}

// The window shows where the log is. The C runtime's %ls gives up on such a name; this does not.
TEST(path_text_has_every_letter_a_folder_can_have)
{
    CHECK_EQ(fl::PathText(L"C:\\Users\\Ra\u021Bu\\TradeView.log"), std::string("C:\\Users\\Ra\xC8\x9Bu\\TradeView.log"));
}

TEST(known_marks_the_systems_and_bases_of_the_save)
{
    const fl::Universe universe = MiniUniverse();
    const fl::Known known = KnownFrom(universe, "two-systems.fl");
    CHECK_EQ(known.systems.size(), universe.systems.size());
    CHECK_EQ(known.bases.size(), universe.bases.size());
    CHECK_EQ(known.jumps.size(), universe.jumps.size());
    CHECK(known.System(universe.FindSystem("Aa01")));
    CHECK(known.System(universe.FindSystem("Bb01")));
    CHECK(!known.System(universe.FindSystem("Cc01")));
    CHECK(known.Base(universe.FindBase("Aa01_01_Base")));
    CHECK(known.Base(universe.FindBase("Bb01_01_Base")));
    CHECK(!known.Base(universe.FindBase("Cc01_01_Base")));
    CHECK(!known.Base(-1) && !known.System(99) && !known.Jump(-1));
}

TEST(known_gates_between_known_systems_count_but_jump_holes_must_have_been_found)
{
    const fl::Universe universe = MiniUniverse();
    const fl::Known known = KnownFrom(universe, "four-systems.fl");
    CHECK(known.Jump(JumpIndex(universe, "Aa01_to_Bb01")));
    CHECK(known.Jump(JumpIndex(universe, "Cc01_to_Bb01")));
    CHECK(known.Jump(JumpIndex(universe, "Cc01_to_Dd01_hole")));   // found
    CHECK(known.Jump(JumpIndex(universe, "Dd01_to_Cc01_hole")));   // its other side
    CHECK(!known.Jump(JumpIndex(universe, "Aa01_to_Cc01_hole")));  // both systems known, the hole never found
    CHECK(!known.Jump(JumpIndex(universe, "Cc01_to_Aa01_hole")));
    CHECK(!known.Jump(JumpIndex(universe, "Dd01_airlock")));       // leads to a system never entered
    CHECK(!known.Jump(JumpIndex(universe, "Ee01_airlock")));

    const fl::Known two = KnownFrom(universe, "two-systems.fl");
    CHECK(two.Jump(JumpIndex(universe, "Aa01_to_Bb01")));
    CHECK(!two.Jump(JumpIndex(universe, "Bb01_to_Cc01")));
}

TEST(known_a_base_landed_on_makes_its_system_known)
{
    const fl::Universe universe = MiniUniverse();
    const fl::Known known = KnownFrom(universe, "base-without-system.fl");
    CHECK(known.Base(universe.FindBase("Cc01_01_Base")));
    CHECK(known.System(universe.FindSystem("Cc01")));
    CHECK(!known.System(universe.FindSystem("Bb01")));
}

TEST(known_nothing_for_a_new_game)
{
    const fl::Universe universe = MiniUniverse();
    const fl::Known known = KnownFrom(universe, "new-game.fl");
    CHECK_EQ(known.systems.size(), universe.systems.size());
    for (size_t i = 0; i < universe.systems.size(); ++i)
        CHECK(!known.System(static_cast<int>(i)));
    for (size_t i = 0; i < universe.jumps.size(); ++i)
        CHECK(!known.Jump(static_cast<int>(i)));
}

TEST(hops_with_a_known_part_go_only_through_it)
{
    const fl::Universe universe = MiniUniverse();
    const int aa = universe.FindSystem("Aa01"), bb = universe.FindSystem("Bb01"), cc = universe.FindSystem("Cc01"),
              dd = universe.FindSystem("Dd01"), ee = universe.FindSystem("Ee01");

    const fl::Known four = KnownFrom(universe, "four-systems.fl");
    fl::JumpFilter filter;
    filter.known = &four;
    const fl::HopTable hops = fl::CountHops(universe, filter);
    CHECK_EQ(hops.Count(aa, cc), 2);   // by the gates: the hole between them was never found
    CHECK_EQ(hops.Count(aa, dd), 3);
    CHECK_EQ(hops.Count(dd, aa), 3);
    CHECK_EQ(hops.Count(dd, ee), -1);  // never been there
    const std::vector<int> path = fl::ShortestPath(universe, aa, dd, filter);
    CHECK_EQ(path.size(), size_t(4));
    if (path.size() == 4)
        CHECK(path[0] == aa && path[1] == bb && path[2] == cc && path[3] == dd);

    const fl::Known two = KnownFrom(universe, "two-systems.fl");
    filter.known = &two;
    CHECK_EQ(fl::CountHops(universe, filter).Count(aa, bb), 1);
    CHECK_EQ(fl::CountHops(universe, filter).Count(aa, cc), -1);
    CHECK(fl::ShortestPath(universe, aa, cc, filter).empty());
}
