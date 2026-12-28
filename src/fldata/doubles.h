// Multiplying and adding doubles so that it comes to the same on every thread.
//
// Direct3D 8 sets the old floating point unit of the thread that makes the device to single precision,
// unless it is asked not to, and the game does not ask. The window's pages call this library on that
// thread. Everything here is built for SSE2, whose own precision nothing touches. But by the calling
// convention of 32-bit code a double that a function returns comes back in the old unit, and when it
// is only multiplied by something, or added to it, and stored, the compiler may do that right there: with
// seven digits instead of sixteen. 0.004 is then a little more than it is, and 0.1 / 0.004 no longer 25.
//
// So: a product or a sum with a double that a function has just returned, or that is itself returned, goes
// through here where a count, a price or an order hangs on it. tests/test_precision.cpp has the library
// work things out with the unit set as the game has it, and compares.
#pragma once

#include <emmintrin.h>

namespace fl {

inline double Times(double a, double b)
{
    return _mm_cvtsd_f64(_mm_mul_sd(_mm_set_sd(a), _mm_set_sd(b)));
}

inline double Plus(double a, double b)
{
    return _mm_cvtsd_f64(_mm_add_sd(_mm_set_sd(a), _mm_set_sd(b)));
}

}  // namespace fl
