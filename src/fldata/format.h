#pragma once

#include <string>

namespace fl {

// A whole number with its thousands separated by commas, the way the game shows credits:
// 1234567.4 gives "1,234,567". Rounds to the nearest whole number.
std::string FormatNumber(double value);


// The characters the game's texts are written in, as pairs of first and last character with a 0
// after the last pair: what a font has to hold to show any of them.
extern const unsigned short kTextRanges[];
bool InTextRanges(char32_t character);

// The text as a sentence: with a full stop after it, unless it ends in one already
// ("Owned by Liberty Police, Inc.").
std::string EndSentence(std::string text);

}  // namespace fl
