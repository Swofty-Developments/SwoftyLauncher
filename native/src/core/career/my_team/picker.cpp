#include "core/career/my_team/my_team.hpp"

#include "core/career/ops/tables.hpp"
#include "core/career/wizard_state.hpp"
#include "core/hooks/core_events.hpp"
#include "core/runtime/runtime.hpp"

#include <swofty/game.hpp>
#include <swofty/mem.hpp>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

// The My Team team picker (pick_team): the Driver Career team select and teammate screens, opened from the My Team
// wizard's team icons step while one of its wizard choices is pressed (career_wizard.cpp, wizard_choices.cpp).
// - Open: the routes patch (packages/core .../ui/patch/team_picker.rs) gives career_wizard_team_icons_select a link
//   driver_career_team_select; pick_team fires it from the team icons view model, so the choice's own route is not
//   opened. The team select lists the career world's teams (Game_TeamSelect_RebuildTeamList).
// - Pick: on team_selected the team select's handler (Game_DriverCareerTeamSelect_OnMessage) writes the team key to
//   g_Game_DriverCareerUi_State +0x14 and routes open_team_mate_select (teammate screen) or open_confirm_selections.
//   The teammate screen (Game_DriverCareer_TeamMateSelectSpawn) writes the picked driver's keys to +0x0c (teammate),
//   +0x10 and +0x14 (its team) before it routes open_confirm_selections. Keys are (stat << 16) | series; the picker
//   sets +0x0c to the game's empty key when it opens, so a career that skips the teammate screen reports none.
//   While the picker runs, open_confirm_selections (from the team select or the teammate screen) runs as the route
//   of the wizard's last step (career_wizard_classic_drivers or career_wizard_confirm), a link the routes patch adds
//   to both groups; my_team.team_picked fires with the picked keys first.
// - Back: the team select's added back_N link returns to the team icons step, which takes the choice's option off
//   (wizard_choices.cpp team_icons_build) and ends the picker.

namespace career::my_team {

namespace {

namespace wz = career::wizard;

constexpr const char *TEAM_SELECT = "driver_career_team_select";
constexpr const char *CONFIRM_SELECTIONS = "open_confirm_selections";
constexpr const char *FALLBACK_NEXT = "career_wizard_confirm";
constexpr uintptr_t STATE_TEAMMATE = 0x0c, STATE_TEAM = 0x14, STATE_SIZE = 0x1d;
constexpr uint32_t NO_STAT = 0x3fff, NO_KEY = NO_STAT << 16;

std::atomic<bool> armed{false};
std::atomic<uintptr_t> armed_wizard{0};
std::atomic<uint32_t> armed_option{0};

uintptr_t state_block()
{
    static uintptr_t at = swofty::api->resolve("g_Game_DriverCareerUi_State");
    return at;
}

std::string hex_block(const uint8_t *b, size_t n)
{
    std::string out;
    char t[4];
    for (size_t i = 0; i < n; i++) {
        snprintf(t, sizeof t, "%02x", b[i]);
        out += t;
        if (i % 4 == 3 && i + 1 < n)
            out += ' ';
    }
    return out;
}

bool text_ok(SwoftyText r)
{
    if (!r.data || !r.size)
        return true;
    size_t i = 0;
    while (i < r.size && (r.data[i] == ' ' || r.data[i] == '\n' || r.data[i] == '\t' || r.data[i] == '\r'))
        i++;
    return i == r.size || r.data[i] == '{';
}

}

int pick_team(SwoftyText request)
{
    if (!text_ok(request))
        return SWOFTY_ASSET_INVALID;
    void *wizard = wz::running_wizard(), *vm = wz::team_icons_vm();
    if (!wz::in_choice_press() || !wizard || !vm)
        return SWOFTY_ASSET_LATE;
    auto options = wz::bytes(wizard, wz::OPTIONS);
    if (options.empty() || options.back() < wz::choice_logic::FIRST_CHOICE_OPTION)
        return SWOFTY_ASSET_LATE;
    if (!state_block()) {
        swofty::log("[my-team] picker: g_Game_DriverCareerUi_State does not resolve on this build; pick_team is off");
        return SWOFTY_ASSET_UNAVAILABLE;
    }
    if (swofty::mem::readable(state_block() + STATE_TEAMMATE, sizeof(uint32_t)))
        *reinterpret_cast<volatile uint32_t *>(state_block() + STATE_TEAMMATE) = NO_KEY;
    armed_wizard = reinterpret_cast<uintptr_t>(wizard);
    armed_option = options.back();
    armed = true;
    if (!wz::fire_route(vm, TEAM_SELECT)) {
        armed = false;
        swofty::log("[my-team] picker: route %s did not fire from the team icons step", TEAM_SELECT);
        return SWOFTY_ASSET_UNAVAILABLE;
    }
    swofty::log("[my-team] picker: opens %s for wizard option 0x%x (%s)", TEAM_SELECT, unsigned(options.back()),
                wz::wizard_group(wizard).c_str());
    return SWOFTY_ASSET_OK;
}

bool picker_route(const std::string &route, void *name)
{
    if (!armed.load() || route != CONFIRM_SELECTIONS || !name)
        return false;
    void *wizard = reinterpret_cast<void *>(armed_wizard.load());
    if (wz::running_wizard() != wizard || !wz::choice_logic::has(wz::bytes(wizard, wz::OPTIONS), armed_option.load())) {
        armed = false;
        swofty::log("[my-team] picker: %s runs for another wizard; the picker ends", route.c_str());
        return false;
    }
    armed = false;
    uint8_t block[STATE_SIZE] = {};
    for (size_t i = 0; i < STATE_SIZE; i++)
        swofty::mem::read(state_block() + i, block[i]);
    uint32_t key = 0, mate = 0;
    memcpy(&key, block + STATE_TEAM, sizeof key);
    memcpy(&mate, block + STATE_TEAMMATE, sizeof mate);
    uint32_t team = (key >> 16) & NO_STAT, teammate = (mate >> 16) & NO_STAT;
    std::string label = team < NO_STAT ? career::ops::live::team_label(team) : std::string();
    std::string tname = team < NO_STAT ? career::ops::live::team_name(team) : std::string();
    std::string to = wz::last_step_route(wizard);
    if (to.empty())
        to = FALLBACK_NEXT;
    swofty::log("[my-team] picker: picked team %u (%s, %s), teammate %u; driver career ui state %s; %s runs as %s", team,
                label.c_str(), tname.c_str(), teammate, hex_block(block, STATE_SIZE).c_str(), route.c_str(), to.c_str());
    swofty_core::hooks::events::my_team_team_picked(team, teammate, label.c_str(), tname.c_str());
    swofty::game::Ne_Make_StrFromCStr(static_cast<swofty::game::NeStr **>(name), to.c_str(), 0, 0);
    return true;
}

void picker_back()
{
    if (armed.exchange(false))
        swofty::log("[my-team] picker: Back to the team icons step; the picker ends");
}

int hide_setup_tile(const char *, int) { return SWOFTY_ASSET_UNAVAILABLE; }

}
