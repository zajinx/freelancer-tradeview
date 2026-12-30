#include "testing.h"

#include "fldata/ini_reader.h"

#include <filesystem>
#include <fstream>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

const char kSample[] =
    "; a comment before anything\r\n"
    "orphan = before any section\r\n"
    "[Base]\r\n"
    "nickname = Li01_01_Base\r\n"
    "system = Li01   ; trailing comment\r\n"
    "strid_name = 196766\r\n"
    "\r\n"
    "[Object] ; comment after a section name\r\n"
    "nickname = Li01_to_Li02\r\n"
    "pos = -83176, 0, 44831\r\n"
    "Archetype = jumpgate\r\n"
    "goto = Li02, Li02_to_Li01, gate_tunnel_bretonia\r\n"
    "[BaseGood]\n"  // from here on bare line feeds
    "base = Br01_01_base\n"
    "MarketGood = commodity_gold, 0, -1, 150, 500, 0, 1.08\n"
    "marketgood = commodity_silver, 0, -1, 0, 0, 1, 1.35\n"
    "\tMarketGood\t=\tcommodity_water ,0,-1,150,500,0,0.5\t\n"
    "empty_value =\n"
    "flag_without_equals\n"
    "formula = a=b\n"
    "[ Spaced Name ]\n"
    "note = caf\xE9";  // a Latin-1 byte, and no line break at the end of the file

fl::IniFile Parse(const char* text)
{
    fl::IniFile file;
    fl::ParseIniText(text, &file);
    return file;
}

const fl::IniSection kNoSection;

const fl::IniSection& Section(const fl::IniFile& file, size_t index)
{
    return index < file.sections.size() ? file.sections[index] : kNoSection;
}

}  // namespace

TEST(ini_sections_come_out_in_file_order)
{
    const fl::IniFile file = Parse(kSample);
    CHECK_EQ(file.sections.size(), size_t(4));
    CHECK_EQ(Section(file, 0).name, std::string("Base"));
    CHECK_EQ(Section(file, 1).name, std::string("Object"));
    CHECK_EQ(Section(file, 2).name, std::string("BaseGood"));
    CHECK_EQ(Section(file, 3).name, std::string("Spaced Name"));
    CHECK_EQ(Section(file, 0).line, 3);
}

TEST(ini_lines_before_the_first_section_are_ignored)
{
    const fl::IniFile file = Parse(kSample);
    CHECK_EQ(Section(file, 0).entries.size(), size_t(3));
    CHECK(Section(file, 0).Find("orphan") == nullptr);
}

TEST(ini_comments_are_removed_wherever_they_start)
{
    const fl::IniFile file = Parse(kSample);
    CHECK_EQ(Section(file, 0).Str("system"), std::string_view("Li01"));
    CHECK_EQ(Section(file, 1).name, std::string("Object"));
}

TEST(ini_names_are_matched_without_regard_to_case)
{
    const fl::IniFile file = Parse(kSample);
    CHECK(Section(file, 2).Is("basegood"));
    CHECK(Section(file, 2).Is("BASEGOOD"));
    CHECK(!Section(file, 2).Is("base"));
    CHECK_EQ(Section(file, 1).Str("ARCHETYPE"), std::string_view("jumpgate"));
    CHECK_EQ(Section(file, 1).Str("archetype"), std::string_view("jumpgate"));
}

TEST(ini_repeated_keys_are_all_kept_in_order)
{
    const fl::IniFile file = Parse(kSample);
    const std::vector<const fl::IniEntry*> goods = Section(file, 2).All("MarketGood");
    CHECK_EQ(goods.size(), size_t(3));
    if (goods.size() == 3) {
        CHECK_EQ(goods[0]->Str(0), std::string_view("commodity_gold"));
        CHECK_EQ(goods[1]->Str(0), std::string_view("commodity_silver"));
        CHECK_EQ(goods[2]->Str(0), std::string_view("commodity_water"));
        CHECK_EQ(goods[1]->key, std::string("marketgood"));  // kept as written
        CHECK_EQ(goods[0]->line, 15);
    }
}

TEST(ini_repeated_sections_are_all_kept)
{
    const fl::IniFile file = Parse("[Base]\nnickname = a\n[Base]\nnickname = b\n");
    CHECK_EQ(file.sections.size(), size_t(2));
    CHECK_EQ(Section(file, 0).Str("nickname"), std::string_view("a"));
    CHECK_EQ(Section(file, 1).Str("nickname"), std::string_view("b"));
}

TEST(ini_values_are_split_at_commas_and_trimmed)
{
    const fl::IniFile file = Parse(kSample);
    const fl::IniEntry* pos = Section(file, 1).Find("pos");
    CHECK(pos != nullptr);
    if (pos != nullptr) {
        CHECK_EQ(pos->values.size(), size_t(3));
        CHECK_EQ(pos->Int(0), -83176LL);
        CHECK_EQ(pos->Int(1), 0LL);
        CHECK_EQ(pos->Int(2), 44831LL);
    }
    const std::vector<const fl::IniEntry*> goods = Section(file, 2).All("marketgood");
    if (goods.size() == 3) {
        CHECK_EQ(goods[2]->values.size(), size_t(7));  // tabs and missing spaces change nothing
        CHECK_EQ(goods[2]->Str(0), std::string_view("commodity_water"));
        CHECK_EQ(goods[2]->Int(2), -1LL);
        CHECK_NEAR(goods[2]->Num(6), 0.5, 1e-12);
        CHECK_NEAR(goods[0]->Num(6), 1.08, 1e-12);
    }
}

TEST(ini_a_key_can_have_no_value_at_all)
{
    const fl::IniFile file = Parse(kSample);
    const fl::IniEntry* empty = Section(file, 2).Find("empty_value");
    const fl::IniEntry* flag = Section(file, 2).Find("flag_without_equals");
    CHECK(empty != nullptr);
    CHECK(flag != nullptr);
    if (empty != nullptr) CHECK_EQ(empty->values.size(), size_t(0));
    if (flag != nullptr) CHECK_EQ(flag->values.size(), size_t(0));
    CHECK_EQ(Section(file, 2).Str("empty_value", "fallback"), std::string_view("fallback"));
}

TEST(ini_only_the_first_equals_sign_separates_key_and_value)
{
    const fl::IniFile file = Parse(kSample);
    CHECK_EQ(Section(file, 2).Str("formula"), std::string_view("a=b"));
}

TEST(ini_section_names_are_trimmed_and_latin1_bytes_survive)
{
    const fl::IniFile file = Parse(kSample);
    CHECK(Section(file, 3).Is("spaced name"));
    CHECK_EQ(Section(file, 3).Str("note"), std::string_view("caf\xE9"));
}

TEST(ini_missing_things_give_the_fallback)
{
    const fl::IniFile file = Parse(kSample);
    CHECK_EQ(Section(file, 0).Str("no_such_key", "x"), std::string_view("x"));
    CHECK_EQ(Section(file, 0).Int("no_such_key", 7), 7LL);
    CHECK_EQ(Section(file, 0).Int("nickname", 7), 7LL);  // not a number
    CHECK_NEAR(Section(file, 0).Num("nickname", 2.5), 2.5, 0.0);
    CHECK_EQ(Section(file, 0).Int("strid_name"), 196766LL);
    const fl::IniEntry* pos = Section(file, 1).Find("pos");
    if (pos != nullptr) {
        CHECK_EQ(pos->Int(9, -5), -5LL);  // no such value
        CHECK_EQ(pos->Str(9, "none"), std::string_view("none"));
    }
}

TEST(ini_a_byte_order_mark_is_skipped)
{
    const fl::IniFile file = Parse("\xEF\xBB\xBF[Good]\nprice = 5\n");
    CHECK_EQ(file.sections.size(), size_t(1));
    CHECK(Section(file, 0).Is("good"));
    CHECK_EQ(Section(file, 0).Int("price"), 5LL);
}

TEST(ini_helpers_compare_and_lower_ascii)
{
    CHECK(fl::EqualsNoCase("Li01_01_Base", "li01_01_base"));
    CHECK(!fl::EqualsNoCase("Li01", "Li02"));
    CHECK(!fl::EqualsNoCase("Li01", "Li011"));
    CHECK_EQ(fl::ToLower("Li01_To_LI02"), std::string("li01_to_li02"));
}

TEST(ini_load_reads_a_text_file)
{
    fl::IniFile file;
    std::string error;
    const bool ok = fl::LoadIni(std::filesystem::path(TV_FIXTURE_DIR) / "sample.ini", &file, &error);
    CHECK(ok);
    CHECK_EQ(error, std::string());
    CHECK_EQ(file.sections.size(), size_t(2));
    CHECK_EQ(Section(file, 0).Int("price"), 100LL);
    CHECK_EQ(Section(file, 1).All("marketgood").size(), size_t(2));
}

TEST(ini_load_says_why_a_file_could_not_be_read)
{
    fl::IniFile file;
    std::string error;
    const bool ok = fl::LoadIni(std::filesystem::path(TV_FIXTURE_DIR) / "no-such-file.ini", &file, &error);
    CHECK(!ok);
    CHECK(error.find("no-such-file.ini") != std::string::npos);
}

// A read that fails on the way is no shorter file: whoever asks would take what is missing for not being there.
TEST(ini_load_does_not_take_a_part_for_the_whole)
{
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "tradeview-part.ini";
    {
        std::ofstream made(path, std::ios::binary);
        for (int i = 0; i < 10000; ++i)
            made << "[Object]\nnickname = one\n";
    }
    const HANDLE other = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(other != INVALID_HANDLE_VALUE);
    CHECK(LockFile(other, 100000, 0, 4096, 0) != 0);  // nobody else can read these
    fl::IniFile file;
    std::string error;
    CHECK(!fl::LoadIni(path, &file, &error));
    CHECK(error.find("tradeview-part.ini") != std::string::npos);
    CHECK_EQ(file.sections.size(), size_t(0));
    CloseHandle(other);
    CHECK(fl::LoadIni(path, &file, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(file.sections.size(), size_t(10000));
    std::ofstream(path, std::ios::binary | std::ios::trunc).close();  // an empty one is whole
    CHECK(fl::LoadIni(path, &file, &error) && file.sections.empty());
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST(less_no_case_orders_names_the_way_a_reader_expects)
{
    CHECK(fl::LessNoCase("Gold", "GOLDEN BLADE"));
    CHECK(!fl::LessNoCase("GOLDEN BLADE", "Gold"));
    CHECK(fl::LessNoCase("alpha", "Beta"));
    CHECK(fl::LessNoCase("Alpha", "beta"));
    CHECK(!fl::LessNoCase("same", "same"));
    // Names that differ only in case still have one fixed order.
    CHECK(fl::LessNoCase("ABC", "abc") != fl::LessNoCase("abc", "ABC"));
}
