// Host-native unit test for the core's strategy row stint guard
// (native/src/core/guards/session/strategy_stints_logic.hpp). Built and run by native/test/run_tests.sh strategy_stints.

#include "core/guards/session/strategy_stints_logic.hpp"

#include <cstdio>

namespace ss = runtime::strategy_stints;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

static uint32_t copied(uint32_t stints)
{
    uint64_t left = stints;
    uint32_t n = 0;
    while (left) {
        left = ss::capped(left);
        n++;
        left = static_cast<uint32_t>(left) - 1;
    }
    return n;
}

int main()
{
    expect(copied(1) == 1, "one stint is copied");
    expect(copied(5) == 5, "five stints fill the row");
    expect(copied(6) == 5, "a sixth stint is left off");
    expect(copied(40) == 5, "a long strategy fills the row and no more");
    expect(ss::capped(0xffffffff00000003ull) == 0xffffffff00000003ull, "only the low half is the count");
    return failed ? 1 : 0;
}
