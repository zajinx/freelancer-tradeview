// The data pack that puts the computer into the game, sold in six levels (pack\make_pack.py makes it), looked
// at the way the plugin will see it: laid over a scratch copy of an install by the pack's own
// script, then read by the project's readers and compared with the same install before.
#include "testing.h"
#include "fixture_install.h"
#include "fulldata.h"

#include "fldata/flhash.h"
#include "fldata/index.h"
#include "fldata/landing.h"
#include "fldata/modules.h"
#include "fldata/savegame.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

std::string Bytes(const fs::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void Write(const fs::path& file, const std::string& bytes)
{
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << bytes;
}

std::vector<std::string> Split(const std::string& text, char by)
{
    std::vector<std::string> parts(1);
    for (char c : text) {
        if (c == by) parts.emplace_back();
        else parts.back() += c;
    }
    return parts;
}

struct Module {
    std::string nickname, name;
    uint32_t hash = 0;
    double price = 0.0;
    std::set<std::string> bases;  // lower case
};

// The pack's own list of what it holds (setup\modules.tsv), without its first line.
std::vector<Module> Listed(const fs::path& pack)
{
    std::vector<Module> modules;
    const std::vector<std::string> lines = Split(Bytes(pack / "setup" / "modules.tsv"), '\n');
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::vector<std::string> field = Split(lines[i], '\t');
        if (field.size() < 8) continue;
        Module m;
        m.nickname = field[0];
        m.hash = static_cast<uint32_t>(std::strtoul(field[1].c_str(), nullptr, 10));
        m.name = field[3];
        m.price = std::atof(field[4].c_str());
        for (const std::string& base : Split(field[7], ' ')) m.bases.insert(base);
        modules.push_back(m);
    }
    return modules;
}

const std::set<std::string> kModules = {"tv_computer_mk1", "tv_computer_mk2", "tv_computer_mk3", "tv_computer_mk4", "tv_computer_mk5", "tv_computer_mk6"};

fs::path Scratch(const char* name)
{
    const fs::path folder = fs::path(TV_PACK_SCRATCH) / name;
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directories(folder);
    return folder;
}

// What the script asks of a game besides its data: the program's own file, and the pictures and the
// crate the items name. Empty stand-ins do.
void AddStandIns(const fs::path& game, const fs::path& pack)
{
    Write(game / "EXE" / "Freelancer.exe", "");
    for (const std::string& line : Split(Bytes(pack / "files" / "DATA" / "equipment" / "tv_good.ini"), '\n'))
        for (const char* key : {"item_icon = ", "shop_archetype = "})
            if (line.rfind(key, 0) == 0) Write(game / "DATA" / line.substr(std::string(key).size()), "");
}

bool RunPowerShell(const fs::path& script, const std::string& arguments, const fs::path& said)
{
    const std::string command = "\"powershell.exe -NoProfile -ExecutionPolicy Bypass -File \"" + script.string() + "\" " + arguments + " > \"" + said.string() + "\" 2>&1\"";
    const int code = std::system(command.c_str());
    if (code != 0) testing::Fail(__FILE__, __LINE__, script.filename().string() + " " + arguments.substr(0, 14) + " ended with " + std::to_string(code) + ": " + Bytes(said));
    return code == 0;
}

bool RunScript(const char* mode, const fs::path& pack, const fs::path& game, const fs::path& saves)
{
    return RunPowerShell(pack / "setup" / "modules.ps1", std::string("-Mode ") + mode + " -Yes -GameDir \"" + game.string() + "\" -SaveDir \"" + saves.string() + "\"",
                         game.parent_path() / (std::string(mode) + ".txt"));
}

// A game made of the mini install, and the pack beside it. Not the whole folder of the mini install: other tests keep files of
// their own in it, open ones too.
void MakeGame(const fs::path& game, const fs::path& pack)
{
    std::error_code ec;
    fs::create_directories(game);
    fs::copy(MiniInstall() / "DATA", game / "DATA", fs::copy_options::recursive, ec);
    CHECK(!ec);
    fs::copy(MiniExe(), game / "EXE", fs::copy_options::recursive, ec);
    CHECK(!ec);
    fs::copy(TV_PACK_DIR, pack, fs::copy_options::recursive, ec);
    CHECK(!ec);
    AddStandIns(game, pack);
}

std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool IsModule(const std::string& nickname) { return kModules.count(Lower(nickname)) != 0; }

// Every market line of a base that is not about a module, in words that do not depend on where a good stands in the list.
std::vector<std::string> OtherLines(const fl::Index& index, size_t base)
{
    std::vector<std::string> lines;
    for (const fl::MarketGood& m : index.markets.bases[base].goods) {
        const fl::Good& good = index.goods.goods[static_cast<size_t>(m.good)];
        if (IsModule(good.nickname)) continue;
        std::ostringstream s;
        s << good.nickname << ' ' << m.minLevel << ' ' << m.minRep << ' ' << m.stockMin << ' ' << m.stockMax << ' ' << m.sells << ' ' << m.multiplier;
        lines.push_back(s.str());
    }
    std::sort(lines.begin(), lines.end());
    return lines;
}

void CheckModules(const fl::Index& index, const std::vector<Module>& modules)
{
    std::set<std::string> listed;
    for (const Module& m : modules) {
        listed.insert(m.nickname);
        CHECK_EQ(m.hash, fl::CreateId(m.nickname));
        const int good = index.goods.FindGood(m.nickname);
        const int item = index.goods.FindEquipment(m.nickname);
        CHECK(good >= 0);
        CHECK(item >= 0);
        if (good < 0 || item < 0) continue;
        const size_t g = static_cast<size_t>(good);
        const fl::Equipment& equipment = index.goods.equipment[static_cast<size_t>(item)];
        CHECK_EQ(index.goodNames[g], m.name);
        CHECK_EQ(index.goodPrices[g], m.price);
        CHECK(m.price > 0.0);
        CHECK_EQ(equipment.volume, 0.0);
        CHECK(index.goods.goods[g].category == fl::GoodCategory::Equipment);
        const std::string card = index.CardText(equipment.idsInfo);
        CHECK(card.rfind(m.name, 0) == 0);           // the card begins with the name
        CHECK(card.size() > m.name.size() + 100);    // and goes on with a description
        CHECK(index.goodIcon[g] >= 0);

        std::set<std::string> sold;
        for (size_t b = 0; b < index.universe.bases.size(); ++b) {
            const fl::MarketGood* offer = index.Offer(static_cast<int>(b), good);
            if (offer == nullptr) continue;
            sold.insert(Lower(index.universe.bases[b].nickname));
            CHECK(offer->sells);
            CHECK(offer->stockMax > 0);
            CHECK_EQ(index.PriceAt(static_cast<int>(b), good), m.price);
        }
        CHECK(!sold.empty());
        CHECK(sold == m.bases);
    }
    CHECK(listed == kModules);

    // The levels are the ones the plugin knows, in its order: with the third aboard the fourth's page is off, and the third's is not.
    CHECK_EQ(modules.size(), static_cast<size_t>(fl::kModuleCount));
    for (size_t i = 0; i < std::min(modules.size(), static_cast<size_t>(fl::kModuleCount)); ++i) {
        CHECK_EQ(modules[i].nickname, std::string(fl::kModules[i].nickname));
        CHECK_EQ(modules[i].name, std::string(fl::kModules[i].name));
        const std::vector<uint32_t> aboard = {modules[i].hash};
        const fl::Modules known = fl::FindModules(index, &aboard, false);
        for (int level = 1; level <= fl::kModuleCount; ++level) CHECK_EQ(known.Locked(fl::kModules[level - 1].module), level > static_cast<int>(i) + 1);
    }
}

void CheckNothingElseChanged(const fl::Index& before, const fl::Index& after)
{
    CHECK_EQ(after.goods.goods.size(), before.goods.goods.size() + kModules.size());
    CHECK_EQ(after.goods.equipment.size(), before.goods.equipment.size() + kModules.size());
    CHECK_EQ(after.goods.ships.size(), before.goods.ships.size());
    CHECK_EQ(after.files.resourceDlls.size(), before.files.resourceDlls.size() + 1);
    CHECK_EQ(after.warnings.size(), before.warnings.size());
    CHECK_EQ(after.universe.jumps.size(), before.universe.jumps.size());
    CHECK(after.systemNames == before.systemNames);
    CHECK(after.baseNames == before.baseNames);
    CHECK(after.factionNames == before.factionNames);
    int different = 0;
    for (size_t g = 0; g < before.goods.goods.size(); ++g) {
        const fl::Good& good = before.goods.goods[g];
        const int now = after.goods.FindGood(good.nickname);
        const int then = before.goods.FindGood(good.nickname);
        if (now < 0 || then < 0) { ++different; continue; }
        const size_t a = static_cast<size_t>(now), b = static_cast<size_t>(then);
        if (after.goodNames[a] != before.goodNames[b] || after.goodPrices[a] != before.goodPrices[b] || after.goodVolumes[a] != before.goodVolumes[b]
            || after.goodTraded[a] != before.goodTraded[b] || after.goods.goods[a].icon != before.goods.goods[b].icon)
            ++different;
    }
    CHECK_EQ(different, 0);
    int otherMarkets = 0;
    CHECK_EQ(after.markets.bases.size(), before.markets.bases.size());
    for (size_t b = 0; b < std::min(after.markets.bases.size(), before.markets.bases.size()); ++b)
        if (OtherLines(after, b) != OtherLines(before, b)) ++otherMarkets;
    CHECK_EQ(otherMarkets, 0);
}

// The files of an install the readers look at: every .ini, freelancer.ini and the text DLLs it names.
void CopyWhatIsRead(const fs::path& from, const fs::path& to, const fl::Index& index)
{
    fs::create_directories(to / "EXE");
    fs::copy_file(from / "EXE" / "freelancer.ini", to / "EXE" / "freelancer.ini");
    for (const fs::path& dll : index.files.resourceDlls)
        if (fs::exists(dll)) fs::copy_file(dll, to / "EXE" / dll.filename());
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(from / "DATA"))
        if (entry.is_regular_file() && Lower(entry.path().extension().string()) == ".ini") {
            const fs::path copy = to / "DATA" / fs::relative(entry.path(), from / "DATA");
            fs::create_directories(copy.parent_path());
            fs::copy_file(entry.path(), copy);
        }
}

bool AlreadyThere(const fl::Index& index) { return index.goods.FindGood("tv_computer_mk1") >= 0; }

}  // namespace

TEST(pack_puts_its_modules_into_the_made_up_install_and_takes_them_out)
{
    const fs::path folder = Scratch("mini"), game = folder / "game", pack = folder / "pack", saves = folder / "saves";
    MakeGame(game, pack);

    // The made-up universe has none of the real bases, so here two of its own sell the modules.
    std::string market = "[BaseGood]\nbase = Aa01_01_Base\n", table = "nickname\thash\tpage\tname\tprice\tlevel\tstanding\tbases\n";
    for (const Module& m : Listed(TV_PACK_DIR)) {
        const bool elsewhere = m.nickname == "tv_computer_mk5";
        if (!elsewhere) market += "MarketGood = " + m.nickname + ", 0, -1, 10, 10, 0, 1\n";
        table += m.nickname + "\t" + std::to_string(m.hash) + "\tpage\t" + m.name + "\t" + std::to_string(m.price) + "\t0\t-1\t" + (elsewhere ? "bb01_01_base" : "aa01_01_base") + "\n";
    }
    Write(pack / "files" / "DATA" / "equipment" / "tv_market.ini", market + "\n[BaseGood]\nbase = Bb01_01_Base\nMarketGood = tv_computer_mk5, 0, -1, 10, 10, 0, 1\n");
    Write(pack / "setup" / "modules.tsv", table);

    // A save with one level fitted, a higher one in the hold, one of the six modules there were before, and something else beside each.
    // What was visited has nearly the number of one.
    const std::string first = std::to_string(fl::CreateId("tv_computer_mk1")), second = std::to_string(fl::CreateId("tv_computer_mk2"));
    const std::string former = std::to_string(fl::CreateId("tv_module_trade"));
    const std::string gold = std::to_string(fl::CreateId("commodity_gold"));
    const std::string without = "[Player]\r\nmoney = 7\r\nequip = 1234567890, , 1\r\ncargo = " + gold + ", 20, , , 0\r\nvisit = " + first + "0, 65\r\n";
    std::string aboard = without;
    aboard.insert(aboard.find("cargo = "), "equip = " + first + ", , 1\r\nequip = " + former + ", , 1\r\n");
    aboard.insert(aboard.find("visit = "), "cargo = " + second + ", 1, , , 0\r\n");
    Write(saves / "with.fl", aboard);
    Write(saves / "without.fl", without);

    fl::Index before, back;
    std::string error;
    const std::string list = Bytes(game / "EXE" / "freelancer.ini");
    CHECK(fl::BuildIndex(game / "EXE", &before, &error));
    if (!RunScript("install", pack, game, saves)) return;
    {
        fl::Index after;  // keeps the text DLLs open, so it has to be gone before the script removes ours
        CHECK(fl::BuildIndex(game / "EXE", &after, &error));
        CheckModules(after, Listed(pack));
        CheckNothingElseChanged(before, after);
    }
    CHECK(Bytes(saves / "with.fl") == aboard);  // putting them in touches no save

    if (!RunScript("remove", pack, game, saves)) return;
    CHECK(Bytes(game / "EXE" / "freelancer.ini") == list);
    CHECK(Bytes(saves / "with.fl") == without);
    CHECK(Bytes(saves / "without.fl") == without);
    CHECK(fl::BuildIndex(game / "EXE", &back, &error));
    CHECK(!AlreadyThere(back));
    CHECK(!fs::exists(game / "EXE" / "TVModules.dll"));
}

TEST(pack_puts_its_modules_into_a_copy_of_the_install_and_changes_nothing_else)
{
    const fl::Index* before = fulldata::Install();
    if (before == nullptr) return;
    if (AlreadyThere(*before)) {
        testing::Skip("the install has the modules already");
        return;
    }
    const fs::path folder = Scratch("full"), game = folder / "game";
    try {
        CopyWhatIsRead(fulldata::Variable("FLHDE_DIR"), game, *before);
    } catch (const fs::filesystem_error& e) {
        testing::Fail(__FILE__, __LINE__, std::string("could not copy the install's data files: ") + e.what());
        return;
    }
    AddStandIns(game, TV_PACK_DIR);
    fs::create_directories(folder / "saves");
    if (!RunScript("install", TV_PACK_DIR, game, folder / "saves")) return;
    auto held = std::make_unique<fl::Index>();
    fl::Index& after = *held;
    std::string error;
    CHECK(fl::BuildIndex(game / "EXE", &after, &error));
    const std::vector<Module> modules = Listed(TV_PACK_DIR);
    CheckModules(after, modules);
    CheckNothingElseChanged(*before, after);
    for (const Module& m : modules) {
        std::printf("    %s, %.0f:", m.name.c_str(), m.price);
        for (const std::string& base : m.bases) {
            const int at = after.universe.FindBase(base);
            std::printf(" %s;", after.baseNames[static_cast<size_t>(at)].c_str());
            CHECK(fl::CanLand(after, nullptr, at));  // a module that is sold only elsewhere would lock nothing (modules.h)
        }
        std::printf("\n");
    }
    // Reached from the first landing: all of it is sold where the story begins.
    const int manhattan = after.universe.FindBase("li01_01_base");
    CHECK(manhattan >= 0);
    for (const Module& m : modules) CHECK(manhattan >= 0 && after.Offer(manhattan, after.goods.FindGood(m.nickname)) != nullptr);
    held.reset();  // it keeps the text DLLs open
    std::error_code ignored;
    fs::remove_all(game, ignored);
    CHECK(!fs::exists(game));  // copies of the game's files are not left lying about
}

// The removal has to find the player's saves, so the script goes by the plugin's own rule, fl::SaveFolder. Here a save lies where that
// says, others lie where a mistake would look, and only the first may be changed.
TEST(pack_looks_for_the_saves_where_the_plugin_does)
{
    const fs::path folder = Scratch("where");
    const std::string flpp = "[flplusplus]\r\n";
    const std::vector<std::pair<std::string, std::string>> cases = {
        {"no-ini", ""},
        {"named", "; Settings\r\n" + flpp + "lod_scale = 15\r\nsave_folder_name = FreelancerHD\r\nsave_in_directory = false\r\n"},
        {"spelling", "[ FLPlusPlus ]\n\tSave_Folder_Name=  My Saves ; not this\n"},
        {"commented", flpp + ";save_folder_name = Wrong\n;save_in_directory = true\n"},
        {"other-section", "[other]\nsave_folder_name = Wrong\nsave_in_directory = true\n" + flpp + "lod_scale = 1\n"},
        {"in-game", flpp + "save_folder_name = Whatever\r\nsave_in_directory = TRUE\r\n"},
        {"in-game-not", flpp + "save_in_directory = yes\n"},
        {"twice", flpp + "save_folder_name = First\nsave_folder_name = Second\nsave_in_directory = false\nsave_in_directory = true\n"},
        {"two-sections", flpp + "save_folder_name = First\nsave_in_directory = true\n[x]\n" + flpp + "save_folder_name = Second\n"},
        {"empty-name", flpp + "save_folder_name =\r\n"},
        {"comma", flpp + "save_folder_name = One, Two\r\n"},
        {"bom", "\xEF\xBB\xBF" + flpp + "save_folder_name = AfterMark\r\n"},
        {"utf8", flpp + "save_folder_name = Voil\xC3\xA0\r\n"},  // its last byte is a space to .NET
        {"code-page", flpp + "save_folder_name = Pi\xE8" "ce\r\n"},
        {"elsewhere", flpp + "save_folder_name = " + (folder / "other disk" / "Saves").make_preferred().string() + "\r\n"},
        {"no-ends", "[flplusplus\nsave_folder_name = NoEnd"},
    };
    const std::string with = "[Player]\r\nequip = " + std::to_string(fl::CreateId("tv_computer_mk3")) + ", , 1\r\nmoney = 7\r\n", without = "[Player]\r\nmoney = 7\r\n";
    const fs::path script = fs::path(TV_PACK_DIR) / "setup" / "modules.ps1", tail = fs::path("Accts") / "SinglePlayer" / "a.fl";
    // Without this it would look among the player's own saves.
    const bool safe = Bytes(script).find("[string]$Documents") != std::string::npos;
    CHECK(safe);
    if (!safe) return;

    std::vector<fs::path> right;
    for (const auto& [name, ini] : cases) {
        const fs::path game = folder / name / "game", exe = game / "EXE", documents = folder / name / "One Drive" / "Documents";
        Write(exe / "Freelancer.exe", "");
        Write(exe / "freelancer.ini", "[Resources]\nDLL = Names.dll\nDLL = TVModules.dll\n[Data]\nequipment = equipment\\tv_equip.ini\n");
        if (!ini.empty()) Write(exe / "flplusplus.ini", ini);
        for (const fs::path& base : {documents / "My Games" / "Freelancer", documents / "My Games" / "Wrong", documents / "My Games" / "Second", documents / "My Games" / "One, Two", game / "SAVE"})
            Write(base / tail, with);
        right.push_back((fl::SaveFolder(exe, documents) / "a.fl").lexically_normal());
        Write(right.back(), with);
    }
    // All of them in one PowerShell: starting it takes longer than the work.
    Write(folder / "all.ps1", "foreach ($one in Get-ChildItem -LiteralPath $PSScriptRoot -Directory) {\n    if (-not (Test-Path -LiteralPath \"$($one.FullName)\\game\")) { continue }\n    & '"
          + script.string() + "' -Mode remove -Yes -GameDir \"$($one.FullName)\\game\" -Documents \"$($one.FullName)\\One Drive\\Documents\" *> \"$($one.FullName)\\said.txt\"\n    if ($LASTEXITCODE) { $one.Name; exit 1 }\n}\nexit 0\n");
    if (!RunPowerShell(folder / "all.ps1", "", folder / "said.txt")) return;

    for (size_t i = 0; i < cases.size(); ++i) {
        const bool found = Bytes(right[i]) == without;
        int others = 0;
        for (const fs::directory_entry& entry : fs::recursive_directory_iterator(folder / cases[i].first))
            if (entry.is_regular_file() && entry.path().extension() == ".fl" && entry.path().wstring().find(L"_TradeView-modules_backup") == std::wstring::npos
                && !fs::equivalent(entry.path(), right[i]) && Bytes(entry.path()) != with)
                ++others;
        testing::g_checks += 2;
        if (!found) testing::Fail(__FILE__, __LINE__, cases[i].first + ": the save in the plugin's folder still has the module");
        if (others != 0) testing::Fail(__FILE__, __LINE__, cases[i].first + ": a save in another folder was changed");
    }
}

// The same for the Documents folder itself, which Windows or OneDrive can have moved: asked for as the player does, without a word about
// where the saves are. That is the player's own folder, so the script is only asked where it would look (-Mode where). It says so and ends,
// before it has looked at anything there: pack\test_pack.py, test_asked_where_it_would_look_it_touches_nothing. The test above and that one
// hold what it says to what a removal does.
TEST(pack_asks_windows_for_the_documents_folder_as_the_plugin_does)
{
    const fs::path folder = Scratch("documents"), game = folder / "game", pack = folder / "pack";
    MakeGame(game, pack);
    wchar_t documents[MAX_PATH] = L"";
    CHECK_EQ(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, SHGFP_TYPE_CURRENT, documents), S_OK);
    if (!RunPowerShell(pack / "setup" / "modules.ps1", "-Mode where -Yes -GameDir \"" + game.string() + "\"", folder / "said.txt")) return;
    const std::wstring wide = fl::SaveFolder(game / "EXE", documents).make_preferred().wstring();
    const UINT page = GetConsoleOutputCP() != 0 ? GetConsoleOutputCP() : GetOEMCP();  // what PowerShell writes its words in
    std::string expected(wide.size() * 4, '\0');
    expected.resize(static_cast<size_t>(WideCharToMultiByte(page, 0, wide.c_str(), static_cast<int>(wide.size()), &expected[0], static_cast<int>(expected.size()), nullptr, nullptr)));
    const std::string said = Bytes(folder / "said.txt"), before = "Saves:  ";
    const size_t at = said.find(before);
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    const size_t from = at + before.size();
    const bool same = said.substr(from, said.find_first_of("\r\n", from) - from) == expected;  // not shown: it is the player's own folder
    CHECK(same);
    CHECK(said.find_first_not_of("\r\n", said.find_first_of("\r\n", from)) == std::string::npos);  // and that was the last it said
    CHECK(!fs::exists(game / "EXE" / "TVModules.dll"));
}

// Another mod's text DLL behind ours: its names are found by its place in the list, through whatever is done with the modules.
TEST(pack_changes_no_name_of_a_mod_that_stands_behind_it)
{
    const fs::path folder = Scratch("behind"), game = folder / "game", pack = folder / "pack", saves = folder / "saves", list = game / "EXE" / "freelancer.ini";
    MakeGame(game, pack);
    Write(pack / "files" / "DATA" / "equipment" / "tv_market.ini", "[BaseGood]\nbase = Aa01_01_Base\nMarketGood = tv_computer_mk3, 0, -1, 10, 10, 0, 1\n");
    Write(saves / "a.fl", "[Player]\r\nmoney = 7\r\n");
    if (!RunScript("install", pack, game, saves)) return;

    // Number 20 of Names.dll is "Gold", and here that DLL stands a second time, under another name, as number 5.
    fs::copy_file(MiniExe() / "Names.dll", game / "EXE" / "OtherMod.dll");
    const std::string number = std::to_string(5 * 65536 + 20);
    Write(game / "DATA" / "equipment" / "other_equip.ini", "[Commodity]\nnickname = other_good\nids_name = " + number + "\nvolume = 1\n");
    Write(game / "DATA" / "equipment" / "other_good.ini", "[Good]\nnickname = other_good\nequipment = other_good\ncategory = commodity\nprice = 10\nids_name = " + number + "\n");
    std::string text = Bytes(list);
    for (const auto& [ours, theirs] : {std::pair<std::string, std::string>{"DLL = TVModules.dll\n", "DLL = OtherMod.dll\n"},
                                       {"equipment = equipment\\tv_equip.ini\n", "equipment = equipment\\other_equip.ini\n"},
                                       {"goods = equipment\\tv_good.ini\n", "goods = equipment\\other_good.ini\n"}}) {
        CHECK(text.find(ours) != std::string::npos);
        if (text.find(ours) == std::string::npos) return;
        text.insert(text.find(ours) + ours.size(), theirs);
    }
    Write(list, text);

    const auto look = [&](const char* when, bool modules) {
        fl::Index index;
        std::string error;
        CHECK(fl::BuildIndex(game / "EXE", &index, &error));
        const int other = index.goods.FindGood("other_good"), third = index.goods.FindGood("tv_computer_mk3");
        testing::g_checks += 2;
        if (other < 0 || index.goodNames[static_cast<size_t>(other)] != "Gold") testing::Fail(__FILE__, __LINE__, std::string(when) + ": the other mod's item has lost its name");
        if (modules ? third < 0 || index.goodNames[static_cast<size_t>(third)] != "Ship's Computer Mk3" : third >= 0) testing::Fail(__FILE__, __LINE__, std::string(when) + ": the modules are not as they should be");
    };
    look("after the other mod came", true);
    if (!RunScript("install", pack, game, saves)) return;
    look("after installing once more", true);
    CHECK(Bytes(list) == text);
    if (!RunScript("remove", pack, game, saves)) return;
    look("after the removal", false);
    if (!RunScript("install", pack, game, saves)) return;
    look("after putting them in again", true);
}
