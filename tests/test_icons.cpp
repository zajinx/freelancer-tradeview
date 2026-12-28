// Item icons: the tree file they come in, the TGA picture inside, resizing, and which good shows
// which icon. The fixtures are written by tests/fixtures/icons/make_icons.py.
#include "testing.h"

#include <cstdlib>
#include <fstream>
#include <iterator>

#include "fixture_install.h"
#include "fldata/image.h"
#include "fldata/index.h"
#include "fldata/utf.h"

namespace {

namespace fs = std::filesystem;

fs::path Icons()
{
    return fs::path(TV_FIXTURE_DIR) / "icons";
}

std::string Bytes(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// What make_icons.py puts at (x, y) of its 4 x 3 test picture, y counted from the top.
int Red(int x, int) { return 10 + x * 50; }
int Green(int, int y) { return 20 + y * 60; }
int Blue(int x, int y) { return 200 - x * 30 - y * 10; }
int Alpha(int x, int y) { return 40 + x * 10 + y * 50; }

// How many pixels of the 4 x 3 test picture are wrong; -1 if it is not 4 x 3 at all.
int WrongPixels(const fl::Image& image, bool withAlpha)
{
    if (image.width != 4 || image.height != 3 || image.rgba.size() != 48)
        return -1;
    int wrong = 0;
    for (int y = 0; y < 3; ++y) {
        for (int x = 0; x < 4; ++x) {
            const uint8_t* p = image.At(x, y);
            if (p[0] != Red(x, y) || p[1] != Green(x, y) || p[2] != Blue(x, y) || p[3] != (withAlpha ? Alpha(x, y) : 255))
                ++wrong;
        }
    }
    return wrong;
}

int WrongPixelsIn(const char* file, bool withAlpha)
{
    fl::Image image;
    std::string error;
    if (!fl::DecodeTga(Bytes(Icons() / file), &image, &error))
        return -2;
    return WrongPixels(image, withAlpha);
}

bool Is(const uint8_t* p, int r, int g, int b, int a)
{
    return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

const fl::Index& Mini()
{
    static fl::Index index;
    static bool built = false;
    if (!built) {
        std::string error;
        built = fl::BuildIndex(MiniExe(), &index, &error);
    }
    return index;
}

std::string IconOf(const char* good)
{
    const fl::Index& index = Mini();
    const int at = index.goods.FindGood(good);
    if (at < 0 || static_cast<size_t>(at) >= index.goodIcon.size())
        return "<no such good>";
    const int icon = index.goodIcon[static_cast<size_t>(at)];
    if (icon < 0)
        return "<none>";
    return static_cast<size_t>(icon) < index.iconFiles.size() ? index.iconFiles[static_cast<size_t>(icon)].filename().string() : "<out of range>";
}

}  // namespace

// --------------------------------------------------------------------------------------------- TGA

TEST(tga_reads_a_plain_picture_stored_bottom_up)
{
    CHECK_EQ(WrongPixelsIn("rgb24-bottomup.tga", false), 0);
}

TEST(tga_reads_a_plain_picture_stored_top_down)
{
    CHECK_EQ(WrongPixelsIn("rgb24-topdown.tga", false), 0);
}

TEST(tga_keeps_the_alpha_of_a_32_bit_picture)
{
    CHECK_EQ(WrongPixelsIn("rgba32-topdown.tga", true), 0);
    CHECK_EQ(WrongPixelsIn("rgba32-bottomup.tga", true), 0);
}

TEST(tga_reads_a_picture_with_a_palette)
{
    CHECK_EQ(WrongPixelsIn("palette8.tga", false), 0);
}

TEST(tga_reads_run_length_packed_pictures)
{
    CHECK_EQ(WrongPixelsIn("rle24.tga", false), 0);
    CHECK_EQ(WrongPixelsIn("rle-palette8.tga", false), 0);

    // One with real runs in it: five equal pixels, then three different ones, on each of two rows.
    fl::Image image;
    std::string error;
    CHECK(fl::DecodeTga(Bytes(Icons() / "rle24-runs.tga"), &image, &error));
    CHECK_EQ(image.width, 8);
    CHECK_EQ(image.height, 2);
    if (image.width == 8 && image.height == 2) {
        int wrong = 0;
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 8; ++x)
                wrong += !(x < 5 ? Is(image.At(x, y), 200, 10, 10, 255) : Is(image.At(x, y), x * 20, y * 100, 7, 255));
        CHECK_EQ(wrong, 0);
    }
}

TEST(tga_skips_the_id_field_and_whatever_follows_the_pixels)
{
    CHECK_EQ(WrongPixelsIn("with-id-and-footer.tga", false), 0);
}

TEST(tga_refuses_what_it_cannot_read_and_says_why)
{
    for (const char* file : {"truncated.tga", "rle-truncated.tga", "grey8.tga", "huge.tga", "empty.tga", "not-utf.3db", "no-such-file.tga"}) {
        fl::Image image;
        image.width = 7;
        std::string error;
        CHECK(!fl::DecodeTga(Bytes(Icons() / file), &image, &error));
        CHECK(!error.empty());
        CHECK(error != "not written yet");
        CHECK_EQ(image.width, 0);
        CHECK(image.rgba.empty());
    }
}

// ------------------------------------------------------------------------------------------- DDS

fl::Image Dds(const char* name)
{
    fl::Image image;
    std::string error;
    CHECK(fl::DecodeDds(Bytes(Icons() / name), &image, &error));
    CHECK(error.empty());
    return image;
}

// make_icons.py's 8 x 8 DXT1 picture, one block for each thing a block can do. `width` and
// `height` say how much of it the file keeps.
void CheckTheFourBlocks(const fl::Image& image, int width, int height)
{
    CHECK_EQ(image.width, width);
    CHECK_EQ(image.height, height);
    CHECK_EQ(image.rgba.size(), static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    if (image.width != width || image.height != height || image.rgba.size() != static_cast<size_t>(width) * static_cast<size_t>(height) * 4)
        return;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const uint8_t* at = image.At(x, y);
            if (x < 4 && y < 4) {
                CHECK(Is(at, 255, 0, 0, 255));                         // one colour all over
            } else if (y < 4) {
                CHECK((x + y) % 2 == 0 ? Is(at, 0, 255, 0, 255) : Is(at, 0, 0, 255, 255));  // two colours, pixel by pixel
            } else if (x < 4) {
                const int shade[4] = {255, 170, 85, 0};                // white, the two in between, black
                CHECK(Is(at, shade[x], shade[x], shade[x], 255));
            } else {
                const int shade[4] = {0, 255, 127, 0};                 // black, white, half-way, and nothing at all
                CHECK(Is(at, shade[x - 4], shade[x - 4], shade[x - 4], x == 7 ? 0 : 255));
            }
        }
    }
}

TEST(dds_reads_dxt1_blocks_of_every_kind)
{
    CheckTheFourBlocks(Dds("dxt1.dds"), 8, 8);
}

TEST(dds_takes_the_full_size_picture_and_leaves_the_smaller_copies)
{
    CheckTheFourBlocks(Dds("dxt1-mips.dds"), 8, 8);
}

TEST(dds_cuts_blocks_that_reach_past_the_edge)
{
    CheckTheFourBlocks(Dds("dxt1-odd.dds"), 6, 5);
}

TEST(dds_reads_dxt3_with_its_alpha_for_each_pixel)
{
    const fl::Image image = Dds("dxt3.dds");
    CHECK_EQ(image.width, 4);
    CHECK_EQ(image.height, 4);
    if (image.width != 4 || image.height != 4)
        return;
    // Always four colours here, whichever of the two is the larger number.
    const int shade[4] = {0, 255, 85, 170};
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            CHECK(Is(image.At(x, y), shade[x], shade[x], shade[x], (y * 4 + x) * 17));
}

TEST(dds_reads_dxt5_with_its_alpha_in_steps)
{
    const fl::Image image = Dds("dxt5.dds");
    CHECK_EQ(image.width, 8);
    CHECK_EQ(image.height, 4);
    if (image.width != 8 || image.height != 4)
        return;
    // First alpha above the second: eight steps from one to the other. Otherwise six, then
    // "none" and "all".
    const int eight[8] = {255, 0, 218, 182, 145, 109, 72, 36}, six[8] = {0, 255, 51, 102, 153, 204, 0, 255};
    for (int y = 0; y < 4; ++y) {
        for (int x = 0; x < 8; ++x) {
            const uint8_t* at = image.At(x, y);
            const int pick = (y * 4 + x % 4) % 8;
            CHECK(x < 4 ? (at[0] == 255 && at[1] == 0 && at[2] == 0) : (at[0] == 0 && at[1] == 0 && at[2] == 255));
            CHECK(std::abs(static_cast<int>(at[3]) - (x < 4 ? eight[pick] : six[pick])) <= 1);  // a step may round either way
        }
    }
}

TEST(dds_reads_pictures_that_are_not_packed)
{
    CHECK_EQ(WrongPixels(Dds("bgra32.dds"), true), 0);
    const fl::Image plain = Dds("bgr24.dds");
    CHECK_EQ(WrongPixels(plain, false), 0);
    CHECK(plain.rgba.size() == 48 && plain.rgba[3] == 255);  // no alpha in the file: opaque
}

TEST(dds_refuses_what_it_cannot_read_and_says_why)
{
    for (const char* file : {"dxt1-truncated.dds", "huge.dds", "empty.dds", "unknown-kind.dds", "short-header.dds", "rgb24-topdown.tga",
                             "no-such-file.dds"}) {
        fl::Image image;
        image.width = 7;
        std::string error;
        CHECK(!fl::DecodeDds(Bytes(Icons() / file), &image, &error));
        CHECK(!error.empty());
        CHECK(error != "not written yet");
        CHECK_EQ(image.width, 0);
        CHECK(image.rgba.empty());
    }
}

TEST(texture_of_a_file_is_read_whichever_kind_it_is)
{
    fl::Image image;
    std::string error;
    CHECK(fl::LoadTexture(Icons() / "dxt1.3db", &image, &error));   // "MIPS": a DDS picture
    CheckTheFourBlocks(image, 8, 8);                                 // with its alpha
    CHECK(fl::LoadTexture(Icons() / "icon.3db", &image, &error));   // "MIP0": a TGA picture
    CHECK_EQ(WrongPixels(image, false), 0);
    CHECK(!fl::LoadTexture(Icons() / "dds.3db", &image, &error));   // a DDS picture with nothing in it
    CHECK(!error.empty());
    CHECK(image.rgba.empty());
}

TEST(icon_may_be_a_dds_picture_and_is_still_opaque)
{
    fl::Image image;
    std::string error;
    CHECK(fl::LoadItemIcon(Icons() / "dxt1.3db", &image, &error));
    CHECK_EQ(image.width, 8);
    if (image.width == 8 && image.height == 8)
        CHECK(Is(image.At(7, 4), 0, 0, 0, 255));  // "nothing here" in the file
}

TEST(mini_install_has_a_universe_map_picture)
{
    fl::Image image;
    std::string error;
    CHECK(fl::LoadTexture(MiniInstall() / "DATA" / "INTERFACE" / "NEURONET" / "NAVMAP" / "NEWNAVMAP" / "nav_prettymap.3db", &image, &error));
    CHECK_EQ(image.width, 16);
    CHECK_EQ(image.height, 16);
    if (image.width != 16 || image.height != 16)
        return;
    CHECK(Is(image.At(2, 2), 0, 0, 132, 255));
    CHECK(Is(image.At(13, 2), 255, 130, 0, 255));
    CHECK(Is(image.At(2, 13), 0, 130, 132, 255));
    CHECK(Is(image.At(13, 13), 132, 0, 132, 255));
}

// --------------------------------------------------------------------------------------- tree files

TEST(utf_lists_every_leaf_with_its_path)
{
    fl::UtfFile file;
    std::string error;
    CHECK(fl::LoadUtf(Icons() / "icon.3db", &file, &error));
    CHECK_EQ(file.leaves.size(), size_t(8));
    if (file.leaves.size() == 8) {
        CHECK_EQ(file.leaves[0].path, std::string("VMeshLibrary/data.fixture.lod0-112.vms/VMeshData"));
        CHECK_EQ(file.leaves[1].path, std::string("Exporter Version"));
        CHECK_EQ(file.leaves[7].path, std::string("Texture library/GOLD.tga/MIP0"));
        CHECK_EQ(file.leaves[0].size, size_t(168));
    }
}

TEST(utf_hands_out_a_leafs_bytes)
{
    fl::UtfFile file;
    std::string error;
    CHECK(fl::LoadUtf(Icons() / "icon.3db", &file, &error));
    const fl::UtfFile::Leaf* version = file.Find("Exporter Version");
    CHECK(version != nullptr);
    if (version != nullptr)
        CHECK_EQ(std::string(file.Data(*version)), std::string("fixture exporter 1.0\0", 21));
    const fl::UtfFile::Leaf* picture = file.Find("Texture library/GOLD.tga/MIP0");
    CHECK(picture != nullptr);
    if (picture != nullptr)
        CHECK(std::string(file.Data(*picture)) == Bytes(Icons() / "rgb24-bottomup.tga"));
}

TEST(utf_finds_leaves_whatever_the_letter_case)
{
    fl::UtfFile file;
    std::string error;
    CHECK(fl::LoadUtf(Icons() / "icon.3db", &file, &error));
    CHECK(file.Find("texture LIBRARY/gold.TGA/mip0") != nullptr);
    CHECK(file.Find("Texture library/GOLD.tga") == nullptr);  // a folder, not a leaf
    CHECK(file.Find("Texture library/SILVER.tga/MIP0") == nullptr);
}

TEST(utf_refuses_files_that_are_not_trees)
{
    for (const char* name : {"not-utf.3db", "short-header.3db", "rgb24-bottomup.tga", "no-such-file.3db"}) {
        fl::UtfFile file;
        std::string error;
        CHECK(!fl::LoadUtf(Icons() / name, &file, &error));
        CHECK(!error.empty());
        CHECK(error != "not written yet");
        CHECK(file.leaves.empty());
    }
}

// Each of these is the good file with one number changed, or cut short. None may hang, and none
// may hand out bytes from outside the file.
TEST(utf_refuses_broken_trees)
{
    for (const char* name : {"peer-loop.3db", "child-loop.3db", "entry-outside.3db", "name-outside.3db", "data-outside.3db", "truncated.3db"}) {
        CHECK(fs::exists(Icons() / name));
        fl::UtfFile file;
        std::string error;
        CHECK(!fl::LoadUtf(Icons() / name, &file, &error));
        CHECK(!error.empty());
        CHECK(error != "not written yet");
        CHECK(file.leaves.empty());
    }
}

// ----------------------------------------------------------------------------------------- icons

TEST(icon_is_the_first_texture_in_the_file)
{
    fl::Image image;
    std::string error;
    CHECK(fl::LoadItemIcon(Icons() / "icon.3db", &image, &error));
    CHECK_EQ(WrongPixels(image, false), 0);
    CHECK(fl::LoadItemIcon(Icons() / "two-textures.3db", &image, &error));
    CHECK_EQ(WrongPixels(image, false), 0);
}

TEST(icon_comes_out_the_right_way_up)
{
    // The mini install's icons are one colour with a white square in the top left corner.
    fl::Image image;
    std::string error;
    CHECK(fl::LoadItemIcon(MiniInstall() / "DATA" / "equipment" / "icons" / "gold.3db", &image, &error));
    CHECK_EQ(image.width, 64);
    CHECK_EQ(image.height, 64);
    if (image.width == 64 && image.height == 64) {
        CHECK(Is(image.At(2, 2), 255, 255, 255, 255));
        CHECK(Is(image.At(61, 2), 224, 176, 32, 255));
        CHECK(Is(image.At(2, 61), 224, 176, 32, 255));
        CHECK(Is(image.At(40, 40), 224, 176, 32, 255));
    }
}

TEST(icon_is_opaque_whatever_alpha_the_file_carries)
{
    // water.3db is a 32-bit picture whose alpha is 0 all over. The game draws icons without
    // transparency, so it must not come out invisible.
    fl::Image image;
    std::string error;
    CHECK(fl::LoadItemIcon(MiniInstall() / "DATA" / "equipment" / "icons" / "water.3db", &image, &error));
    CHECK_EQ(image.width, 64);
    if (image.width == 64 && image.height == 64) {
        CHECK(Is(image.At(40, 40), 32, 96, 224, 255));
        CHECK(Is(image.At(2, 2), 255, 255, 255, 255));
    }
}

TEST(icon_reads_every_kind_the_mini_install_uses)
{
    fl::Image image;
    std::string error;
    CHECK(fl::LoadItemIcon(MiniInstall() / "DATA" / "equipment" / "icons" / "engines.3db", &image, &error));  // run-length, top down
    if (image.width == 64 && image.height == 64) {
        CHECK(Is(image.At(40, 40), 150, 150, 160, 255));
        CHECK(Is(image.At(2, 2), 255, 255, 255, 255));
    }
    CHECK(fl::LoadItemIcon(MiniInstall() / "DATA" / "equipment" / "icons" / "fighter.3db", &image, &error));  // run-length, palette
    if (image.width == 64 && image.height == 64) {
        CHECK(Is(image.At(40, 40), 40, 200, 80, 255));
        CHECK(Is(image.At(2, 2), 255, 255, 255, 255));
    }
}

TEST(icon_refuses_files_without_a_picture_it_can_read)
{
    for (const char* name : {"dds.3db", "no-texture.3db", "bad-picture.3db", "not-utf.3db", "no-such-file.3db", "peer-loop.3db"}) {
        fl::Image image;
        std::string error;
        CHECK(!fl::LoadItemIcon(Icons() / name, &image, &error));
        CHECK(!error.empty());
        CHECK(error != "not written yet");
        CHECK(image.rgba.empty());
    }
}

// ---------------------------------------------------------------------------------------- resizing

fl::Image Picture(int width, int height, int (*red)(int, int))
{
    fl::Image image;
    image.width = width;
    image.height = height;
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.rgba.push_back(static_cast<uint8_t>(red(x, y)));
            image.rgba.push_back(static_cast<uint8_t>(200 - red(x, y)));
            image.rgba.push_back(7);
            image.rgba.push_back(255);
        }
    }
    return image;
}

TEST(resized_shrinks_by_averaging_what_each_pixel_covers)
{
    const fl::Image big = Picture(4, 4, [](int x, int y) { return x * 10 + y * 40; });
    const fl::Image half = fl::Resized(big, 2, 2);
    CHECK_EQ(half.width, 2);
    CHECK_EQ(half.height, 2);
    CHECK_EQ(half.rgba.size(), size_t(16));
    if (half.rgba.size() == 16) {
        CHECK(Is(half.At(0, 0), 25, 175, 7, 255));    // (0 + 10 + 40 + 50) / 4
        CHECK(Is(half.At(1, 0), 45, 155, 7, 255));    // (20 + 30 + 60 + 70) / 4
        CHECK(Is(half.At(0, 1), 105, 95, 7, 255));    // (80 + 90 + 120 + 130) / 4
        CHECK(Is(half.At(1, 1), 125, 75, 7, 255));
    }
    // Three pixels into two: the middle one is shared half and half.
    const fl::Image row = fl::Resized(Picture(3, 1, [](int x, int) { return x * 60; }), 2, 1);
    CHECK_EQ(row.rgba.size(), size_t(8));
    if (row.rgba.size() == 8) {
        CHECK_EQ(int(row.At(0, 0)[0]), 20);   // (0 * 1 + 60 * 0.5) / 1.5
        CHECK_EQ(int(row.At(1, 0)[0]), 100);  // (60 * 0.5 + 120 * 1) / 1.5
    }
}

TEST(resized_keeps_a_plain_colour_plain_at_any_size)
{
    const fl::Image plain = Picture(64, 64, [](int, int) { return 123; });
    for (const int size : {1, 16, 28, 41, 64, 96}) {
        const fl::Image out = fl::Resized(plain, size, size);
        CHECK_EQ(out.width, size);
        CHECK_EQ(out.rgba.size(), static_cast<size_t>(size) * static_cast<size_t>(size) * 4);
        int wrong = 0;
        for (size_t i = 0; i + 3 < out.rgba.size(); i += 4)
            wrong += !Is(&out.rgba[i], 123, 77, 7, 255);
        CHECK_EQ(wrong, 0);
    }
}

TEST(resized_to_its_own_size_is_the_same_picture)
{
    const fl::Image picture = Picture(5, 3, [](int x, int y) { return x * 31 + y * 17; });
    CHECK(fl::Resized(picture, 5, 3).rgba == picture.rgba);
}

TEST(resized_grows_by_repeating_pixels)
{
    const fl::Image out = fl::Resized(Picture(2, 1, [](int x, int) { return x * 100; }), 4, 2);
    CHECK_EQ(out.rgba.size(), size_t(32));
    if (out.rgba.size() == 32) {
        for (int y = 0; y < 2; ++y) {
            CHECK_EQ(int(out.At(0, y)[0]), 0);
            CHECK_EQ(int(out.At(1, y)[0]), 0);
            CHECK_EQ(int(out.At(2, y)[0]), 100);
            CHECK_EQ(int(out.At(3, y)[0]), 100);
        }
    }
}

TEST(resized_of_nothing_or_to_nothing_is_empty)
{
    CHECK(fl::Resized(fl::Image(), 8, 8).rgba.empty());
    CHECK(fl::Resized(Picture(2, 2, [](int, int) { return 1; }), 0, 5).rgba.empty());
}

// ------------------------------------------------------------------------- which good shows what

TEST(index_knows_each_goods_icon_file)
{
    CHECK_EQ(Mini().goodIcon.size(), Mini().goods.goods.size());
    CHECK_EQ(IconOf("commodity_gold"), std::string("gold.3db"));
    CHECK_EQ(IconOf("commodity_water"), std::string("water.3db"));
    CHECK_EQ(IconOf("test_fighter_hull"), std::string("fighter.3db"));
    for (const fs::path& file : Mini().iconFiles)
        CHECK(fs::exists(file));
}

TEST(index_shows_a_ship_package_with_its_hulls_icon)
{
    CHECK_EQ(IconOf("test_fighter_package"), std::string("fighter.3db"));
}

TEST(index_a_good_without_an_icon_has_none)
{
    CHECK_EQ(IconOf("nameless_good"), std::string("<none>"));
}

TEST(index_lists_an_icon_file_once_however_it_is_spelled)
{
    const fl::Index& index = Mini();
    const int commodity = index.goods.FindGood("commodity_engines"), engine = index.goods.FindGood("test_engine_01");
    CHECK(commodity >= 0 && engine >= 0);
    if (commodity >= 0 && engine >= 0 && index.goodIcon.size() == index.goods.goods.size()) {
        CHECK(index.goodIcon[static_cast<size_t>(commodity)] >= 0);
        CHECK_EQ(index.goodIcon[static_cast<size_t>(commodity)], index.goodIcon[static_cast<size_t>(engine)]);
    }
    CHECK_EQ(index.iconFiles.size(), size_t(5));  // gold, water, engines, gun, fighter
}
