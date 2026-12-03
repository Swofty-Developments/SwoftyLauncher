// Host-native unit test for the My Team overview's tile rules (native/src/core/career/my_team/overview_logic.hpp):
// tile names, the done flag offsets the overview reads (setup record +0x3c owner, +0x3d team, +0x3e corporate, +0x3f
// race gear), that a hidden tile counts as done for the tiles after it, and the team picker's naming rule
// (picker_logic.hpp: the live label and display text, else the season grid's entry, never a "?(7)" placeholder).
// Built and run by native/test/run_tests.sh my_team_overview.

#include "core/career/my_team/overview_logic.hpp"
#include "core/career/my_team/identity_logic.hpp"
#include <cstring>
#include "core/career/my_team/picker_logic.hpp"

#include <cstdio>

namespace ol = career::my_team::overview_logic;
namespace pl = career::my_team::picker_logic;
namespace il = career::my_team::identity_logic;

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

    {
        const char *grid = "[{\"team\":7,\"label\":\"haas\",\"name\":\"MoneyGram Haas F1 Team\",\"drivers\":[]},"
                           "{\"team\":2,\"label\":\"ferrari\",\"name\":\"Scuderia Ferrari HP\",\"drivers\":[]}]";
        pl::Named g7 = pl::grid_entry(grid, 7), g9 = pl::grid_entry(grid, 9);
        CHECK(g7.label == "haas" && g7.name == "MoneyGram Haas F1 Team");
        CHECK(g9.label.empty() && g9.name.empty());
        CHECK(pl::grid_entry("not json", 7).label.empty());
        pl::Named live{"haas", "MoneyGram Haas F1 Team"};
        CHECK(pl::picked(live, {}).name == "MoneyGram Haas F1 Team");
        CHECK(pl::picked({"", "?(7)"}, g7).label == "haas");
        CHECK(pl::picked({"", "?(7)"}, g7).name == "MoneyGram Haas F1 Team");
        CHECK(pl::picked({"haas", "haas"}, g7).name == "MoneyGram Haas F1 Team");
        CHECK(pl::picked({"haas", "haas"}, {}).name == "haas");
        CHECK(pl::picked({"", "?(7)"}, {}).name.empty());
        CHECK(pl::picked({"?", ""}, {"", "?(7)"}).label.empty());
    }

    {
        CHECK(il::rgba(-1095852) == 0xff5447efu);
        CHECK(il::rgba(-11151621) == 0xfffbd655u);
        CHECK(il::rgba(-16711153) == 0xff0f0201u);
        uint8_t rec[il::REC_COLOURS_END] = {};
        il::Colours c;
        c.team[0] = -1095852;
        c.team[1] = -11151621;
        c.team[2] = -16711153;
        il::seed(rec, c);
        const uint8_t team[12] = {0xef, 0x47, 0x54, 0xff, 0x55, 0xd6, 0xfb, 0xff, 0x01, 0x02, 0x0f, 0xff};
        CHECK(std::memcmp(rec + il::REC_TEAM_COLOURS, team, sizeof team) == 0);
        CHECK(std::memcmp(rec + il::REC_WEAR_COLOURS, team, sizeof team) == 0);
        CHECK(std::memcmp(rec + il::REC_LIVERY_COLOURS, team, sizeof team) == 0);
        CHECK(rec[0] == 0 && rec[0x13] == 0);
        c.wear_valid = true;
        c.wear[0] = int32_t(0xff112233u);
        il::seed(rec, c);
        CHECK(rec[il::REC_WEAR_COLOURS] == 0x11 && rec[il::REC_WEAR_COLOURS + 2] == 0x33 &&
              rec[il::REC_WEAR_COLOURS + 3] == 0xff);
        CHECK(rec[il::REC_TEAM_COLOURS] == 0xef);
        CHECK(il::logo("ferrari") == "#overrides.teams.driver_select_team_logos.ferrari");
        CHECK(il::swap("customisation.cstm_badge_large.emblem", true) == il::Swap::logo);
        CHECK(il::swap("customisation.cstm_badge_large.emblem", false) == il::Swap::none);
        CHECK(il::swap("customisation.cstm_badge_large.emblem_style", true) == il::Swap::blank_style);
        CHECK(il::swap("customisation.cstm_badge_large.bg", true) == il::Swap::none);
    }

    if (g_fail)
        return 1;
    std::printf("my_team_overview: ok\n");
    return 0;
}
