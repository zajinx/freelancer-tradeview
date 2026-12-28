// Runner for the fldata tests. Usage: fldata_tests [text]   (only tests whose name contains text)
// Exit code: the number of failed tests.
#include "testing.h"

#include <cstdio>
#include <cstring>

namespace testing {

int g_checks = 0;

namespace {
int g_failuresInTest = 0;
bool g_skipped = false;
}  // namespace

std::vector<Case>& Cases()
{
    static std::vector<Case> cases;
    return cases;
}

void Fail(const char* file, int line, const std::string& message)
{
    const char* name = std::strrchr(file, '\\');
    if (name == nullptr) name = std::strrchr(file, '/');
    std::printf("    %s(%d): %s\n", name ? name + 1 : file, line, message.c_str());
    ++g_failuresInTest;
}

void Skip(const std::string& reason)
{
    std::printf("    skipped: %s\n", reason.c_str());
    g_skipped = true;
}

}  // namespace testing

int main(int argc, char** argv)
{
    const char* filter = argc > 1 ? argv[1] : nullptr;
    int run = 0, failed = 0, skipped = 0;
    for (const testing::Case& test : testing::Cases()) {
        if (filter != nullptr && std::strstr(test.name, filter) == nullptr)
            continue;
        testing::g_failuresInTest = 0;
        testing::g_skipped = false;
        std::printf("%s\n", test.name);
        test.run();
        ++run;
        if (testing::g_failuresInTest != 0) {
            std::printf("  FAIL %s\n", test.name);
            ++failed;
        } else if (testing::g_skipped) {
            ++skipped;
        }
    }
    std::printf("\n%d tests, %d checks, %d failed, %d skipped\n", run, testing::g_checks, failed, skipped);
    return failed;
}
