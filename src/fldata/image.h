#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace fl {

// A picture in memory: rows from the top down, four bytes a pixel (red, green, blue, alpha).
struct Image {
    int width = 0;
    int height = 0;
    std::vector<uint8_t> rgba;

    const uint8_t* At(int x, int y) const { return &rgba[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4]; }
};

// Reads a TGA file held in memory: plain or run-length packed, true colour (24 or 32 bits) or
// with a palette of up to 256 colours. False, with the reason, for anything else.
bool DecodeTga(std::string_view bytes, Image* out, std::string* error);

// Reads a DDS file held in memory: packed as DXT1, DXT3 or DXT5, or not packed with three or four
// bytes a pixel. Only the full-size picture is read; the smaller copies after it are left. False,
// with the reason, for anything else.
bool DecodeDds(std::string_view bytes, Image* out, std::string* error);

// The first texture in a file's texture library (.3db, .txm), whichever of the two kinds it is,
// with the alpha the file gives it.
bool LoadTexture(const std::filesystem::path& file, Image* out, std::string* error);

// The picture of an item icon (.3db): the first texture in the file's texture library. The game
// draws these without transparency, so the picture comes back fully opaque.
bool LoadItemIcon(const std::filesystem::path& file, Image* out, std::string* error);

// The picture at another size. Each new pixel is the average of the area it covers.
Image Resized(const Image& source, int width, int height);

}  // namespace fl
