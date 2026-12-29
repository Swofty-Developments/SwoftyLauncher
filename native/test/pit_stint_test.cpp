// Host-native unit test for the core's pit strategy stint guard (native/src/core/guards/session/pit_stint_logic.hpp).
// Built and run by native/test/run_tests.sh pit_stint.

#include "core/guards/session/pit_stint_logic.hpp"

#include <cstdio>

namespace ps = runtime::pit_stint;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

int main()
{
    expect(ps::no_compound(0xffffffff), "the preset -1 is skipped");
    expect(ps::no_compound(0x00000000ffffffffull), "-1 in the low half is skipped whatever the high half holds");
    expect(!ps::no_compound(0), "compound 0 runs the game's code");
    expect(!ps::no_compound(5), "any other compound runs the game's code");
    expect(!ps::no_compound(0xffffffff00000003ull), "only the low half is read, as the game reads r13d");
    expect(ps::stint_count(0x1000, 0x1000 + 2 * ps::STINT_SIZE) == 2, "the stints are counted");
    expect(ps::stint_count(0, 0) == 0, "no stints count as none");
    expect(ps::stint_count(0x2000, 0x1000) == 0, "a reversed vector counts as none");
    return failed ? 1 : 0;
}
