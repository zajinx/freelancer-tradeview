#include "format.h"

#include <cmath>

namespace fl {

std::string FormatNumber(double value)
{
    if (!(std::fabs(value) < 1.0e18))
        return value < 0.0 ? "-?" : "?";  // out of any range this game has, or not a number
    const long long rounded = std::llround(value);
    unsigned long long digits = rounded < 0 ? static_cast<unsigned long long>(-rounded) : static_cast<unsigned long long>(rounded);

    std::string reversed;
    int count = 0;
    do {
        if (count != 0 && count % 3 == 0)
            reversed.push_back(',');
        reversed.push_back(static_cast<char>('0' + digits % 10));
        digits /= 10;
        ++count;
    } while (digits != 0);
    if (rounded < 0)
        reversed.push_back('-');
    return std::string(reversed.rbegin(), reversed.rend());
}


// Western European letters; the dashes, curly quotes and ellipsis the game's texts use; and the
// raised and lowered figures of its data sheets (a planet's mass as a power of ten, H2O).
// Measured on Freelancer: HD Edition 0.7: every name, description, rumour and news text stays
// inside these (test_fulldata_lore.cpp).
const unsigned short kTextRanges[] = {0x0020, 0x00FF, 0x2010, 0x2027, 0x2070, 0x209F, 0};

bool InTextRanges(char32_t character)
{
    for (const unsigned short* range = kTextRanges; range[0] != 0; range += 2) {
        if (character >= range[0] && character <= range[1])
            return true;
    }
    return false;
}

std::string EndSentence(std::string text)
{
    if (!text.empty() && text.back() != '.')
        text += '.';
    return text;
}

}  // namespace fl
