// Host-native unit test for the core's upgrade part rates guard (native/src/core/guards/career/upgrade_rates_logic.hpp).
// Built and run by native/test/run_tests.sh upgrade_rates.

#include "core/guards/career/upgrade_rates_logic.hpp"

#include <cstdio>
#include <string>

namespace ur = runtime::upgrade_rates;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

int main()
{
    expect(ur::skips(0), "a null part is skipped");
    expect(!ur::skips(0x1bc6d6c8), "a part that is there is written");

    ur::Seen seen;
    expect(seen.first(0x02520000, 1), "a car's empty slot is logged the first time");
    expect(!seen.first(0x02520000, 1), "and not again");
    expect(seen.first(0x02520000, 2), "the car's next empty slot is logged");
    expect(seen.first(0x00130000, 1), "another car's slot is logged");
    expect(seen.first(0, 0), "driver 0 in slot 0 is a car and slot too");
    for (uint32_t i = 4; i < ur::LOG_LIMIT; i++)
        seen.first(i + 1, 0);
    expect(!seen.first(0x7fff0000, 0), "the log is bounded");

    std::string line = ur::skipped(0x02520000, 0x01de0000, 1, "f1_career_f06");
    expect(line == "upgrade part rates: the car of driver 02520000 (team 01de0000) has no part in slot 1 (data group "
                   "f1_career_f06); its wear rates are left unset",
           "the line names the car, slot and data group");
    expect(ur::skipped(1, 2, 3, "").find("(data group unknown)") != std::string::npos,
           "an unreadable data group reads as unknown");

    if (failed) {
        std::printf("%d failed\n", failed);
        return 1;
    }
    std::printf("upgrade part rates: all checks passed\n");
    return 0;
}
