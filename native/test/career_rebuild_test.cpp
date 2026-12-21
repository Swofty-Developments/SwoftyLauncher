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
    return failures ? 1 : 0;
}
