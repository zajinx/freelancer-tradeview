#include "testing.h"

#include "fldata/bini_reader.h"

#include <cstdint>
#include <cstring>
#include <filesystem>

namespace {

// Builds a BINI file in memory, piece by piece, for the tests below.
class BiniBuilder {
public:
    void Section(const char* name, uint16_t entries) { Put16(String(name)); Put16(entries); }
    void Entry(const char* name, uint8_t values) { Put16(String(name)); body_.push_back(static_cast<char>(values)); }
    void Int(int32_t value) { body_.push_back(1); Put32(static_cast<uint32_t>(value)); }
    void Float(float value) { uint32_t bits; std::memcpy(&bits, &value, 4); body_.push_back(2); Put32(bits); }
    void Text(const char* value) { body_.push_back(3); Put32(String(value)); }
    void RawStringOffset(uint32_t offset) { body_.push_back(3); Put32(offset); }

    std::string Finish() const
    {
        std::string out = "BINI";
        Append32(&out, 1);
        Append32(&out, static_cast<uint32_t>(12 + body_.size()));
        return out + body_ + strings_;
    }

private:
    uint16_t String(const char* text)
    {
        const size_t offset = strings_.size();
        strings_.append(text);
        strings_.push_back('\0');
        return static_cast<uint16_t>(offset);
    }
    void Put16(uint16_t v) { body_.push_back(static_cast<char>(v & 0xFF)); body_.push_back(static_cast<char>(v >> 8)); }
    void Put32(uint32_t v) { Append32(&body_, v); }
    static void Append32(std::string* out, uint32_t v)
    {
        for (int i = 0; i < 4; ++i)
            out->push_back(static_cast<char>((v >> (8 * i)) & 0xFF));
    }

    std::string body_, strings_;
};

std::string MarketFile()
{
    BiniBuilder b;
    b.Section("Good", 2);
    b.Entry("nickname", 1);
    b.Text("commodity_gold");
    b.Entry("price", 1);
    b.Int(100);
    b.Section("BaseGood", 3);
    b.Entry("base", 1);
    b.Text("Br01_01_base");
    b.Entry("MarketGood", 7);
    b.Text("commodity_gold");
    b.Int(0);
    b.Int(-1);
    b.Int(150);
    b.Int(500);
    b.Int(0);
    b.Float(1.08f);
    b.Entry("no_values", 0);
    return b.Finish();
}

const fl::IniSection kNoSection;
const fl::IniSection& Section(const fl::IniFile& file, size_t index)
{
    return index < file.sections.size() ? file.sections[index] : kNoSection;
}

}  // namespace

TEST(bini_is_recognised_by_its_first_four_bytes)
{
    const std::string data = MarketFile();
    CHECK(fl::IsBini(data.data(), data.size()));
    CHECK(!fl::IsBini("[Good]\nprice = 1\n", 17));
    CHECK(!fl::IsBini("BIN", 3));
}

TEST(bini_sections_entries_and_values_are_read)
{
    const std::string data = MarketFile();
    fl::IniFile file;
    std::string error;
    CHECK(fl::ParseBini(data.data(), data.size(), &file, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(file.sections.size(), size_t(2));
    CHECK(Section(file, 0).Is("good"));
    CHECK_EQ(Section(file, 0).Str("nickname"), std::string_view("commodity_gold"));
    CHECK_EQ(Section(file, 0).Int("price"), 100LL);
    CHECK_EQ(Section(file, 1).entries.size(), size_t(3));
    const fl::IniEntry* good = Section(file, 1).Find("marketgood");
    CHECK(good != nullptr);
    if (good != nullptr) {
        CHECK_EQ(good->values.size(), size_t(7));
        CHECK_EQ(good->Str(0), std::string_view("commodity_gold"));
        CHECK_EQ(good->Int(2), -1LL);
        CHECK_EQ(good->Int(4), 500LL);
        CHECK_NEAR(good->Num(6), 1.08, 1e-6);
    }
    const fl::IniEntry* none = Section(file, 1).Find("no_values");
    CHECK(none != nullptr);
    if (none != nullptr) CHECK_EQ(none->values.size(), size_t(0));
}

TEST(bini_numbers_read_like_the_text_form)
{
    BiniBuilder b;
    b.Section("s", 1);
    b.Entry("k", 4);
    b.Float(0.5f);
    b.Float(1.08f);
    b.Float(4.0f);
    b.Int(-83176);
    const std::string data = b.Finish();
    fl::IniFile file;
    std::string error;
    CHECK(fl::ParseBini(data.data(), data.size(), &file, &error));
    const fl::IniEntry* k = Section(file, 0).Find("k");
    CHECK(k != nullptr);
    if (k != nullptr && k->values.size() == 4) {
        CHECK_EQ(k->values[0], std::string("0.5"));
        CHECK_EQ(k->values[1], std::string("1.08"));
        CHECK_EQ(k->values[2], std::string("4"));
        CHECK_EQ(k->values[3], std::string("-83176"));
    }
}

TEST(bini_text_is_refused_with_a_reason)
{
    fl::IniFile file;
    std::string error;
    CHECK(!fl::ParseBini("[Good]\nprice = 1\n", 17, &file, &error));
    CHECK(!error.empty());
}

TEST(bini_a_file_cut_short_is_refused)
{
    const std::string data = MarketFile();
    // Every shorter length must be refused or give fewer sections; none may read past the end.
    for (size_t length = 0; length < data.size(); ++length) {
        fl::IniFile file;
        std::string error;
        const bool ok = fl::ParseBini(data.data(), length, &file, &error);
        if (ok) {
            ++testing::g_checks;
            testing::Fail(__FILE__, __LINE__, "a file cut to " + std::to_string(length) + " bytes was accepted");
            break;
        }
    }
    CHECK(true);
}

TEST(bini_a_string_offset_past_the_end_is_refused)
{
    BiniBuilder b;
    b.Section("s", 1);
    b.Entry("k", 1);
    b.RawStringOffset(5000);
    const std::string data = b.Finish();
    fl::IniFile file;
    std::string error;
    CHECK(!fl::ParseBini(data.data(), data.size(), &file, &error));
    CHECK(!error.empty());
}

TEST(bini_load_gives_the_same_content_as_the_text_file)
{
    fl::IniFile text, binary;
    std::string error;
    CHECK(fl::LoadIni(std::filesystem::path(TV_FIXTURE_DIR) / "sample.ini", &text, &error));
    CHECK(fl::LoadIni(std::filesystem::path(TV_FIXTURE_DIR) / "sample.bini", &binary, &error));
    CHECK_EQ(error, std::string());
    CHECK_EQ(binary.sections.size(), text.sections.size());
    CHECK_EQ(binary.sections.size(), size_t(2));
    for (size_t s = 0; s < text.sections.size() && s < binary.sections.size(); ++s) {
        CHECK_EQ(binary.sections[s].name, text.sections[s].name);
        CHECK_EQ(binary.sections[s].entries.size(), text.sections[s].entries.size());
        for (size_t e = 0; e < text.sections[s].entries.size() && e < binary.sections[s].entries.size(); ++e) {
            CHECK_EQ(binary.sections[s].entries[e].key, text.sections[s].entries[e].key);
            CHECK(binary.sections[s].entries[e].values == text.sections[s].entries[e].values);
        }
    }
}
