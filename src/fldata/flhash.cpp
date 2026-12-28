#include "flhash.h"

namespace fl {
namespace {

// A table-driven CRC over the lower-cased name, 30 bits wide, with the top bit set at the end.
// Checked against the name/number pairs in the game's initialworld.ini (see test_flhash.cpp).
const unsigned kLogicalBits = 30;
const uint32_t kPolynomial = 0xA001u << (kLogicalBits - 16);

struct Table {
    uint32_t value[256];
    Table()
    {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t x = i;
            for (int bit = 0; bit < 8; ++bit)
                x = (x & 1) ? (x >> 1) ^ kPolynomial : x >> 1;
            value[i] = x;
        }
    }
};

}  // namespace

uint32_t CreateId(std::string_view nickname)
{
    static const Table table;

    uint32_t hash = 0;
    for (const char c : nickname) {
        unsigned char byte = static_cast<unsigned char>(c);
        if (byte >= 'A' && byte <= 'Z')
            byte = static_cast<unsigned char>(byte + ('a' - 'A'));
        hash = (hash >> 8) ^ table.value[(hash ^ byte) & 0xFF];
    }
    // The game swaps the byte order and then drops the two lowest bits.
    hash = (hash >> 24) | ((hash >> 8) & 0x0000FF00u) | ((hash << 8) & 0x00FF0000u) | (hash << 24);
    return (hash >> (32 - kLogicalBits)) | 0x80000000u;
}

}  // namespace fl
