// Host-native unit test for the core's blank UI element guard (native/src/core/guards/engine/blank_element_logic.hpp).
// Built and run by native/test/run_tests.sh blank_element.

#include "core/guards/engine/blank_element_logic.hpp"

#include <cstdio>

namespace be = runtime::blank_element;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

int main()
{
    expect(be::has_no_factory(0), "a missed lookup leaves no factory");
    expect(!be::has_no_factory(0x145898620), "a found factory is called");
    expect(be::has_no_element(0), "a caller given no element stops");
    expect(!be::has_no_element(0x20000000), "one given an element goes on");

    uint8_t exit_bytes[] = {0x48, 0x89, 0xf0, 0x48, 0x83, 0xc4, 0x48, 0x5b, 0x5d, 0x5f,
                            0x5e, 0x41, 0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0xc3};
    expect(be::is_exit(exit_bytes), "the function's return is recognised");
    exit_bytes[6] = 0x28;
    expect(!be::is_exit(exit_bytes), "a return for another frame size is refused");

    expect(0x14416352d + be::EXIT_FROM_SITE == 0x1441637b9, "the return on the database build");
    expect(0x144165afd + be::EXIT_FROM_SITE == 0x144165d89, "the return on Steam 26566308");

    be::Tally tally;
    expect(tally.first(), "the first skip is logged");
    expect(!tally.first(), "later ones are not");

    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
