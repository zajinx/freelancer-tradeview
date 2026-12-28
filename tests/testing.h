// A very small test harness: no third-party dependency, one header.
//
//   TEST(name) { CHECK(condition); CHECK_EQ(actual, expected); }
//
// A failed check is reported with file and line and the test carries on, so one run shows every
// failure. tests/test_main.cpp holds the runner.
#pragma once

#include <cmath>
#include <sstream>
#include <string>
#include <vector>

namespace testing {

struct Case {
    const char* name;
    void (*run)();
};

std::vector<Case>& Cases();

struct Registrar {
    Registrar(const char* name, void (*run)()) { Cases().push_back({name, run}); }
};

extern int g_checks;
void Fail(const char* file, int line, const std::string& message);
void Skip(const std::string& reason);  // the current test could not run here (say why); not a failure

template <class A, class B>
void CheckEq(const A& actual, const B& expected, const char* actualText, const char* expectedText, const char* file, int line)
{
    ++g_checks;
    if (!(actual == expected)) {
        std::ostringstream s;
        s << actualText << " is " << actual << ", expected " << expected << " (" << expectedText << ")";
        Fail(file, line, s.str());
    }
}

inline void CheckNear(double actual, double expected, double tolerance, const char* actualText, const char* file, int line)
{
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        std::ostringstream s;
        s << actualText << " is " << actual << ", expected " << expected << " (within " << tolerance << ")";
        Fail(file, line, s.str());
    }
}

}  // namespace testing

#define TEST(name)                                                   \
    static void tv_test_##name();                                    \
    static testing::Registrar tv_registrar_##name(#name, &tv_test_##name); \
    static void tv_test_##name()

#define CHECK(condition)                                             \
    do {                                                             \
        ++testing::g_checks;                                         \
        if (!(condition)) testing::Fail(__FILE__, __LINE__, #condition); \
    } while (0)

#define CHECK_EQ(actual, expected) testing::CheckEq((actual), (expected), #actual, #expected, __FILE__, __LINE__)
#define CHECK_NEAR(actual, expected, tolerance) testing::CheckNear((actual), (expected), (tolerance), #actual, __FILE__, __LINE__)
