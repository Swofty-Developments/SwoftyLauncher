// Host-native unit test for the team select groups (native/src/core/frontend/team_groups_logic.hpp): which groups a
// list shows, the tiles and the handle list the screen gets, which member a tile stands for, stepping through a
// tile's members and the picker's place line and pips. Built and run by native/test/run_tests.sh team_groups.

#include "core/frontend/team_groups_logic.hpp"

#include <cstdio>
#include <map>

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

namespace tg = frontend::team_groups;

static tg::Group group(const char *id, int order, std::vector<std::string> lists, std::vector<std::string> labels)
{
    tg::Group g;
    g.id = id;
    g.order = order;
    g.lists = std::move(lists);
    for (auto &l : labels)
        g.members.push_back({std::string("swofty.gt3/") + l, l, {}, {}, {}, {}});
    return g;
}

struct FakeMem {
    std::map<uint64_t, uint64_t> words;
    std::map<uint64_t, std::string> texts;

    bool u64(uint64_t a, uint64_t &out)
    {
        auto it = words.find(a);
        if (it == words.end())
            return false;
        out = it->second;
        return true;
    }

    bool u32(uint64_t a, uint32_t &out)
    {
        uint64_t v = 0;
        if (!u64(a, v))
            return false;
        out = uint32_t(v);
        return true;
    }

    bool text(uint64_t a, std::string &out)
    {
        auto it = texts.find(a);
        if (it == texts.end())
            return false;
        out = it->second;
        return true;
    }
};

static void test_probe()
{
    tg::Probe p = tg::probe_of("swofty.gt3/mercedes_amg:g3_f2901");
    CHECK(p.group == "swofty.gt3/mercedes_amg" && p.label == "g3_f2901", "the probe names a group and a vehicle label");
    CHECK(tg::probe_of("g3_f2901").label.empty() && tg::probe_of(":g3_f2901").label.empty() &&
              tg::probe_of("swofty.gt3/bmw:").label.empty(),
          "a probe without both halves is off");

    FakeMem m;
    m.words[0x1000 + 0x328] = 0x2000;
    m.words[0x2000 + 0x8] = 0x3000;
    m.words[0x2000 + 0x10] = 0x3000 + 3 * 0x10;
    m.words[0x3000 + 0x8] = 0x4000;
    m.texts[0x4000 + 0x70] = "mercedes_2026";
    m.words[0x3010 + 0x8] = 0;
    m.words[0x3020 + 0x8] = 0x5000;
    m.texts[0x5000 + 0x70] = "g3_f2901";
    size_t count = 0;
    CHECK(tg::vehicle_handle(m, 0x1000, "g3_f2901", count) == 0x20000 && count == 3,
          "a vehicle's handle is kind 0 with its slot in the stock vehicle table");
    CHECK(tg::vehicle_handle(m, 0x1000, "g3_tgr01", count) == runtime::myteam_heal::NO_VEHICLE,
          "a label no slot holds has no handle");
    CHECK(tg::vehicle_handle(m, 0x9000, "g3_f2901", count) == runtime::myteam_heal::NO_VEHICLE && count == 0,
          "nor does an unreadable entrants system");
}

int main()
{
    test_probe();
    CHECK(tg::row_target(3, 14, true) == 10 && tg::row_target(10, 14, false) == 3,
          "switching rows preserves the highlighted manufacturer column");
    CHECK(tg::row_target(6, 12, true) == 6 && tg::row_target(10, 12, true) == 10 && tg::row_target(3, 12, false) == 3,
          "a missing tile or row boundary keeps the selection");
    std::vector<tg::Group> groups = {
        group("swofty.gt3/bmw", 2, {"swy_gt3", "swy_gt3_tt"}, {"g3_bmw01", "g3_bmw02", "g3_bmw03"}),
        group("swofty.gt3/audi", 1, {"swy_gt3", "swy_gt3_tt"}, {"g3_audi01", "g3_audi02"}),
        group("swofty.gt3/lexus", 1, {"swy_gt3_tt"}, {"g3_lexus01"}),
        group("swofty.gt3/toyota", 3, {"swy_gt3"}, {"g3_toyota01"}),
    };

    CHECK(tg::groups_of(groups, "f1_2025").empty(), "a stock list shows no group");
    CHECK(tg::groups_of(groups, "").empty(), "an unread list name shows no group");
    CHECK((tg::groups_of(groups, "swy_gt3_tt") == std::vector<size_t>{1, 2, 0}),
          "the groups naming the list come lowest order first, then by id");
    CHECK((tg::groups_of(groups, "swy_gt3") == std::vector<size_t>{1, 0, 3}), "a group names only its own lists");

    std::vector<uint32_t> ids = {0x10000, 0x20000, 0x30000, 0x40000, 0x50000, 0x60000, 0x70000};
    std::vector<std::string> names = {"g3_bmw02", "g3_audi02", "g3_bmw01", "g3_other", "g3_lexus01", "", "g3_audi01"};
    auto active = tg::groups_of(groups, "swy_gt3_tt");
    tg::Plan p = tg::plan(ids, names, groups, active, {});

    CHECK(p.grouped == 3, "every group with a member in the list gets a tile");
    CHECK(p.tiles.size() == 5, "then one tile per team no group names, an unread name among them");
    CHECK((p.ids == std::vector<uint32_t>{0x70000, 0x50000, 0x30000, 0x40000, 0x60000}),
          "each group's tile stands for its first member in the list, ungrouped teams keep their list order");
    CHECK(p.ids.size() <= ids.size(), "the handle list never grows");
    CHECK(p.tiles[0].group == 1 && (p.tiles[0].members == std::vector<size_t>{0, 1}),
          "a tile keeps its members in the group's order, whatever their list order");
    CHECK((p.tiles[2].handles == std::vector<uint32_t>{0x30000, 0x10000}) && (p.tiles[2].members == std::vector<size_t>{0, 1}),
          "a member missing from the list is left out of the tile");
    CHECK(p.tiles[3].group < 0 && p.tiles[3].handles.size() == 1, "an ungrouped tile holds its own team");

    tg::Plan none = tg::plan(ids, {"x", "y", "z", "w", "v", "u", "t"}, groups, active, {});
    CHECK(none.grouped == 0 && none.ids == ids, "a list with no member team keeps every handle in its order");

    tg::Plan shared = tg::plan({1, 2}, {"g3_bmw01", "g3_bmw02"},
                               {group("a", 0, {"l"}, {"g3_bmw01"}), group("b", 1, {"l"}, {"g3_bmw01", "g3_bmw02"})}, {0, 1}, {});
    CHECK(shared.tiles.size() == 2 && shared.tiles[0].handles.size() == 1 && shared.tiles[1].handles.size() == 1,
          "a team two groups name stays in the first");

    tg::Plan standing = tg::plan(ids, names, groups, active, {{"swofty.gt3/bmw", "g3_bmw02"}});
    CHECK(standing.tiles[2].current == 1 && standing.ids[2] == 0x10000,
          "a group's tile stands for the member last browsed when the tiles are built again");
    tg::Plan stale = tg::plan(ids, names, groups, active, {{"swofty.gt3/bmw", "g3_bmw09"}});
    CHECK(stale.tiles[2].current == 0, "a browsed member no longer in the list falls back to the first");

    auto composed_groups = groups;
    composed_groups[0].members[2].piece = "swy_gt3_g3_bmw03";
    composed_groups[0].members[2].vehicle = "g3_bmw03";
    auto composed = tg::plan(ids, names, composed_groups, active, {}, true);
    CHECK((composed.tiles[2].handles == std::vector<uint32_t>{0x30000, 0x10000, tg::OUTSIDE_HANDLE}),
          "a composed grid exposes a piece outside its field in the group's order");
    CHECK(composed.ids == p.ids, "adding outside choices does not write absent handles into the game's tile list");
    auto outside_standing = tg::plan(ids, names, composed_groups, active, {{"swofty.gt3/bmw", "g3_bmw03"}}, true);
    CHECK(outside_standing.tiles[2].current == 2 && outside_standing.ids[2] == p.ids[2],
          "restoring an outside choice keeps its in-list anchor");
    auto non_composed = tg::plan(ids, names, composed_groups, active, {}, false);
    CHECK(non_composed.tiles[2].handles == p.tiles[2].handles, "ordinary groups keep their in-list behavior");

    tg::Tile t = p.tiles[2];
    CHECK(tg::place_text(t) == "1 / 2", "the picker line gives the member's place");
    CHECK(tg::pip_state(t, 0) == tg::Pip::selected && tg::pip_state(t, 1) == tg::Pip::inactive &&
              tg::pip_state(t, 2) == tg::Pip::hidden,
          "the current member's pip is selected, the next is dim, and unused pips are hidden");
    CHECK(tg::step(t) && t.current == 1 && tg::place_text(t) == "2 / 2", "the special liveries button steps to the next member");
    CHECK(tg::pip_state(t, 1) == tg::Pip::selected && tg::pip_state(t, 0) == tg::Pip::inactive, "and the lit pip follows");
    CHECK(tg::step(t) && t.current == 0, "past the last member it wraps to the first");
    tg::Tile one = p.tiles[1];
    CHECK(!tg::step(one), "a one-member tile does not step, so the stock button keeps its livery cycle");
    tg::Tile loose = p.tiles[3];
    CHECK(!tg::step(loose), "nor does an ungrouped tile");

    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("all team groups checks passed\n");
    return 0;
}
