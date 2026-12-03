#include "core/career/my_team/my_team.hpp"

#include "core/career/my_team/identity_logic.hpp"
#include "core/career/ops/tables.hpp"
#include "core/guards/guard.hpp"
#include "core/runtime/json.hpp"
#include "core/runtime/runtime.hpp"

#include <swofty/game.hpp>
#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <set>
#include <string>

// An adopted team's identity in the My Team setup and its Team HQ (identity_logic.hpp has the rules).
// Colours: when the setup record is made while an adoption is pending, its team, team wear and livery colour triples
// take the team's colours from the game database, so what the wizard's Team identity tile would have set (HQ stripes,
// flags, teamwear) follows the real team.
// Badge: every My Team career's HQ shows the career's render badge (render_badges_flow, RenderBadgeViewModel). A real
// team has no badge record, only a UI logo slice (#overrides.teams.driver_select_team_logos.<team>). While an adopted
// career's badge is set up (Game_RenderBadgeViewModel_SetupBadgeData), the emblem is not handed to the badge texture
// loader; the emblem layer's texture takes the team's logo slice instead, and the emblem style mask is the blank one,
// so no My Team emblem shape is drawn over it. The adopted state is the core's own (adoption(): pending in the wizard,
// else the loaded career's team), so a reload shows it with no addon.

namespace career::my_team {

namespace {

namespace il = identity_logic;
namespace live = career::ops::live;
namespace guards = swofty_core::guards;
namespace mem = swofty::mem;

constexpr const char *MIXIN = "swofty_core.dll (my team badge)";
constexpr const char *SETUP_BADGE = "Game_RenderBadgeViewModel_SetupBadgeData";
constexpr const char *LOAD_TEXTURE = "Game_RenderBadgeViewModel_LoadTexture";
constexpr const char *HOLDER_SET = "Vm_Holder_SetCStr";
constexpr uintptr_t VM_UI = 0x2f0, VM_LAYERS = 0x2d8, LAYER_SIZE = 0x140, LAYER_TEXTURE = 0x80, EMBLEM_LAYER = 1;
constexpr uintptr_t NESTR_CHARS = 9;
constexpr int64_t MAX_ROWS = 8192;
constexpr int DIAG_CALLS = 24;

using SetupBadge = void(void *vm, uint32_t stat);
using LoadTexture = bool(void *vm, void *mods, uintptr_t *path);
using HolderSet = void(uintptr_t holder, const char *text);

SetupBadge *orig_setup_badge = nullptr;
LoadTexture *orig_load_texture = nullptr;
std::atomic<bool> armed{false};
std::atomic<int> diag{0};
thread_local const std::string *badge_team = nullptr;
thread_local bool logo_due = false;
std::mutex logged_lock;
std::set<std::string> logged;

std::string adopted_label(std::string *state = nullptr)
{
    char json[512] = {};
    size_t len = 0;
    if (adoption(json, sizeof json, &len) != SWOFTY_ASSET_OK)
        return {};
    json::Value v;
    if (!json::parse(std::string(json, len), v) || v.type != json::Value::Obj)
        return {};
    if (state)
        *state = v["state"].str();
    return v["team_label"].str();
}

int team_row(const SwoftyDb *db, const std::string &label)
{
    int64_t n = 0;
    if (!live::db_int(db, "entrants.teams._team_instancecount_", n) || n <= 0 || n > MAX_ROWS)
        return -1;
    for (int64_t i = 0; i < n; i++) {
        std::string name;
        if (live::db_text(db, "entrants.teams.team_" + std::to_string(i) + "._metadata_", name) && name == label)
            return int(i);
    }
    return -1;
}

bool team_colours(const std::string &label, il::Colours &out)
{
    const SwoftyDb *db = runtime::db_table();
    if (!db || !db->available || !db->available())
        return false;
    int r = team_row(db, label);
    if (r < 0)
        return false;
    std::string row = "entrants.teams.team_" + std::to_string(r) + ".";
    static const char *const team[3] = {"primary_colour", "secondary_colour", "tertiary_colour"};
    static const char *const wear[3] = {"team_wear_primary_colour", "team_wear_secondary_colour", "team_wear_tertiary_colour"};
    out.wear_valid = true;
    for (int i = 0; i < 3; i++) {
        if (!live::db_int(db, row + team[i], out.team[i]))
            return false;
        out.wear_valid = live::db_int(db, row + wear[i], out.wear[i]) && out.wear_valid;
    }
    return true;
}

std::string nestr(uintptr_t s)
{
    std::string out;
    if (s)
        mem::c_string(s + NESTR_CHARS, out, 128);
    return out;
}

swofty::game::NeStr *make_nestr(const char *text)
{
    swofty::game::NeStr *s = nullptr;
    swofty::game::Ne_Make_StrFromCStr(&s, text, 0, 0);
    return s;
}

void setup_badge(void *vm, uint32_t stat)
{
    std::string state, label = armed.load() ? adopted_label(&state) : std::string();
    if (label.empty())
        return orig_setup_badge(vm, stat);
    badge_team = &label;
    logo_due = false;
    orig_setup_badge(vm, stat);
    badge_team = nullptr;
    bool due = logo_due;
    logo_due = false;
    auto v = reinterpret_cast<uintptr_t>(vm);
    uintptr_t ui = 0, layers = 0;
    static auto *set = reinterpret_cast<HolderSet *>(swofty::api->resolve(HOLDER_SET));
    bool drawn = due && set && mem::read(v + VM_UI, ui) && ui && mem::read(v + VM_LAYERS, layers) &&
                 mem::readable(layers + EMBLEM_LAYER * LAYER_SIZE + LAYER_TEXTURE, 8);
    std::string logo = il::logo(label);
    if (drawn)
        set(layers + EMBLEM_LAYER * LAYER_SIZE + LAYER_TEXTURE, logo.c_str());
    char key[96];
    snprintf(key, sizeof key, "%08x %s %d", stat, label.c_str(), drawn ? 1 : 0);
    std::lock_guard<std::mutex> g(logged_lock);
    if (logged.insert(key).second)
        swofty::log("[myteam] badge %08x of the adopted %s (%s): %s", stat, label.c_str(), state.c_str(),
                    drawn ? ("emblem layer given " + logo +
                             ", which a render badge does not draw, so no emblem shows; emblem style blank")
                                .c_str()
                    : !due ? "the badge asked for no emblem; left as the game drew it"
                           : "the emblem layer was not reachable; the emblem is left out");
}

bool load_texture(void *vm, void *mods, uintptr_t *path)
{
    uintptr_t atlas = 0, slice = 0;
    if (path) {
        mem::read(reinterpret_cast<uintptr_t>(path), atlas);
        mem::read(reinterpret_cast<uintptr_t>(path) + 8, slice);
    }
    std::string a = nestr(atlas);
    il::Swap swap = il::swap(a, badge_team != nullptr);
    if (swap == il::Swap::logo) {
        logo_due = true;
        if (diag.fetch_add(1) < DIAG_CALLS)
            swofty::log("[myteam] badge: emblem request %s / %s not loaded; the My Team emblem is left off", a.c_str(),
                        nestr(slice).c_str());
        return false;
    }
    if (swap == il::Swap::blank_style) {
        static swofty::game::NeStr *blank = make_nestr(std::string(il::BLANK_STYLE).c_str());
        if (blank) {
            std::string was = nestr(slice);
            path[1] = reinterpret_cast<uintptr_t>(blank);
            bool r = orig_load_texture(vm, mods, path);
            path[1] = slice;
            if (diag.fetch_add(1) < DIAG_CALLS)
                swofty::log("[myteam] badge: emblem style %s / %s asked as %s: %d", a.c_str(), was.c_str(),
                            std::string(il::BLANK_STYLE).c_str(), r ? 1 : 0);
            return r;
        }
    }
    bool r = orig_load_texture(vm, mods, path);
    if (badge_team && diag.fetch_add(1) < DIAG_CALLS)
        swofty::log("[myteam] badge: texture %s / %s type %d: %d", a.c_str(), nestr(slice).c_str(),
                    path ? int(path[2] & 0xffffffff) : -1, r ? 1 : 0);
    return r;
}

class BadgeGuard final : public guards::Guard {
public:
    BadgeGuard() : Guard(guards::CoreSetId::my_team_badge) {}

private:
    void build(std::vector<runtime::CoreMixins> &out) override
    {
        const char *on = std::getenv("SWOFTY_MYTEAM_BADGE");
        if (!on || std::strcmp(on, "1") != 0) {
            swofty::log("[myteam] badge: an adopted career keeps the stock My Team badge (SWOFTY_MYTEAM_BADGE=1 tries the "
                        "team's badge)");
            return;
        }
        if (!runtime::enabled("career", nullptr))
            return;
        if (!swofty::api->resolve(SETUP_BADGE) || !swofty::api->resolve(LOAD_TEXTURE) || !swofty::api->resolve(HOLDER_SET)) {
            swofty::log("[myteam] badge off: needs %s, %s and %s, which this build does not all resolve", SETUP_BADGE,
                        LOAD_TEXTURE, HOLDER_SET);
            return;
        }
        out.push_back({MIXIN,
                       {{SETUP_BADGE, SWOFTY_MIXIN_WRAP, 100, (void *)&setup_badge, (void **)&orig_setup_badge},
                        {LOAD_TEXTURE, SWOFTY_MIXIN_WRAP, 100, (void *)&load_texture, (void **)&orig_load_texture}}});
    }

    void settle() override
    {
        if (!offered_set(MIXIN))
            return;
        armed = runtime::core_mixins_active(MIXIN);
        swofty::log("[myteam] badge %s",
                    guards::install_state(armed, "armed: an adopted team's HQ badge leaves the My Team emblem off"));
    }
};

BadgeGuard guard;

}

void seed_identity(uintptr_t rec)
{
    std::string state, label = adopted_label(&state);
    if (label.empty() || state != "pending")
        return;
    il::Colours c;
    if (!team_colours(label, c)) {
        swofty::log("[myteam] identity: no colours for %s in the game database; the setup keeps the My Team colours",
                    label.c_str());
        return;
    }
    if (!mem::readable(rec, il::REC_COLOURS_END))
        return;
    uint8_t block[il::REC_COLOURS_END];
    std::memcpy(block, reinterpret_cast<const void *>(rec), sizeof block);
    il::seed(block, c);
    std::memcpy(reinterpret_cast<void *>(rec + il::REC_TEAM_COLOURS), block + il::REC_TEAM_COLOURS,
                il::REC_COLOURS_END - il::REC_TEAM_COLOURS);
    swofty::log("[myteam] identity: setup colours from %s: team %08x %08x %08x, team wear %08x %08x %08x%s", label.c_str(),
                il::rgba(c.team[0]), il::rgba(c.team[1]), il::rgba(c.team[2]), il::rgba(c.wear[0]), il::rgba(c.wear[1]),
                il::rgba(c.wear[2]), c.wear_valid ? "" : " (no team wear colours; the team's)");
}

}
