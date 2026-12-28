#include "testing.h"

#include "fldata/flhash.h"

// The game's own initialworld.ini writes each locked-gate number next to the nickname it was
// made from, which gives known pairs to check against.
TEST(flhash_gives_the_numbers_the_game_data_uses)
{
    CHECK_EQ(fl::CreateId("St01_to_St02_hole"), 2926089285u);
    CHECK_EQ(fl::CreateId("St02_to_St01_hole"), 2460445762u);
    CHECK_EQ(fl::CreateId("Li05_to_Li01"), 2284213505u);
    CHECK_EQ(fl::CreateId("Li01_to_Li05"), 2293678337u);
}

TEST(flhash_ignores_upper_and_lower_case)
{
    CHECK_EQ(fl::CreateId("LI01_TO_LI05"), 2293678337u);
    CHECK_EQ(fl::CreateId("li01_to_li05"), 2293678337u);
}

TEST(flhash_of_an_empty_name_has_only_the_top_bit_set)
{
    CHECK_EQ(fl::CreateId(""), 0x80000000u);
}
