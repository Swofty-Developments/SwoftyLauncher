// Host-native unit test for the My Team overview's tile rules (native/src/core/career/my_team/overview_logic.hpp):
// tile names, the done flag offsets the overview reads (setup record +0x3c owner, +0x3d team, +0x3e corporate, +0x3f
// race gear) and that a hidden tile counts as done for the tiles after it.
// Built and run by native/test/run_tests.sh my_team_overview.

#include "core/career/my_team/overview_logic.hpp"

#include <cstdio>

namespace ol = career::my_team::overview_logic;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

int main()
{
    CHECK(ol::tile_index("owner") == 0);
    CHECK(ol::tile_index("team") == 2);
    CHECK(ol::tile_index("corporate") == 3);
    CHECK(ol::tile_index("race_gear") == 4);
    CHECK(ol::tile_index("advance") == -1);
    CHECK(ol::tile_index("Team") == -1);
    CHECK(ol::tile_index(nullptr) == -1);

    CHECK(ol::done_flag(0) == 0x3c);
    CHECK(ol::done_flag(2) == 0x3d);
    CHECK(ol::done_flag(3) == 0x3e);
    CHECK(ol::done_flag(4) == 0x3f);
    CHECK(!ol::has_flag(1));
    CHECK(ol::has_flag(3));
    CHECK(!ol::has_flag(5));

    bool fresh[ol::TILE_COUNT] = {false, false, false, false, false};
    CHECK(ol::enabled(0, fresh, 0));
    CHECK(!ol::enabled(0, fresh, 1));

    bool owner_background[ol::TILE_COUNT] = {true, true, false, false, false};
    uint32_t team_corporate = 1u << 2 | 1u << 3;
    CHECK(!ol::enabled(0, owner_background, 4));
    CHECK(ol::enabled(team_corporate, owner_background, 4));
    CHECK(!ol::enabled(team_corporate, owner_background, ol::TILE_ADVANCE));
    bool all_but_hidden[ol::TILE_COUNT] = {true, true, false, false, true};
    CHECK(ol::enabled(team_corporate, all_but_hidden, ol::TILE_ADVANCE));

    bool owner_only[ol::TILE_COUNT] = {true, false, false, false, false};
    CHECK(!ol::enabled(team_corporate, owner_only, 4));
    CHECK(ol::enabled(1u << 1, owner_only, 2));

    CHECK(ol::hidden(team_corporate, 2));
    CHECK(!ol::hidden(team_corporate, 4));
    CHECK(!ol::hidden(0xffffffffu, 7));

    if (g_fail)
        return 1;
    std::printf("my_team_overview: ok\n");
    return 0;
}
