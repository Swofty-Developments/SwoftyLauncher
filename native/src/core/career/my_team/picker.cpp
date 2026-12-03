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
// - Overview (hide_setup_tile): Game_CustomisationMyTeamOverviewVM_Init builds one tile per call of
//   Career_Build_MyTeamSetupSummaryPage(page, id, index, enabled), index 0 owner, 1 background, 2 team identity,
//   3 corporate, 4 race gear, 5 advance; a press reads the index the tile stores, so a tile left out moves no other.
//   A tile is enabled when every tile before it is done: setup record +0x3c owner, the background answers at
//   +0x240 (count +0x260, none -1), +0x3d team, +0x3e corporate (and the budget check page +0x2ec), +0x3f race gear;
//   page +0x2e8 set (the Team HQ edit) enables all. With tiles hidden the enabled flag skips the hidden ones.
// - Seeding: Career_MyTeamSetupRecord_InitDefault (the wizard confirm's continue, before the overview) inits the
//   setup record g_Game_MyTeamSetupData; after it, with a team picked in this wizard run, the picked teammate's key
//   goes to +0xe0 and each hidden tile's done flag is set, so the overview opens on the tiles that are left.

namespace career::my_team {

namespace {

namespace wz = career::wizard;

constexpr const char *TEAM_SELECT = "driver_career_team_select";
constexpr const char *CONFIRM_SELECTIONS = "open_confirm_selections";
constexpr const char *FALLBACK_NEXT = "career_wizard_confirm";
constexpr uintptr_t STATE_TEAMMATE = 0x0c, STATE_TEAM = 0x14, STATE_SIZE = 0x1d;
constexpr uint32_t NO_STAT = 0x3fff, NO_KEY = NO_STAT << 16;

constexpr const char *TILES[] = {"owner", "background", "team", "corporate", "race_gear"};
constexpr int TILE_COUNT = 5, TILE_ADVANCE = 5;
constexpr uintptr_t PAGE_EDIT = 0x2e8, PAGE_BUDGET = 0x2ec, REC_DONE = 0x3c, REC_TEAMMATE = 0xe0, REC_ANSWERS = 0x240,
                    REC_ANSWER_COUNT = 0x260;
constexpr uint32_t MAX_ANSWERS = 16;

std::atomic<bool> armed{false};
std::atomic<uint32_t> hidden{0};
std::atomic<uint32_t> seed_teammate{0};
std::atomic<bool> seed{false};
std::atomic<uintptr_t> setup_record{0};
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

int tile_index(const char *name)
{
    for (int i = 0; name && i < TILE_COUNT; i++)
        if (!strcmp(name, TILES[i]))
            return i;
    return -1;
}

template <class T> T at(uintptr_t base, uintptr_t off)
{
    T v{};
    swofty::mem::read(base + off, v);
    return v;
}

bool tile_done(uintptr_t rec, uintptr_t page, int i)
{
    if (i == 1) {
        uint64_t n = at<uint64_t>(rec, REC_ANSWER_COUNT);
        for (uint64_t k = 0; k < n && k < MAX_ANSWERS; k++)
            if (at<int64_t>(rec, REC_ANSWERS + 8 * k) == -1)
                return false;
        return true;
    }
    uint8_t flag = at<uint8_t>(rec, REC_DONE + (i == 0 ? 0 : i - 1));
    return i == 3 ? flag && at<uint8_t>(page, PAGE_BUDGET) : flag != 0;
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

OverviewTile *orig_overview_tile = nullptr;
SetupInit *orig_setup_init = nullptr;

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
    seed = false;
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
    seed_teammate = mate;
    seed = true;
    swofty_core::hooks::events::my_team_team_picked(team, teammate, label.c_str(), tname.c_str());
    swofty::game::Ne_Make_StrFromCStr(static_cast<swofty::game::NeStr **>(name), to.c_str(), 0, 0);
    return true;
}

void picker_back()
{
    if (armed.exchange(false))
        swofty::log("[my-team] picker: Back to the team icons step; the picker ends");
}

void overview_reset()
{
    uint32_t was = hidden.exchange(0);
    if (seed.exchange(false) || was)
        swofty::log("[my-team] overview: the team icons step builds; hidden tiles and the picked team's seed are cleared");
}

void setup_init(void *record)
{
    orig_setup_init(record);
    auto rec = reinterpret_cast<uintptr_t>(record);
    if (!rec || !swofty::mem::in_image(rec))
        return;
    setup_record = rec;
    if (!seed.load())
        return;
    uint32_t mate = seed_teammate.load(), mask = hidden.load();
    if ((mate >> 16 & NO_STAT) != NO_STAT && swofty::mem::readable(rec + REC_TEAMMATE, sizeof mate))
        *reinterpret_cast<volatile uint32_t *>(rec + REC_TEAMMATE) = mate;
    std::string done;
    for (int i : {0, 2, 3, 4})
        if (mask >> i & 1) {
            *reinterpret_cast<volatile uint8_t *>(rec + REC_DONE + (i == 0 ? 0 : i - 1)) = 1;
            done += std::string(done.empty() ? "" : ", ") + TILES[i];
        }
    uint8_t head[0x100];
    for (size_t i = 0; i < sizeof head; i++)
        swofty::mem::read(rec + i, head[i]);
    swofty::log("[my-team] overview: setup record seeded: teammate key %08x at +0xe0, done %s; record +0x00..+0xff %s", mate,
                done.empty() ? "none" : done.c_str(), hex_block(head, sizeof head).c_str());
}

void overview_tile(void *page, const void *id, uint8_t index, uint8_t enabled)
{
    uint32_t mask = hidden.load();
    auto pg = reinterpret_cast<uintptr_t>(page);
    uintptr_t rec = setup_record.load();
    if (!mask || !pg || at<uint8_t>(pg, PAGE_EDIT)) {
        orig_overview_tile(page, id, index, enabled);
        return;
    }
    if (index < TILE_COUNT && (mask >> index & 1)) {
        swofty::log("[my-team] overview: tile %s left out", TILES[index]);
        return;
    }
    if (rec && index <= TILE_ADVANCE) {
        bool on = true;
        for (int i = 0; i < index && i < TILE_COUNT; i++)
            if (!(mask >> i & 1))
                on = on && tile_done(rec, pg, i);
        if (uint8_t(on) != enabled)
            swofty::log("[my-team] overview: tile %u %s (the hidden tiles count as done)", unsigned(index),
                        on ? "enabled" : "disabled");
        enabled = on;
    }
    orig_overview_tile(page, id, index, enabled);
}

int hide_setup_tile(const char *tile, int on)
{
    int i = tile_index(tile);
    if (i < 0)
        return SWOFTY_ASSET_INVALID;
    if (!wz::choices_live())
        return SWOFTY_ASSET_UNAVAILABLE;
    uint32_t bit = 1u << i;
    uint32_t was = on ? hidden.fetch_or(bit) : hidden.fetch_and(~bit);
    if (bool(was & bit) != bool(on))
        swofty::log("[my-team] overview: tile %s %s", tile, on ? "hidden" : "shown");
    return SWOFTY_ASSET_OK;
}

}
