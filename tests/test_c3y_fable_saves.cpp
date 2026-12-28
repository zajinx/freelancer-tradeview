// c3y-fable: which texts are taken for a whole save after the second round of fixes, on the player's own saves (read only):
// every one of them and Restart.fl must read; one that is all there but written a little differently must read; and one
// that is really cut short must be refused, or lack nothing but closed gates.
#include "testing.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "fldata/savegame.h"
#include "fldata/snapshot.h"
#include "fulldata.h"
#include "plugin/data/snapshot_code.h"

namespace {

namespace fs = std::filesystem;

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// All the snapshot says but the closed gates, and what the memory has columns of its own for.
std::string AllButGates(fl::Snapshot save)
{
    save.pilot.lockedGates.clear();
    return tv::data::Pack(save) + "|" + save.pilot.name + "|" + save.pilot.system + "|" + save.pilot.base + "|" + std::to_string(save.pilot.money) + "|" +
           std::to_string(save.pilot.secondsPlayed) + "|" + std::to_string(save.pilot.rank) + "|" + save.pilot.title + "|" + std::to_string(save.pilot.description) + "|" +
           std::to_string(save.pilot.missionNum) + "|" + std::to_string(save.savedAt) + "|" + std::to_string(save.gameSeconds);
}

}  // namespace

TEST(c3y_saves_the_players_own_all_read_and_cut_short_ones_do_not)
{
    fs::path folder;
    if (!fulldata::Saves(&folder))
        return;
    int files = 0, read = 0, withoutLineEnd = 0, withUnixLines = 0, withoutGates = 0, withSpaces = 0;
    size_t cuts = 0, taken = 0, lackMore = 0, mostLacking = 0, takenBeforeGates = 0, takenNoLineEnd = 0;
    std::string firstLack;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (_wcsicmp(it->path().extension().c_str(), L".fl") != 0)
            continue;
        ++files;
        const std::string name = it->path().filename().string();
        const std::string text = fl::DecodeSave(Bytes(it->path()));
        fl::Snapshot whole;
        std::string error;
        const bool good = fl::ParseSnapshot(text, &whole, &error);
        read += good;
        if (!good) {
            std::printf("    %s is NOT READ: %s\n", name.c_str(), error.c_str());
            continue;
        }
        const std::string all = AllButGates(whole);

        // All there, written a little differently.
        fl::Snapshot other;
        std::string trimmed = text;
        while (!trimmed.empty() && (trimmed.back() == '\n' || trimmed.back() == '\r'))
            trimmed.pop_back();
        withoutLineEnd += fl::ParseSnapshot(trimmed, &other, &error) && AllButGates(other) == all && other.pilot.lockedGates == whole.pilot.lockedGates;
        std::string unixLines;
        for (const char letter : text)
            if (letter != '\r')
                unixLines += letter;
        withUnixLines += fl::ParseSnapshot(unixLines, &other, &error) && AllButGates(other) == all;
        withSpaces += fl::ParseSnapshot(text + "\r\n\r\n", &other, &error) && AllButGates(other) == all;
        const size_t gates = text.find("[locked_gates]");
        // Restart.fl, which the history leaves out, has [locked_gates] before its [Group] sections: there the front part is no whole save.
        const bool gatesLast = gates != std::string::npos && text.find("\n[", gates) == std::string::npos;
        if (gatesLast)
            withoutGates += fl::ParseSnapshot(std::string_view(text).substr(0, gates), &other, &error) && AllButGates(other) == all;
        else
            ++withoutGates;
        if (!gatesLast)
            std::printf("    %s: [locked_gates] is not its last section; without its last line end it is %s\n", name.c_str(),
                        fl::ParseSnapshot(trimmed, &other, &error) ? "read" : "refused");

        // Cut short: at every byte of the last 3,000 and of the 600 around where [locked_gates] begins, and in strides before.
        for (size_t length = text.size() - 1; length > 0; --length) {
            const bool near = text.size() - length <= 3000 || (gates != std::string::npos && length + 300 >= gates && length <= gates + 300);
            if (!near)
                length -= std::min<size_t>(length - 1, 96);
            ++cuts;
            fl::Snapshot part;
            if (!fl::ParseSnapshot(std::string_view(text).substr(0, length), &part, nullptr))
                continue;
            ++taken;
            takenBeforeGates += gates != std::string::npos && length <= gates;
            takenNoLineEnd += text[length - 1] != '\n';
            if (gatesLast)
                mostLacking = std::max(mostLacking, text.size() - length);
            if (AllButGates(part) != all) {
                ++lackMore;
                if (firstLack.empty())
                    firstLack = name + " cut after " + std::to_string(length) + " of " + std::to_string(text.size()) + " bytes";
            }
        }
    }
    std::printf("    %d files: %d read; all there but without the last line end %d, with Unix line ends %d, with empty lines after %d, without [locked_gates] %d\n", files, read,
                withoutLineEnd, withUnixLines, withSpaces, withoutGates);
    std::printf("    %zu cuts tried: %zu taken for a whole save (%zu of them before [locked_gates], %zu not at a line's end); the worst of a save lacks %zu bytes; %zu lack more than closed gates%s%s\n",
                cuts, taken, takenBeforeGates, takenNoLineEnd, mostLacking, lackMore, firstLack.empty() ? "" : ": ", firstLack.c_str());
    CHECK(files >= 2);
    CHECK_EQ(read, files);
    CHECK(withoutLineEnd >= files - 1);  // all but Restart.fl
    CHECK(mostLacking < 2500);
    CHECK_EQ(withoutGates, files);
    CHECK_EQ(lackMore, size_t(0));
}
