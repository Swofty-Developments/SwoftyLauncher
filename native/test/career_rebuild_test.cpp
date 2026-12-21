#include "core/boxes/picker/career_rebuild_logic.hpp"

#include <cstdio>

static int failures;

#define CHECK(cond, msg)                                                                                                         \
    do {                                                                                                                         \
        if (cond) {                                                                                                              \
            printf("ok  : %s\n", msg);                                                                                           \
        } else {                                                                                                                 \
            printf("FAIL: %s\n", msg);                                                                                           \
            failures++;                                                                                                          \
        }                                                                                                                        \
    } while (0)

int main()
{
    using namespace era_picker::career_rebuild;
    Facts f;
    CHECK(step(f) == Step::not_career && !runs(step(f)), "a rebuild outside a career puts nothing in");
    f.career = true;
    f.season_known = true;
    CHECK(step(f) == Step::apply && runs(step(f)), "a career rebuild with its season known puts the season's rules in first");
    f.applied = true;
    CHECK(step(f) == Step::keep && !runs(step(f)), "a rebuild after the rules are in keeps them");
    f.applied = false;
    f.season_known = false;
    CHECK(step(f) == Step::unknown_season && !runs(step(f)), "a rebuild before the career's season is known waits for it");
    CHECK(line(step(f), "x").find("not known yet") != std::string::npos, "and says so");
    f.season_known = true;
    f.lock_free = false;
    CHECK(step(f) == Step::busy && !runs(step(f)), "a rebuild inside a session load leaves the rules to the load");
    f.lock_free = true;
    f.off = true;
    CHECK(step(f) == Step::off && line(step(f), "x").empty(), "SWOFTY_CAREER_RULES=0 puts nothing in and says nothing");

    Lookups lookups;
    int found = 0;
    std::string answer;
    auto find = [&] {
        found++;
        return answer;
    };
    Season season{"dc-1", "f1_career_x", 2008, 0x1000, false};
    for (int i = 0; i < 60; i++)
        lookups.key(season, find);
    CHECK(found == 1, "a run of rebuilds looks the season up once, even when it has no rules to put in");
    answer = "box|host|mode";
    CHECK(lookups.key(season, find).empty(), "and keeps that answer");
    lookups.forget();
    CHECK(lookups.key(season, find) == answer && found == 2, "a season change or a put back looks it up again");
    Season next = season;
    next.year = 2009;
    lookups.key(next, find);
    next.mode = 0x2000;
    lookups.key(next, find);
    next.career = "dc-2";
    lookups.key(next, find);
    CHECK(found == 5, "another year, setup mode or career is another lookup");
    return failures ? 1 : 0;
}
