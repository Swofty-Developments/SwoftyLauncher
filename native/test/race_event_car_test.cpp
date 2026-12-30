// Host-native unit test for the core's race control car guard (native/src/core/guards/session/race_event_car_logic.hpp).
// Built and run by native/test/run_tests.sh race_event_car.

#include "core/guards/session/race_event_car_logic.hpp"

#include <cstdio>

namespace re = runtime::race_event_car;

static int failures;

static void expect(bool ok, const char *what)
{
    if (!ok) {
        std::printf("FAIL %s\n", what);
        failures++;
    }
}

int main()
{
    auto code = re::NEXT_CODE;
    expect(re::next_matches(code), "the next event code");
    code[8] = 0x44;
    code[25] = 0xac;
    expect(re::next_matches(code), "its displacements differ by build");
    code[0] = 0x90;
    expect(!re::next_matches(code), "other code at the next event");

    re::Filed filed;
    uint32_t driver = 0;
    expect(!filed.driver(0x39, 0, driver), "nothing filed");
    expect(re::detail(filed, 0x39, 22) == ": 22 grid places", "a penalty with no noted driver");
    filed.note(0x2f, 720896, 22);
    filed.note(0x30, 1, 5);
    filed.note(0x3d, 2, 22);
    expect(filed.driver(0x39, 22, driver) && driver == 720896, "the driver of the queued penalty");
    expect(!filed.driver(0x39, 3, driver), "other places are not that penalty");
    expect(!filed.driver(0x3b, 22, driver), "another kind is not that penalty");
    expect(re::detail(filed, 0x39, 22) == ": 22 grid places for driver id 720896", "the line names the driver");
    expect(re::detail(filed, 0x0e, 22).empty(), "an event that is no grid penalty adds nothing");

    if (failures)
        return 1;
    std::printf("race control car guard: ok\n");
    return 0;
}
