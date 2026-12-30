#include "modules.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <system_error>
#include <tuple>

#include "flhash.h"
#include "ini_reader.h"
#include "landing.h"
#include "pilot.h"

namespace fl {

const ModuleInfo kModules[kModuleCount] = {
    {Module::Log, "tv_computer_mk1", "Ship's Computer Mk1", "Tells your flights one by one from your saved games, and where your credits came from and went."},
    {Module::Trade, "tv_computer_mk2", "Ship's Computer Mk2", "Works out the trade routes that pay best for your ship, your credits and the bases you know."},
    {Module::Nav, "tv_computer_mk3", "Ship's Computer Mk3", "Draws the systems you know with their gates and jump holes, and the way of a route over them."},
    {Module::Rep, "tv_computer_mk4", "Ship's Computer Mk4", "Keeps what every faction thinks of you, how that has changed, and what would make them think better of you."},
    {Module::Smuggle, "tv_computer_mk5", "Ship's Computer Mk5", "Finds the runs that pay for goods the law forbids, who patrols on the way, and who takes the goods."},
    {Module::Market, "tv_computer_mk6", "Ship's Computer Mk6", "Follows how prices move from base to base as goods are bought and sold."},
};

namespace {

// The hash of what the text names; 0 if it names nothing. As in the saves themselves: a number is the hash. With a sign it is the
// same 32 bits, read as a signed number.
uint32_t IdOf(std::string_view text)
{
    if (text.empty())
        return 0;
    const bool minus = text.size() > 1 && text[0] == '-';
    const std::string_view digits = text.substr(minus ? 1 : 0);
    if (digits.find_first_not_of("0123456789") != std::string_view::npos)
        return CreateId(text);
    uint64_t value = 0;
    for (const char c : digits)
        if ((value = value * 10 + static_cast<uint64_t>(c - '0')) > (minus ? 0x80000000u : UINT32_MAX))
            return 0;
    return static_cast<uint32_t>(minus ? 0 - value : value);
}

const Equipment* EquipmentOf(const Index& index, const Modules& modules, Module module)
{
    const int at = module == Module::None ? -1 : modules.of[static_cast<int>(module)].equipment;
    return at >= 0 && static_cast<size_t>(at) < index.goods.equipment.size() ? &index.goods.equipment[static_cast<size_t>(at)] : nullptr;
}

bool SoldSomewhere(const Index& index, int good)
{
    for (size_t base = 0; base < index.markets.bases.size(); ++base) {
        const MarketGood* const line = index.Offer(static_cast<int>(base), good);
        if (line != nullptr && line->sells && CanLand(index, nullptr, static_cast<int>(base)))
            return true;
    }
    return false;
}

std::vector<uint32_t> ItemsIn(const IniFile& save)
{
    std::vector<uint32_t> items;
    for (const IniSection& section : save.sections) {
        if (!section.Is("Player"))
            continue;  // other sections have cargo of their own: a wreck's, for one
        for (const IniEntry* entry : section.All("equip"))  // equip = what, where, condition
            items.push_back(IdOf(entry->Str(0)));
        for (const IniEntry* entry : section.All("cargo"))  // cargo = what, how many, , condition, for a mission
            if (entry->Int(1) > 0)
                items.push_back(IdOf(entry->Str(0)));
    }
    items.erase(std::remove(items.begin(), items.end(), 0u), items.end());
    return items;
}

// A save in the folder, and its place among them: a lesser one is asked sooner.
struct Listed {
    SaveFile save;
    bool ahead;  // of the clock
    bool operator<(const Listed& other) const { return ahead != other.ahead ? other.ahead : save.written > other.save.written; }
};

// The saves as NewestSave (savegame.cpp) counts them, which knows the reasons.
std::vector<Listed> NewestFirst(const std::filesystem::path& folder, std::filesystem::file_time_type ahead)
{
    std::vector<Listed> saves;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryError;
        const std::filesystem::path& path = it->path();
        if (!it->is_regular_file(entryError) || entryError || !EqualsNoCase(PathText(path.extension()), ".fl") || EqualsNoCase(PathText(path.filename()), "Restart.fl"))
            continue;
        SaveFile save;
        save.path = path;
        save.written = it->last_write_time(entryError);
        if (!entryError)
            save.size = it->file_size(entryError);
        if (!entryError)
            saves.push_back({save, save.written > ahead});
    }
    std::stable_sort(saves.begin(), saves.end());
    return saves;
}

std::string Trimmed(const std::string& text)
{
    const size_t first = text.find_first_not_of(" \t\r\n"), last = text.find_last_not_of(" \t\r\n");
    return first == std::string::npos ? std::string() : text.substr(first, last - first + 1);
}

}  // namespace

std::string LevelName(int level) { return "Mk" + std::to_string(level); }

bool Modules::AnyKnown() const
{
    return std::any_of(std::begin(of), std::end(of), [](const One& one) { return one.known; });
}

bool Modules::One::operator==(const One& other) const
{
    const auto all = [](const One& one) { return std::tie(one.known, one.good, one.equipment, one.sold, one.aboard, one.locked); };
    return all(*this) == all(other);
}

bool Modules::operator==(const Modules& other) const
{
    return saveRead == other.saveRead && older == other.older && level == other.level && std::equal(std::begin(of), std::end(of), std::begin(other.of));
}

std::vector<uint32_t> ItemsAboard(std::string_view saveText)
{
    IniFile ini;
    ParseIniText(saveText, &ini);
    return ItemsIn(ini);
}

bool ReadAboard(std::string_view saveText, std::vector<uint32_t>* out)
{
    out->clear();
    IniFile ini;
    ParseIniText(saveText, &ini);
    bool begun = false, whole = false;
    for (const IniSection& section : ini.sections) {
        begun = begun || section.Is("Player");
        whole = whole || (begun && section.Is("mPlayer"));
    }
    if (whole)
        *out = ItemsIn(ini);
    return whole;
}

bool NewestAboard(const std::filesystem::path& folder, const SaveFile* than, std::vector<uint32_t>* aboard, SaveFile* save)
{
    const std::filesystem::file_time_type ahead = std::filesystem::file_time_type::clock::now() + std::chrono::seconds(5);
    for (const Listed& one : NewestFirst(folder, ahead)) {
        if (than != nullptr && !(one < Listed{*than, than->written > ahead}))
            break;
        Pilot pilot;
        std::string problem, text;
        if (!LoadPilot(one.save.path, &pilot, &problem, &text) || !ReadAboard(text, aboard))
            continue;
        *save = one.save;
        return true;
    }
    aboard->clear();
    return false;
}

Modules FindModules(const Index& index, const std::vector<uint32_t>* aboard, bool all)
{
    Modules modules;
    modules.saveRead = aboard != nullptr;
    const GoodsData& goods = index.goods;
    for (const ModuleInfo& info : kModules) {
        Modules::One& one = modules.of[static_cast<int>(info.module)];
        // Usually a good bears the nickname of the thing it stands for. Where the two differ either may be the level's.
        one.good = goods.FindGood(info.nickname);
        one.equipment = goods.FindEquipment(one.good >= 0 && !goods.goods[static_cast<size_t>(one.good)].equipment.empty()
                                                ? std::string_view(goods.goods[static_cast<size_t>(one.good)].equipment)
                                                : std::string_view(info.nickname));
        for (size_t i = 0; one.good < 0 && one.equipment >= 0 && i < goods.goods.size(); ++i)
            if (EqualsNoCase(goods.goods[i].equipment, info.nickname))
                one.good = static_cast<int>(i);
        one.known = one.good >= 0 || one.equipment >= 0;
        one.sold = one.good >= 0 && SoldSomewhere(index, one.good);
        std::vector<uint32_t> names = {CreateId(info.nickname)};
        if (one.good >= 0)
            names.push_back(CreateId(goods.goods[static_cast<size_t>(one.good)].nickname));
        if (one.equipment >= 0)
            names.push_back(CreateId(goods.equipment[static_cast<size_t>(one.equipment)].nickname));
        if (aboard != nullptr)
            one.aboard = std::find_first_of(aboard->begin(), aboard->end(), names.begin(), names.end()) != aboard->end();
        if (one.aboard)
            modules.level = std::max(modules.level, LevelOf(info.module));
    }
    for (const ModuleInfo& info : kModules) {
        Modules::One& one = modules.of[static_cast<int>(info.module)];
        one.locked = !all && one.equipment >= 0 && one.sold && modules.saveRead && modules.level < LevelOf(info.module);
    }
    return modules;
}

std::string ModuleName(const Index& index, const Modules& modules, Module module)
{
    if (module == Module::None)
        return std::string();
    const Equipment* const item = EquipmentOf(index, modules, module);
    const std::string name = item != nullptr && item->idsName != 0 && index.resources != nullptr ? Trimmed(index.resources->Name(item->idsName)) : std::string();
    return name.empty() ? kModules[static_cast<int>(module)].name : name;
}

std::string ModuleText(const Index& index, const Modules& modules, Module module)
{
    if (module == Module::None)
        return std::string();
    const Equipment* const item = EquipmentOf(index, modules, module);
    std::string text = item != nullptr && item->idsInfo != 0 ? Trimmed(index.CardText(item->idsInfo)) : std::string();
    // The game's cards begin with the thing's name, which stands over the text already.
    const size_t end = text.find('\n');
    if (end != std::string::npos && EqualsNoCase(Trimmed(text.substr(0, end)), ModuleName(index, modules, module)))
        text = Trimmed(text.substr(end));
    return text.empty() ? kModules[static_cast<int>(module)].does : text;
}

}  // namespace fl