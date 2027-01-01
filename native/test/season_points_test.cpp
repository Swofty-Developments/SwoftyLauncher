// Host-native unit test for a finished season's points rebuild (native/src/core/boxes/picker/season_points_logic.hpp).
// Built and run by native/test/run_tests.sh season_points.

#include "core/boxes/picker/season_points_logic.hpp"

#include <cstdint>
#include <cstdio>

namespace sp = era_picker::season_points;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

struct Race {
    uint64_t *preset;
    uint64_t seen;
    bool throws;
};

static void rebuild(void *arg)
{
    auto *r = static_cast<Race *>(arg);
    r->seen = *r->preset;
    if (r->throws)
        throw 1;
}

static void restore(void *held) { static_cast<sp::Swaps *>(held)->restore(); }

int main()
{
    expect(sp::finished_year(2009, 1, 0, 1) == 2008, "the season before 2009's is 2008");
    expect(sp::finished_year(2012, 4, 1, 4) == 2009, "a season further back counts from the known year");
    expect(sp::finished_year(2009, 1, 1, 2) == 2009, "a year known from before the season turned over still dates it");
    expect(sp::finished_year(2009, 1, 1, 1) == 0, "the current season has no finished year");
    expect(sp::finished_year(2009, 1, 2, 1) == 0, "nor has a season after it");
    expect(sp::finished_year(0, 1, 0, 1) == 0 && sp::finished_year(2009, -1, 0, 1) == 0, "no year known, no past year");

    uint64_t race = 100, race_2 = 200;
    sp::Swaps held;
    expect(!held.swap(&race, 100) && held.size() == 0, "a session already on the preset is left alone");
    expect(held.swap(&race, 7) && held.swap(&race_2, 7) && held.swap(&race, 8), "sessions take the season's preset");

    Race r{&race, 0, false};
    sp::restoring(rebuild, &r, restore, &held);
    expect(r.seen == 8, "the rebuild counts with the season's preset");
    expect(race == 100 && race_2 == 200 && held.size() == 0, "and every session gets its own preset back");

    held.swap(&race, 7);
    r.throws = true;
    bool threw = false;
    try {
        sp::restoring(rebuild, &r, restore, &held);
    } catch (int) {
        threw = true;
    }
    expect(threw && r.seen == 7 && race == 100, "the preset goes back when the rebuild throws");

    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
