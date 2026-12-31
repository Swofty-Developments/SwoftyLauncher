#include "../src/core/diagnostics/lobby_loop_logic.hpp"

#include <cstdio>

static int failures;

static void expect(bool ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += !ok;
}

int main()
{
    namespace ll = runtime::lobby_loop;
    ll::Flips f;
    expect(!f.change(5, 0) && !f.change(5, 1) && f.changes == 0, "the first scenario and the same one again are no change");
    bool early = false;
    for (int i = 1; i <= 10; ++i)
        early = early || (f.change(uint8_t(i % 2 ? 14 : 5), uint64_t(i) * 100) && f.due(uint64_t(i) * 100));
    expect(!early, "ten changes in ten seconds are not a loop");
    expect(f.change(14, 1100) && f.due(1100) && f.looping, "the eleventh is");
    int reports = 1;
    for (uint64_t i = 12; i < 4000; ++i)
        if (f.change(uint8_t(i % 2 ? 14 : 5), i * 100) && f.due(i * 100))
            ++reports;
    expect(reports == ll::REPORTS, "a lobby is told at most three times");
    expect(!f.stopped(399900 + 9999), "a loop that changed within ten seconds has not stopped");
    expect(f.stopped(399900 + 10000) && !f.stopped(399900 + 20000), "its stop is said once");
    std::string line = ll::flips_line(f, 2, "a.dll+0x1", "b.dll+0x2");
    expect(line.find("5 <-> 14") != std::string::npos || line.find("14 <-> 5") != std::string::npos, "both values are named");
    expect(line.find("role guest") != std::string::npos && line.find("a.dll+0x1") != std::string::npos &&
               line.find("b.dll+0x2") != std::string::npos,
           "with the role and both callers");

    ll::Flips slow;
    bool loop = false;
    for (uint64_t i = 0; i < 100; ++i)
        loop = loop || (slow.change(uint8_t(i % 2), i * 1001) && slow.due(i * 1001));
    expect(!loop && !slow.stopped(1000000), "a change a second is browsing, with no line");

    ll::Level level;
    expect(level.due(31, 64) == 0 && level.due(32, 64) == 50 && level.due(33, 64) == 0, "half is said once");
    expect(level.due(60, 64) == 75 && level.due(64, 64) == 0, "three quarters too");
    ll::Level jumped;
    expect(jumped.due(60, 64) == 50 && jumped.due(60, 64) == 75 && jumped.due(1, 0) == 0, "a jump past both says both");

    return failures ? 1 : 0;
}
