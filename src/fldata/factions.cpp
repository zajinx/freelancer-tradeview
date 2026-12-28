#include "factions.h"

#include "ini_reader.h"

namespace fl {
namespace {

// What the factions of the list are like: on which side of the law, and what they scan holds for.
void AddProperties(const IniFile& ini, Factions* out)
{
    std::vector<char> seen(out->factions.size(), 0);
    for (const IniSection& section : ini.sections) {
        if (!section.Is("FactionProps"))
            continue;
        const std::string name(section.Str("affiliation"));
        const int index = out->Find(name);
        if (index < 0) {
            out->warnings.push_back("faction_prop.ini describes unknown faction '" + name + "'; left out");
            continue;
        }
        if (seen[static_cast<size_t>(index)] != 0) {
            out->warnings.push_back("faction_prop.ini describes faction " + name + " more than once; the first description is used");
            continue;
        }
        seen[static_cast<size_t>(index)] = 1;

        Faction& faction = out->factions[static_cast<size_t>(index)];
        const std::string_view legality = section.Str("legality");
        if (EqualsNoCase(legality, "lawful"))
            faction.legality = Legality::Lawful;
        else if (EqualsNoCase(legality, "unlawful"))
            faction.legality = Legality::Unlawful;
        for (const IniEntry* entry : section.All("scan_for_cargo")) {
            if (entry->Str().empty())
                continue;
            Faction::Wanted wanted;
            wanted.commodity = std::string(entry->Str());
            wanted.keenness = static_cast<int>(entry->Int(1, 0));
            faction.scansFor.push_back(std::move(wanted));
        }
    }
}

// Its first section has one nickname on each line, with nothing after it. That is how the plugin reads it that
// puts these names in the place of those built into Common.dll (storyfactions.dll).
void AddStory(const IniFile& ini, Factions* out)
{
    if (ini.sections.empty())
        return;
    for (const IniEntry& entry : ini.sections.front().entries) {
        const int index = out->Find(entry.key);
        if (index >= 0)
            out->factions[static_cast<size_t>(index)].story = true;
        else
            out->warnings.push_back("storyfactions.ini names unknown faction '" + entry.key + "'; left out");
    }
}

}  // namespace

int Factions::Find(std::string_view nickname) const
{
    for (size_t i = 0; i < factions.size(); ++i)
        if (EqualsNoCase(factions[i].nickname, nickname))
            return static_cast<int>(i);
    return -1;
}

bool LoadFactions(const GameFiles& files, Factions* out, std::string* error)
{
    *out = Factions();
    if (error != nullptr)
        error->clear();

    IniFile ini;
    if (!LoadIni(files.initialWorld, &ini, error))
        return false;
    for (const IniSection& section : ini.sections) {
        if (!section.Is("Group") || section.Str("nickname").empty())
            continue;
        Faction faction;
        faction.nickname = std::string(section.Str("nickname"));
        faction.idsName = static_cast<uint32_t>(section.Int("ids_name", 0));
        faction.idsShortName = static_cast<uint32_t>(section.Int("ids_short_name", 0));
        faction.idsInfo = static_cast<uint32_t>(section.Int("ids_info", 0));
        if (out->Find(faction.nickname) >= 0) {
            out->warnings.push_back("faction " + faction.nickname + " is defined more than once; the first definition is used");
            continue;
        }
        out->factions.push_back(std::move(faction));
    }

    // The game opens this one by its fixed path: freelancer.ini does not mention it.
    std::string reason;
    if (LoadIni(files.dataDir / "MISSIONS" / "faction_prop.ini", &ini, &reason))
        AddProperties(ini, out);
    else
        out->warnings.push_back(reason);

    const std::filesystem::path story = files.dataDir / "storyfactions.ini";
    std::error_code ec;
    if (std::filesystem::exists(story, ec)) {  // not part of the game: nothing is amiss without it
        if (LoadIni(story, &ini, &reason))
            AddStory(ini, out);
        else
            out->warnings.push_back(reason);
    }
    return true;
}

}  // namespace fl
