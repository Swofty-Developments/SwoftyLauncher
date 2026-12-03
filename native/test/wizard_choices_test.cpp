// Host-native unit test for the wizard choices' rules (native/src/core/career/wizard_choice_logic.hpp): the tile id
// hash the team icons step raises, the step a choice leads to, which wizard shows a choice and when a My Team wizard
// goes through the team icons step the game would skip (only when it leaves the settings steps).
// Built and run by native/test/run_tests.sh wizard_choices.

#include "core/career/wizard_choice_logic.hpp"

#include <cstdio>
#include <vector>

namespace cl = career::wizard::choice_logic;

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
    CHECK(cl::djb2("team_icon_none") == 0x972709e3u);
    CHECK(cl::djb2("team_icon_konnersport") == 0x23636c38u);
    CHECK(cl::djb2("team_icon_zenith") == 0x185a2185u);

    cl::Choice existing{"f1_career_2025", "existing_team", cl::STEP_TEAM_ICONS, 0x20, 0, cl::OPT_MY_TEAM};
    cl::Choice other{"f1_career_2026", "existing_team", cl::STEP_TEAM_ICONS, 0x20, 0, cl::OPT_MY_TEAM};
    std::vector<cl::Choice> choices{existing, other};

    std::vector<uint8_t> my_team{0, cl::OPT_MY_TEAM, 0x05}, driver{0, 0x02, 0x05}, two_player{0, cl::OPT_TWO_PLAYER};
    CHECK(cl::shows(existing, my_team));
    CHECK(!cl::shows(existing, driver));
    cl::Choice everyone = existing;
    everyone.needs_option = 0;
    CHECK(cl::shows(everyone, driver));

    CHECK(cl::next_step(existing, my_team) == cl::STEP_CLASSIC_DRIVERS);
    CHECK(cl::next_step(existing, driver) == cl::STEP_CONFIRM);
    CHECK(cl::next_step(existing, two_player) == cl::STEP_CLASSIC_DRIVERS);
    cl::Choice to_confirm = existing;
    to_confirm.next_step = cl::STEP_CONFIRM;
    CHECK(cl::next_step(to_confirm, my_team) == cl::STEP_CONFIRM);

    uint32_t hash = cl::djb2("existing_team");
    CHECK(cl::by_hash(choices, "f1_career_2025", cl::STEP_TEAM_ICONS, hash, my_team) == &choices[0]);
    CHECK(cl::by_hash(choices, "f1_career_2026", cl::STEP_TEAM_ICONS, hash, my_team) == &choices[1]);
    CHECK(!cl::by_hash(choices, "f1_career_2025", cl::STEP_TEAM_ICONS, hash, driver));
    CHECK(!cl::by_hash(choices, "f1_career_2025", cl::STEP_TEAM_ICONS, cl::djb2("team_icon_none"), my_team));
    CHECK(!cl::by_hash(choices, "f1_career_2025", 6, hash, my_team));
    CHECK(cl::by_option(choices, "f1_career_2025", 0x20) == &choices[0]);
    CHECK(!cl::by_option(choices, "f1_career_2025", 0x21));

    CHECK(cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CLASSIC_DRIVERS, {1, 4, 5}, my_team));
    CHECK(cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CONFIRM, {1, 4, 5}, my_team));
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_TEAM_ICONS, {1, 4, 5}, my_team));
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CLASSIC_DRIVERS, {1, 4, 5, 16}, my_team));
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CONFIRM, {1, 4, 5}, driver));
    CHECK(!cl::force_team_icons(choices, "f1_career_unknown", cl::STEP_CONFIRM, {1, 4, 5}, my_team));
    CHECK(!cl::force_team_icons({}, "f1_career_2025", cl::STEP_CONFIRM, {1, 4, 5}, my_team));
    CHECK(cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CONFIRM, {1, 4, 5, 7}, my_team));
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CONFIRM, {1, 15}, my_team));
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CONFIRM, {}, my_team));
    std::vector<uint8_t> created{0, cl::OPT_MY_TEAM, 0x05, cl::OPT_CREATE_TEAM};
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CLASSIC_DRIVERS, {1, 4, 5}, created));
    std::vector<uint8_t> chose{0, cl::OPT_MY_TEAM, 0x05, 0x20};
    CHECK(!cl::force_team_icons(choices, "f1_career_2025", cl::STEP_CLASSIC_DRIVERS, {1, 4, 5}, chose));

    if (g_fail) {
        std::printf("wizard_choices: %d failure(s)\n", g_fail);
        return 1;
    }
    std::printf("wizard_choices: ok\n");
    return 0;
}
