// An install's text files, read here by plain string work and on purpose not with the library's own reader (ini_reader.h): what the
// library makes of an install is counted against them. Such a check holds for every install and after every mod; a number written
// down in a test holds for one install on one day. Numbers belong in the tests on tests/fixtures/mini, whose files do not change.
#pragma once

#include "fulldata.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace raw {

inline std::string Trimmed(const std::string& text)
{
    const size_t from = text.find_first_not_of(" \t\r\n"), to = text.find_last_not_of(" \t\r\n");
    return from == std::string::npos ? std::string() : text.substr(from, to - from + 1);
}

inline std::string Small(std::string text)
{
    for (char& c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return text;
}

// "a, b , c" cut at the commas.
inline std::vector<std::string> Cut(const std::string& value)
{
    std::vector<std::string> parts;
    size_t from = 0;
    for (size_t comma = value.find(','); comma != std::string::npos; from = comma + 1, comma = value.find(',', from))
        parts.push_back(Trimmed(value.substr(from, comma - from)));
    parts.push_back(Trimmed(value.substr(from)));
    return parts;
}

struct Section {
    std::string name;                                        // small letters
    std::vector<std::pair<std::string, std::string>> lines;  // the key in small letters, and what is behind the '='
    // What the first line with that key has; empty if there is none.
    std::string Value(const char* key) const
    {
        for (const std::pair<std::string, std::string>& line : lines)
            if (line.first == key)
                return line.second;
        return std::string();
    }
    std::string Name() const { return Small(Value("nickname")); }
};

struct Install {
    std::filesystem::path data;
    std::map<std::string, Section> goods;                                               // [Good], by nickname; of two with one name the first
    std::map<std::pair<std::string, std::string>, std::vector<std::string>> marketLines;  // MarketGood by base and good; of two the last
    std::map<std::string, Section> systems, bases;                                      // of universe.ini, by nickname
    std::vector<std::pair<std::string, Section>> objects;                               // [Object] of every system, with the system's nickname
    std::map<std::string, int> factionLines;                                            // by system: lines that say who flies there
    std::map<std::string, Section> groups;                                              // [Group] of initialworld.ini
    int lockedGates = 0;                                                                // its locked_gate lines
    std::map<std::string, Section> factionProps;                                        // [FactionProps], by the faction
    std::string packed;                                                                 // a file in the game's packed form: nothing can be counted
    std::string missing;                                                                // a file that is named and not there
};

inline std::vector<Section> Read(const std::filesystem::path& file, Install* install)
{
    std::vector<Section> sections;
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        install->missing = file.u8string();
        return sections;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text.compare(0, 4, "BINI") == 0) {
        install->packed = file.u8string();
        return sections;
    }
    for (size_t from = 0; from < text.size();) {
        const size_t end = std::min(text.find('\n', from), text.size());
        std::string line = text.substr(from, end - from);
        from = end + 1;
        line = Trimmed(line.substr(0, line.find(';')));
        const size_t equals = line.find('=');
        if (!line.empty() && line[0] == '[')
            sections.push_back({Small(Trimmed(line.substr(1, line.find(']') - 1))), {}});
        else if (equals != std::string::npos && !sections.empty())
            sections.back().lines.emplace_back(Small(Trimmed(line.substr(0, equals))), Trimmed(line.substr(equals + 1)));
    }
    return sections;
}

// The install that FLHDE_DIR names, read once. Null, after reporting why, where there is none or it cannot be counted.
inline const Install* Files()
{
    static Install install;
    static bool read = false;
    const std::string dir = fulldata::Variable("FLHDE_DIR");
    if (dir.empty()) {
        testing::Skip("FLHDE_DIR is not set");
        return nullptr;
    }
    if (!read) {
        read = true;
        install.data = std::filesystem::path(dir) / "DATA";
        std::map<std::string, std::vector<Section>> named;  // by the key under which freelancer.ini names the file
        for (const Section& section : Read(std::filesystem::path(dir) / "EXE" / "freelancer.ini", &install))
            if (section.name == "data")
                for (const std::pair<std::string, std::string>& line : section.lines)
                    if (line.first == "goods" || line.first == "markets" || line.first == "universe" || line.first == "groups")
                        for (Section& one : Read(install.data / line.second, &install))
                            named[line.first].push_back(std::move(one));
        for (const Section& section : named["goods"])
            if (section.name == "good")
                install.goods.emplace(section.Name(), section);
        for (const Section& section : named["markets"])
            if (section.name == "basegood")
                for (const std::pair<std::string, std::string>& line : section.lines)
                    if (line.first == "marketgood")
                        install.marketLines[{Small(section.Value("base")), Small(Cut(line.second)[0])}] = Cut(line.second);
        for (const Section& section : named["universe"])
            if (section.name == "system" || section.name == "base")
                (section.name == "system" ? install.systems : install.bases).emplace(section.Name(), section);
        for (const std::pair<const std::string, Section>& system : install.systems)
            for (Section& section : Read(install.data / "UNIVERSE" / system.second.Value("file"), &install)) {
                for (const std::pair<std::string, std::string>& line : section.lines)
                    install.factionLines[system.first] += line.first == "faction" ? 1 : 0;
                if (section.name == "object")
                    install.objects.emplace_back(system.first, std::move(section));
            }
        for (const Section& section : named["groups"]) {
            if (section.name == "group")
                install.groups.emplace(section.Name(), section);
            for (const std::pair<std::string, std::string>& line : section.lines)
                install.lockedGates += line.first == "locked_gate" ? 1 : 0;
        }
        for (const Section& section : Read(install.data / "MISSIONS" / "faction_prop.ini", &install))
            if (section.name == "factionprops")
                install.factionProps.emplace(Small(section.Value("affiliation")), section);
    }
    if (!install.missing.empty()) {
        testing::Fail(__FILE__, __LINE__, "not there, or cannot be read: " + install.missing);
        return nullptr;
    }
    if (!install.packed.empty()) {
        testing::Skip("in the game's packed form, which this test does not read: " + install.packed);
        return nullptr;
    }
    return &install;
}

}  // namespace raw
