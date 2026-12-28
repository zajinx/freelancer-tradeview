#pragma once

#include <cstdint>
#include <string_view>

namespace fl {

// The 32-bit number Freelancer makes from a nickname. Upper and lower case give the same number.
// Some data refers to objects by this number instead of by name (locked gates in
// initialworld.ini, for one).
uint32_t CreateId(std::string_view nickname);

}  // namespace fl
