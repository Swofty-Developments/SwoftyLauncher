// Host-native unit test for the core's restriction condition guard (native/src/core/guards/session/option_condition_logic.hpp).
// Built and run by native/test/run_tests.sh option_condition.

#include "core/guards/session/option_condition_logic.hpp"

#include <cstdio>
#include <string>

namespace oc = runtime::option_condition;

int failures = 0;

void expect(bool ok, const char *what)
{
    if (!ok) {
        std::printf("FAIL %s\n", what);
        failures++;
    }
}

int main()
{
    expect(oc::known_kind(0) && oc::known_kind(1), "the mask and the range are the game's kinds");
    expect(!oc::known_kind(2) && !oc::known_kind(0xff), "every other index is one the game throws on");

    const uintptr_t begin = 0x1000, end = begin + 3 * oc::ENTRY_STRIDE;
    expect(oc::index_of(begin, begin, end) == 0, "first entry");
    expect(oc::index_of(begin + 2 * oc::ENTRY_STRIDE, begin, end) == 2, "last entry");
    expect(oc::index_of(end, begin, end) == -1, "past the end");
    expect(oc::index_of(begin - oc::ENTRY_STRIDE, begin, end) == -1, "before the list");
    expect(oc::index_of(begin + 8, begin, end) == -1, "not on an entry");
    expect(oc::index_of(begin, 0, 0) == -1, "no list");
    expect(oc::index_text(2) == "2", "index as a number");
    expect(oc::index_text(-1).find("list moved") != std::string::npos, "a moved list is said");

    oc::Lifted lifted;
    expect(std::string(lifted.has(0x10)) == "no", "nothing lifted");
    lifted.mark(0x10);
    lifted.mark(0x10);
    lifted.mark(0);
    expect(std::string(lifted.has(0x10)) == "yes", "lifted option");
    expect(std::string(lifted.has(0x20)) == "no", "another option");
    expect(std::string(lifted.has(0)) == "no", "no option");
    for (uintptr_t i = 1; i <= oc::MAX_LIFTED; i++)
        lifted.mark(0x1000 + i);
    expect(std::string(lifted.has(0x10)) == "yes", "kept when full");
    expect(std::string(lifted.has(0x20)) == "unknown", "a full table cannot say no");

    oc::ReplayRead replay;
    expect(replay.text(5000) == "not watched on this build", "no replay wrapper");
    replay.watched = true;
    expect(replay.text(5000) == "none read since the game started", "no replay");
    replay.reading = 1;
    expect(replay.text(5000) == "being read now", "during the read");
    replay.reading = 0;
    replay.read_ms = 2000;
    expect(replay.text(12500) == "last read 10 s ago", "after the read");

    oc::Seen seen;
    expect(seen.fresh(1, 2), "first time");
    expect(!seen.fresh(1, 2), "once per entry");
    expect(seen.fresh(1, 3), "another entry");
    for (uintptr_t i = 0; i < oc::MAX_LOGGED; i++)
        seen.fresh(2, i);
    expect(!seen.fresh(3, 3), "capped");

    if (!failures)
        std::printf("option_condition: all checks passed\n");
    return failures ? 1 : 0;
}
