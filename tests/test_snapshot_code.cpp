// A snapshot as bytes, and the difference between two of them (src/plugin/data/snapshot_code.h).
#include "testing.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <random>

#include "fixture_saves.h"
#include "fulldata.h"
#include "plugin/data/snapshot_code.h"
#include "told.h"

namespace {

using tv::data::Checksum;
using tv::data::Difference;
using tv::data::Pack;
using tv::data::Rebuild;
using tv::data::Unpack;

// What the database has in columns of its own, taken over from the snapshot itself.
fl::Snapshot WithColumnsOf(const fl::Snapshot& save)
{
    fl::Snapshot columns;
    columns.file = save.file;
    columns.content = save.content;
    columns.savedAt = save.savedAt;
    columns.gameSeconds = save.gameSeconds;
    columns.pilot.name = save.pilot.name;
    columns.pilot.system = save.pilot.system;
    columns.pilot.base = save.pilot.base;
    columns.pilot.money = save.pilot.money;
    columns.pilot.rank = save.pilot.rank;
    columns.pilot.title = save.pilot.title;
    columns.pilot.description = save.pilot.description;
    columns.pilot.missionNum = save.pilot.missionNum;
    columns.pilot.secondsPlayed = save.pilot.secondsPlayed;
    return columns;
}

// How the snapshot differs from what comes back after packing it; empty if it does not.
std::string LostByPacking(const fl::Snapshot& save)
{
    fl::Snapshot back = WithColumnsOf(save);
    if (!Unpack(Pack(save), &back))
        return "it does not unpack";
    return FirstDifference(Told(save), Told(back));
}

std::vector<fl::Snapshot> EveryFixture()
{
    std::vector<fl::Snapshot> saves;
    std::error_code ec;
    for (std::filesystem::recursive_directory_iterator it(FixtureSaves(), ec), end; !ec && it != end; it.increment(ec)) {
        fl::Snapshot save;
        std::string error;
        if (it->path().extension() == L".fl" && fl::LoadSnapshot(it->path(), &save, &error))
            saves.push_back(std::move(save));
    }
    return saves;
}

// One with something in every place, awkward values among them.
fl::Snapshot Full()
{
    fl::Snapshot save;
    fl::Pilot& p = save.pilot;
    p.ship = 0xFFFFFFFFu;
    p.cargo = {{1, 5}, {0x80000000u, 2147483647}, {1, 5}};
    p.standing = {{"li_n_grp", -0.87294}, {"", 0.91}, {std::string(300, 'x'), -0.0}, {"odd", 1.0 / 3.0}, {"far", 1e300}, {"tiny", 5e-324}};
    p.lockedGates = {7, 0, 0xFFFFFFFFu, 9000};
    p.kills = -3;
    p.missionsDone = 12;
    p.mission = "Mission_06";
    save.visited.systems = {3, 1, 2};
    save.visited.bases = {0xFFFFFFFEu};
    save.fitted = {{5, "HpWeapon01", 0.25}, {6, "", 1.0}};
    save.hold = {{1, 5, 1.0, false}, {2, 1, 0.123456789, true}};
    save.parts = {{"port wing", 0.5}};
    save.hull = 0.75;
    save.killsByShip = {{9, 4}, {2, 1}};
    save.missionsDone = {{7, 3}};
    save.missionsFailed = {{1, 1}};
    save.missionsGivenUp = {{2, 2}, {3, 0}};
    save.storyMission = true;
    save.worthGoal = 12345.678;
    save.job = {"DestroyMission", 1, 2, 3, 4, 5000.0, 1.5};
    fl::LogText line;
    line.id = 131834;
    line.values = {{'F', 196846}, {'d', 0}};
    fl::LogText part;
    part.id = 5;
    part.values = {{'M', 1}};
    part.parts = {line};
    line.parts = {part, part};
    save.log = {line, part};
    save.map = {{0, -1}, {0, 5}, {1, 31}, {0xFFFFFFFFu, 65}};
    save.x = -30500.25;
    save.y = 0.1;
    save.z = 1e9;
    save.room = 77;
    save.affiliation = "br_n_grp";
    return save;
}

std::string Noise(std::mt19937* dice, size_t length, int letters)
{
    std::string text;
    for (size_t i = 0; i < length; ++i)
        text += static_cast<char>((*dice)() % static_cast<unsigned>(letters));
    return text;
}

}  // namespace

TEST(snapshot_code_gives_back_everything_that_was_packed)
{
    CHECK_EQ(LostByPacking(fl::Snapshot()), std::string());
    CHECK_EQ(LostByPacking(Full()), std::string());
    const std::vector<fl::Snapshot> saves = EveryFixture();
    CHECK(saves.size() > 20);
    for (const fl::Snapshot& save : saves)
        CHECK_EQ(LostByPacking(save), std::string());

    // Nothing comes out different because it was filled in another order.
    fl::Snapshot one = Full(), other = Full();
    other.pilot.lockedGates.clear();
    other.pilot.lockedGates.rehash(500);
    for (const uint32_t gate : {9000u, 0xFFFFFFFFu, 0u, 7u})
        other.pilot.lockedGates.insert(gate);
    CHECK(Pack(one) == Pack(other));

    // What has a column is not in the bytes, and what is in the save already stays.
    fl::Snapshot back;
    back.pilot.name = "Trent";
    back.savedAt = 5;
    back.map = {{1, 1}};  // of what is packed, nothing of before is left
    CHECK(Unpack(Pack(fl::Snapshot()), &back));
    CHECK(back.pilot.name == "Trent" && back.savedAt == 5 && back.map.empty());
    one.pilot.money = 5.0;
    CHECK(Pack(one) == Pack(other));
}

TEST(snapshot_code_refuses_bytes_that_are_none_of_its_own)
{
    const std::string bytes = Pack(Full());
    fl::Snapshot save;
    CHECK(!bytes.empty() && Unpack(bytes, &save));
    if (bytes.empty())
        return;
    CHECK(!Unpack(std::string_view(), &save));
    for (size_t length = 0; length < bytes.size(); ++length)
        CHECK(!Unpack(std::string_view(bytes).substr(0, length), &save));
    CHECK(!Unpack(bytes + "x", &save));
    CHECK(!Unpack("\xFF" + bytes.substr(1), &save));  // of a kind that a newer version may write
    std::mt19937 dice(1);
    for (int i = 0; i < 20000; ++i) {  // whatever it makes of these, it comes back from it
        std::string broken = bytes;
        for (int hits = 0; hits < 3; ++hits)
            broken[dice() % broken.size()] = static_cast<char>(dice());
        Unpack(broken, &save);
    }
}

TEST(snapshot_code_difference_leads_from_one_to_the_other)
{
    const auto leads = [](const std::string& from, const std::string& to) {
        std::string back = "something else";
        return Rebuild(from, Difference(from, to), &back) && back == to;
    };
    CHECK(leads("", ""));
    CHECK(leads("", "abc"));
    CHECK(leads("abc", ""));
    CHECK(leads("abc", "abc"));
    CHECK(leads(std::string(5000, 'a'), std::string(7000, 'a')));
    std::mt19937 dice(2);
    for (int i = 0; i < 600; ++i) {
        const int letters = i % 3 == 0 ? 2 : i % 3 == 1 ? 20 : 256;
        const std::string from = Noise(&dice, dice() % 900, letters);
        std::string to = from;
        for (unsigned change = dice() % 12; change > 0; --change) {
            const size_t at = to.empty() ? 0 : dice() % to.size();
            if (dice() % 2 != 0)
                to.insert(at, Noise(&dice, dice() % 40, letters));
            else
                to.erase(at, dice() % 40);
        }
        CHECK(leads(from, to));
        CHECK(leads(from, Noise(&dice, dice() % 900, letters)));
    }
}

TEST(snapshot_code_difference_is_small_where_little_changed)
{
    std::mt19937 dice(3);
    const std::string from = Noise(&dice, 20000, 256);
    CHECK(Difference(from, from).size() < 12);
    std::string to = from;
    to.insert(5000, "new here");
    to.erase(12000, 30);
    to[17000] = static_cast<char>(to[17000] + 1);
    CHECK(Difference(from, to).size() < 60);
}

TEST(snapshot_code_difference_that_does_not_fit_is_refused)
{
    std::mt19937 dice(4);
    const std::string from = Noise(&dice, 3000, 30);
    std::string to = from;
    to.insert(100, "abcdef");
    to.erase(2000, 50);
    const std::string difference = Difference(from, to);
    std::string back;
    CHECK(!difference.empty() && Rebuild(from, difference, &back) && back == to);
    if (difference.empty())
        return;
    CHECK(!Rebuild(from.substr(0, 500), difference, &back));  // it copies from beyond the end
    CHECK(!Rebuild(from, "", &back));
    for (size_t length = 0; length < difference.size(); ++length)
        CHECK(!Rebuild(from, std::string_view(difference).substr(0, length), &back) || back != to);
    for (int i = 0; i < 20000; ++i) {
        std::string broken = difference;
        broken[dice() % broken.size()] = static_cast<char>(dice());
        if (Rebuild(from, broken, &back) && back != to)
            CHECK(Checksum(back) != Checksum(to));
    }
}

TEST(snapshot_code_checksum_tells_of_a_single_bit)
{
    std::mt19937 dice(5);
    for (const size_t length : {size_t(1), size_t(3), size_t(4), size_t(5), size_t(1000)}) {
        std::string bytes = Noise(&dice, length, 256);
        const uint32_t sum = Checksum(bytes);
        CHECK_EQ(Checksum(bytes), sum);
        for (size_t bit = 0; bit < length * 8; ++bit) {
            bytes[bit / 8] = static_cast<char>(bytes[bit / 8] ^ (1 << (bit % 8)));
            CHECK(Checksum(bytes) != sum);
            bytes[bit / 8] = static_cast<char>(bytes[bit / 8] ^ (1 << (bit % 8)));
        }
    }
    CHECK(Checksum(std::string(4, '\0')) != Checksum(std::string(5, '\0')));
}

TEST(full_snapshot_code_with_the_real_saves)
{
    std::filesystem::path folder;
    if (!fulldata::Saves(&folder))
        return;
    const std::vector<fl::Snapshot> saves = fl::ReadSnapshots(folder, nullptr);
    CHECK(!saves.empty());
    size_t whole = 0, longest = 0, differences = 0;
    double packing = 0.0, unpacking = 0.0, comparing = 0.0, rebuilding = 0.0;
    const auto since = [](std::chrono::steady_clock::time_point started) {
        return std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - started).count();
    };
    std::string before;
    for (const fl::Snapshot& save : saves) {
        CHECK_EQ(LostByPacking(save), std::string());
        auto started = std::chrono::steady_clock::now();
        const std::string bytes = Pack(save);
        packing += since(started);
        fl::Snapshot back;
        started = std::chrono::steady_clock::now();
        CHECK(Unpack(bytes, &back));
        unpacking += since(started);
        whole += bytes.size();
        longest = std::max(longest, bytes.size());
        started = std::chrono::steady_clock::now();
        const std::string difference = Difference(before, bytes);
        comparing += since(started);
        if (!before.empty())
            differences += difference.size();
        std::string rebuilt;
        started = std::chrono::steady_clock::now();
        CHECK(Rebuild(before, difference, &rebuilt) && rebuilt == bytes);
        rebuilding += since(started);
        before = bytes;
    }
    const double count = static_cast<double>(saves.size());
    std::printf("    %zu saves: %.0f bytes whole (the longest %zu), %.0f as the difference to the one before\n", saves.size(),
                static_cast<double>(whole) / count, longest, static_cast<double>(differences) / (count - 1.0));
    std::printf("    each: packing %.0f us, difference %.0f us, rebuilding %.0f us, unpacking %.0f us\n", packing / count, comparing / count,
                rebuilding / count, unpacking / count);
}
