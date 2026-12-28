#include "image.h"

#include <algorithm>
#include <cmath>

#include "ini_reader.h"
#include "utf.h"

namespace fl {
namespace {

constexpr int kMaxSide = 4096;

bool Refuse(Image* out, std::string* error, const std::string& why)
{
    *out = Image();
    if (error != nullptr)
        *error = why;
    return false;
}

// For each pixel of the new length: the first old pixel it covers and how much each one counts.
struct Span {
    int first = 0;
    std::vector<double> weights;
};

std::vector<Span> Spans(int from, int to)
{
    std::vector<Span> spans(static_cast<size_t>(to));
    for (int i = 0; i < to; ++i) {
        const double start = static_cast<double>(i) * from / to, end = static_cast<double>(i + 1) * from / to;
        Span& span = spans[static_cast<size_t>(i)];
        span.first = std::min(from - 1, static_cast<int>(std::floor(start)));
        double total = 0.0;
        for (int j = span.first; j < from && j < end; ++j) {
            const double covered = std::max(0.0, std::min(end, j + 1.0) - std::max(start, static_cast<double>(j)));
            span.weights.push_back(covered);
            total += covered;
        }
        if (total <= 0.0) {
            span.weights.assign(1, 1.0);
            total = 1.0;
        }
        for (double& weight : span.weights)
            weight /= total;
    }
    return spans;
}

}  // namespace

bool DecodeTga(std::string_view bytes, Image* out, std::string* error)
{
    *out = Image();
    if (error != nullptr)
        error->clear();
    if (bytes.size() < 18)
        return Refuse(out, error, "too short to be a TGA picture");
    const uint8_t* p = reinterpret_cast<const uint8_t*>(bytes.data());
    const size_t idLength = p[0];
    const int mapType = p[1], kind = p[2];
    const int mapFirst = p[3] | (p[4] << 8), mapLength = p[5] | (p[6] << 8), mapBits = p[7];
    const int width = p[12] | (p[13] << 8), height = p[14] | (p[15] << 8), bits = p[16];
    const bool rightToLeft = (p[17] & 0x10) != 0, topDown = (p[17] & 0x20) != 0;

    const bool mapped = kind == 1 || kind == 9, packed = kind == 9 || kind == 10;
    if (kind != 1 && kind != 2 && kind != 9 && kind != 10)
        return Refuse(out, error, "a kind of TGA that is not read (only true colour and palette pictures are)");
    if (width == 0 || height == 0)
        return Refuse(out, error, "the picture has no size");
    if (width > kMaxSide || height > kMaxSide)
        return Refuse(out, error, "the picture is larger than 4096 x 4096");
    if (mapped ? (mapType != 1 || bits != 8 || (mapBits != 24 && mapBits != 32) || mapLength == 0) : (bits != 24 && bits != 32))
        return Refuse(out, error, "a colour depth that is not read (24 or 32 bits, or 8 bits with a palette, are)");

    // A palette may be there even when the pixels do not use it; it is skipped then.
    const size_t mapEntry = mapType == 1 ? static_cast<size_t>(mapBits + 7) / 8 : 0;
    const size_t mapBytes = mapEntry * static_cast<size_t>(mapLength);
    size_t at = 18 + idLength;
    if (at > bytes.size() || mapBytes > bytes.size() - at)
        return Refuse(out, error, "the picture is cut short");
    const uint8_t* palette = p + at;
    at += mapBytes;

    const size_t unit = static_cast<size_t>(bits) / 8;
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    out->width = width;
    out->height = height;
    out->rgba.resize(count * 4);

    // Puts the pixel that is `index`-th in the file where it belongs. False if it names a colour
    // the palette does not have.
    const auto put = [&](size_t index, const uint8_t* source) {
        const uint8_t* colour = source;
        bool alpha = bits == 32;
        if (mapped) {
            const int entry = static_cast<int>(source[0]) - mapFirst;
            if (entry < 0 || entry >= mapLength)
                return false;
            colour = palette + static_cast<size_t>(entry) * mapEntry;
            alpha = mapBits == 32;
        }
        const size_t row = index / static_cast<size_t>(width), column = index % static_cast<size_t>(width);
        const size_t y = topDown ? row : static_cast<size_t>(height) - 1 - row;
        const size_t x = rightToLeft ? static_cast<size_t>(width) - 1 - column : column;
        uint8_t* pixel = &out->rgba[(y * static_cast<size_t>(width) + x) * 4];
        pixel[0] = colour[2];
        pixel[1] = colour[1];
        pixel[2] = colour[0];
        pixel[3] = alpha ? colour[3] : 255;
        return true;
    };

    const size_t end = bytes.size();
    bool colourMissing = false;
    if (!packed) {
        if (count > (end - at) / unit)
            return Refuse(out, error, "the picture is cut short");
        for (size_t i = 0; i < count && !colourMissing; ++i)
            colourMissing = !put(i, p + at + i * unit);
    } else {
        // Packets: a count byte, then either one pixel to repeat or that many pixels.
        size_t done = 0;
        while (done < count && !colourMissing) {
            if (at >= end)
                return Refuse(out, error, "the picture is cut short");
            const uint8_t head = p[at++];
            const size_t length = static_cast<size_t>(head & 0x7F) + 1;
            const bool run = (head & 0x80) != 0;
            if (length > count - done)
                return Refuse(out, error, "the packed pixels run past the end of the picture");
            if ((run ? unit : unit * length) > end - at)
                return Refuse(out, error, "the picture is cut short");
            for (size_t i = 0; i < length && !colourMissing; ++i)
                colourMissing = !put(done + i, p + at + (run ? 0 : i * unit));
            at += run ? unit : unit * length;
            done += length;
        }
    }
    if (colourMissing)
        return Refuse(out, error, "a pixel names a colour the palette does not have");
    return true;
}

// ------------------------------------------------------------------------------------------- DDS
namespace {

uint32_t Le32(const uint8_t* p)
{
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}

// A colour stored in 16 bits (5 red, 6 green, 5 blue), widened so that the brightest stays 255.
void From565(unsigned packed, int* rgb)
{
    const unsigned red = packed >> 11 & 31, green = packed >> 5 & 63, blue = packed & 31;
    rgb[0] = static_cast<int>(red << 3 | red >> 2);
    rgb[1] = static_cast<int>(green << 2 | green >> 4);
    rgb[2] = static_cast<int>(blue << 3 | blue >> 2);
}

// The colour half of a block: two colours, two more worked out from them, and two bits a pixel
// to pick one. With `mayHaveHoles` (DXT1) a block whose first colour is not the larger number has
// only one colour in between, and its fourth pick is "nothing here".
void ColourBlock(const uint8_t* block, bool mayHaveHoles, uint8_t (*pixels)[4])
{
    const unsigned first = static_cast<unsigned>(block[0]) | static_cast<unsigned>(block[1]) << 8;
    const unsigned second = static_cast<unsigned>(block[2]) | static_cast<unsigned>(block[3]) << 8;
    int colours[4][4];
    From565(first, colours[0]);
    From565(second, colours[1]);
    colours[0][3] = colours[1][3] = colours[2][3] = colours[3][3] = 255;
    if (first > second || !mayHaveHoles) {
        for (int c = 0; c < 3; ++c) {
            colours[2][c] = (2 * colours[0][c] + colours[1][c]) / 3;
            colours[3][c] = (colours[0][c] + 2 * colours[1][c]) / 3;
        }
    } else {
        for (int c = 0; c < 3; ++c) {
            colours[2][c] = (colours[0][c] + colours[1][c]) / 2;
            colours[3][c] = 0;
        }
        colours[3][3] = 0;
    }
    const uint32_t picks = Le32(block + 4);
    for (int i = 0; i < 16; ++i) {
        const int* colour = colours[picks >> (2 * i) & 3];
        for (int c = 0; c < 4; ++c)
            pixels[i][c] = static_cast<uint8_t>(colour[c]);
    }
}

// DXT3's alpha: four bits for each pixel.
void PlainAlphaBlock(const uint8_t* block, uint8_t (*pixels)[4])
{
    for (int i = 0; i < 16; ++i)
        pixels[i][3] = static_cast<uint8_t>((block[i / 2] >> (i % 2 * 4) & 15) * 17);
}

// DXT5's alpha: two values and three bits a pixel to pick between them. With the first above the
// second there are six steps in between; otherwise four, then "none" and "all".
void SteppedAlphaBlock(const uint8_t* block, uint8_t (*pixels)[4])
{
    int alphas[8];
    alphas[0] = block[0];
    alphas[1] = block[1];
    if (alphas[0] > alphas[1]) {
        for (int i = 1; i <= 6; ++i)
            alphas[i + 1] = ((7 - i) * alphas[0] + i * alphas[1]) / 7;
    } else {
        for (int i = 1; i <= 4; ++i)
            alphas[i + 1] = ((5 - i) * alphas[0] + i * alphas[1]) / 5;
        alphas[6] = 0;
        alphas[7] = 255;
    }
    uint64_t picks = 0;
    for (int i = 0; i < 6; ++i)
        picks |= static_cast<uint64_t>(block[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i)
        pixels[i][3] = static_cast<uint8_t>(alphas[picks >> (3 * i) & 7]);
}

// Where a colour sits in a pixel that is not packed: which byte, or -1 if the mask is not one whole byte.
int ByteOfMask(uint32_t mask)
{
    for (int i = 0; i < 4; ++i)
        if (mask == 0xFFu << (8 * i))
            return i;
    return -1;
}

}  // namespace

bool DecodeDds(std::string_view bytes, Image* out, std::string* error)
{
    *out = Image();
    if (error != nullptr)
        error->clear();
    // "DDS ", then a header of 124 bytes: sizes at 12 and 16, the pixel format at 76.
    constexpr size_t kHeader = 128;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(bytes.data());
    if (bytes.size() < kHeader || bytes.substr(0, 4) != "DDS ")
        return Refuse(out, error, bytes.size() < kHeader ? "too short to be a DDS picture" : "not a DDS picture");
    const uint32_t height = Le32(p + 12), width = Le32(p + 16);
    const uint32_t formatFlags = Le32(p + 80), bits = Le32(p + 88);
    const std::string_view kind = bytes.substr(84, 4);
    if (width == 0 || height == 0)
        return Refuse(out, error, "the picture is empty");
    if (width > static_cast<uint32_t>(kMaxSide) || height > static_cast<uint32_t>(kMaxSide))
        return Refuse(out, error, "the picture is larger than " + std::to_string(kMaxSide) + " pixels a side");
    const size_t w = width, h = height, available = bytes.size() - kHeader;
    const uint8_t* body = p + kHeader;

    constexpr uint32_t kHasKind = 0x4, kPlainColour = 0x40;
    if ((formatFlags & kHasKind) != 0) {
        const bool dxt1 = kind == "DXT1", dxt3 = kind == "DXT3", dxt5 = kind == "DXT5";
        if (!dxt1 && !dxt3 && !dxt5)
            return Refuse(out, error, "a DDS picture of a kind that is not read");
        // Blocks of four by four pixels, row by row; the last of a row or column may reach past the edge.
        const size_t across = (w + 3) / 4, down = (h + 3) / 4, blockBytes = dxt1 ? 8 : 16;
        if (across * down * blockBytes > available)
            return Refuse(out, error, "the picture is cut short");
        out->width = static_cast<int>(w);
        out->height = static_cast<int>(h);
        out->rgba.assign(w * h * 4, 0);
        for (size_t by = 0; by < down; ++by) {
            for (size_t bx = 0; bx < across; ++bx) {
                const uint8_t* block = body + (by * across + bx) * blockBytes;
                uint8_t pixels[16][4];
                ColourBlock(dxt1 ? block : block + 8, dxt1, pixels);
                if (dxt3)
                    PlainAlphaBlock(block, pixels);
                else if (dxt5)
                    SteppedAlphaBlock(block, pixels);
                for (size_t i = 0; i < 16; ++i) {
                    const size_t x = bx * 4 + i % 4, y = by * 4 + i / 4;
                    if (x < w && y < h)
                        std::copy(pixels[i], pixels[i] + 4, &out->rgba[(y * w + x) * 4]);
                }
            }
        }
        return true;
    }

    if ((formatFlags & kPlainColour) != 0 && (bits == 32 || bits == 24)) {
        // Not packed: rows from the top down, each colour a whole byte somewhere in the pixel.
        const size_t unit = bits / 8;
        const int red = ByteOfMask(Le32(p + 92)), green = ByteOfMask(Le32(p + 96)), blue = ByteOfMask(Le32(p + 100));
        const uint32_t alphaMask = Le32(p + 104);
        const int alpha = alphaMask == 0 ? -1 : ByteOfMask(alphaMask);
        const int last = static_cast<int>(unit) - 1;
        if (red < 0 || green < 0 || blue < 0 || red > last || green > last || blue > last || (alphaMask != 0 && (alpha < 0 || alpha > last)))
            return Refuse(out, error, "a DDS picture of a kind that is not read");
        if (w * h * unit > available)
            return Refuse(out, error, "the picture is cut short");
        out->width = static_cast<int>(w);
        out->height = static_cast<int>(h);
        out->rgba.resize(w * h * 4);
        for (size_t i = 0; i < w * h; ++i) {
            const uint8_t* pixel = body + i * unit;
            uint8_t* to = &out->rgba[i * 4];
            to[0] = pixel[red];
            to[1] = pixel[green];
            to[2] = pixel[blue];
            to[3] = alpha < 0 ? 255 : pixel[alpha];
        }
        return true;
    }
    return Refuse(out, error, "a DDS picture of a kind that is not read");
}

bool LoadTexture(const std::filesystem::path& file, Image* out, std::string* error)
{
    *out = Image();
    UtfFile tree;
    std::string reason;
    if (!LoadUtf(file, &tree, &reason))
        return Refuse(out, error, reason);

    // "Texture library/<name>/MIP0" holds a whole TGA file (MIP1 and on are its smaller copies);
    // "Texture library/<name>/MIPS" holds a whole DDS file, smaller copies included.
    static const std::string_view kLibrary = "Texture library/";
    for (const UtfFile::Leaf& leaf : tree.leaves) {
        const std::string_view path = leaf.path;
        const size_t slash = path.rfind('/');
        if (path.size() <= kLibrary.size() || !EqualsNoCase(path.substr(0, kLibrary.size()), kLibrary) || slash == std::string_view::npos ||
            slash < kLibrary.size())
            continue;
        const std::string_view kindOfLeaf = path.substr(slash + 1);
        const bool dds = EqualsNoCase(kindOfLeaf, "MIPS");
        if (!dds && !EqualsNoCase(kindOfLeaf, "MIP0"))
            continue;
        if (!(dds ? DecodeDds(tree.Data(leaf), out, &reason) : DecodeTga(tree.Data(leaf), out, &reason)))
            return Refuse(out, error, file.filename().u8string() + ": " + reason);
        if (error != nullptr)
            error->clear();
        return true;
    }
    return Refuse(out, error, file.filename().u8string() + ": it holds no texture");
}

bool LoadItemIcon(const std::filesystem::path& file, Image* out, std::string* error)
{
    if (!LoadTexture(file, out, error))
        return false;
    for (size_t i = 3; i < out->rgba.size(); i += 4)
        out->rgba[i] = 255;
    return true;
}

Image Resized(const Image& source, int width, int height)
{
    Image out;
    if (source.width <= 0 || source.height <= 0 || width <= 0 || height <= 0 ||
        source.rgba.size() != static_cast<size_t>(source.width) * static_cast<size_t>(source.height) * 4)
        return out;
    if (width == source.width && height == source.height)
        return source;

    // Across first, then down.
    const std::vector<Span> across = Spans(source.width, width), down = Spans(source.height, height);
    std::vector<double> wide(static_cast<size_t>(width) * static_cast<size_t>(source.height) * 4);
    for (int y = 0; y < source.height; ++y) {
        for (int x = 0; x < width; ++x) {
            const Span& span = across[static_cast<size_t>(x)];
            double* sum = &wide[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4];
            for (size_t i = 0; i < span.weights.size(); ++i) {
                const uint8_t* pixel = source.At(span.first + static_cast<int>(i), y);
                for (int c = 0; c < 4; ++c)
                    sum[c] += pixel[c] * span.weights[i];
            }
        }
    }
    out.width = width;
    out.height = height;
    out.rgba.resize(static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    for (int y = 0; y < height; ++y) {
        const Span& span = down[static_cast<size_t>(y)];
        for (int x = 0; x < width; ++x) {
            double sum[4] = {0.0, 0.0, 0.0, 0.0};
            for (size_t i = 0; i < span.weights.size(); ++i) {
                const double* pixel = &wide[((static_cast<size_t>(span.first) + i) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4];
                for (int c = 0; c < 4; ++c)
                    sum[c] += pixel[c] * span.weights[i];
            }
            uint8_t* pixel = &out.rgba[(static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x)) * 4];
            for (int c = 0; c < 4; ++c)
                pixel[c] = static_cast<uint8_t>(std::min(255.0, std::max(0.0, sum[c] + 0.5)));
        }
    }
    return out;
}

}  // namespace fl
