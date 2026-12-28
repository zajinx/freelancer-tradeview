#include "testing.h"

#include "fldata/format.h"

TEST(format_number_separates_thousands)
{
    CHECK_EQ(fl::FormatNumber(0), std::string("0"));
    CHECK_EQ(fl::FormatNumber(999), std::string("999"));
    CHECK_EQ(fl::FormatNumber(1000), std::string("1,000"));
    CHECK_EQ(fl::FormatNumber(190000), std::string("190,000"));
    CHECK_EQ(fl::FormatNumber(1234567), std::string("1,234,567"));
}

TEST(format_number_rounds_to_a_whole_number)
{
    CHECK_EQ(fl::FormatNumber(40.0026), std::string("40"));
    CHECK_EQ(fl::FormatNumber(15.5), std::string("16"));
    CHECK_EQ(fl::FormatNumber(999.6), std::string("1,000"));
    CHECK_EQ(fl::FormatNumber(0.4), std::string("0"));
}

TEST(format_number_keeps_the_sign_but_never_writes_minus_zero)
{
    CHECK_EQ(fl::FormatNumber(-2500), std::string("-2,500"));
    CHECK_EQ(fl::FormatNumber(-12), std::string("-12"));
    CHECK_EQ(fl::FormatNumber(-0.4), std::string("0"));
}

TEST(text_ranges_hold_what_the_games_texts_are_written_in)
{
    for (const char32_t character : {U' ', U'A', U'z', U'~', U'\u00E9', U'\u00FF', U'\u2013', U'\u2019', U'\u2026'})
        CHECK(fl::InTextRanges(character));
    // A planet's mass is given as a power of ten: "5.97 x 10 e24" written with raised figures.
    for (const char32_t character : {U'\u00B2', U'\u00B3', U'\u00B9', U'\u2070', U'\u2074', U'\u2079'})
        CHECK(fl::InTextRanges(character));
    for (const char32_t character : {U'\0', U'\n', U'\u0100', U'\u4E2D', U'\U0001F600'})
        CHECK(!fl::InTextRanges(character));
    // Pairs in rising order with a 0 after the last, which is how a font is told what to hold.
    int pairs = 0;
    for (const unsigned short* range = fl::kTextRanges; range[0] != 0; range += 2, ++pairs) {
        CHECK(range[1] >= range[0]);
        CHECK(pairs == 0 || range[0] > range[-1]);
    }
    CHECK(pairs >= 2);
}

TEST(end_sentence_adds_a_full_stop_unless_there_is_one)
{
    CHECK_EQ(fl::EndSentence("Owned by Liberty Navy"), std::string("Owned by Liberty Navy."));
    CHECK_EQ(fl::EndSentence("Owned by Liberty Police, Inc."), std::string("Owned by Liberty Police, Inc."));
    CHECK_EQ(fl::EndSentence(""), std::string(""));
}
