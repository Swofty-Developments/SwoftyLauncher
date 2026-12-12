#include "core/apply/content/appliers.hpp"
#include "core/boxes/picker/picker.hpp"
#include "core/frontend/node_ref_logic.hpp"
#include "core/frontend/team_groups_logic.hpp"
#include "core/frontend/vm_string.hpp"
#include "core/guards/guard.hpp"
#include "core/guards/skips.hpp"
#include "core/registry/older.hpp"
#include "core/registry/store.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <swofty/game.hpp>
#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <new>
#include <string>
#include <vector>

// team.select_group records on the Grand Prix and Time Trial team select (solo_team_select in home_solo.ui, view model
// HomeSoloTeamSelectViewModel): the teams a group names share one tile, and the special liveries button (Menu Extra1,
// command next_pip) steps the tile through them, the turntable showing each.
//
// - Tiles. Vm_HomeSoloTeamSelect_Update builds one tile per u32 team handle of the selected list
//   (Sess_Get_SelectedEntrantIds, call 0x141bf93a7, vector at rsp+0x220: begin +0x228, end +0x230; r13 = the view
//   model) and keeps the handles in tile order at vm+0x868. At site_Ui_SoloTeamSelect_EntrantIdsRead, right after the
//   call, the core rewrites the handles in place to one per group (team_groups_logic.hpp) when a group names the
//   selected list ([[[vm+0x660]+0x88]+0x260]+0xe18, name holder +0x28). A handle's team name is the char* at +0x18 of
//   the team object at +8 of its 16-byte entry in [vm+0x680]+0x2c8+kind*0x10: the entrants.teams row's _metadata_,
//   which for a team.identity record is its key (teams.hpp).
// - Turntable and pick. The special livery model (vm+0x700, count vm+0x840) keeps one node per vehicle of the list,
//   whose first entry (the default livery) holds the vehicle's spawn params at +0x40 (Game_Build_SpecialLiveryList
//   0x14196a7c0). The screen's tick (0x141bfd390, Ui_NoyearCustomMyTeam_FlowState in the KB) resolves the selected
//   tile's team from vm+0x868[tile] (Game_SoloTeamSelect_ResolveSelectedTeamAndEntrant, tile index to vm+0xc18) and,
//   on a selection change, points the model at that team's vehicle (Ui_SpecialLiveryModel_SetCurrentVehicle_Thunk),
//   finds its current entry (Ui_Find_EntryByHandleKey_Stride6980) and spawns it on the turntable
//   (Game_GrandPrixContinueVm_SpawnDriverCareerVehicle with the scene car id u16 vm+0xc10). next_pip on a group's tile
//   writes the next member's handle into vm+0x868[tile] and runs those four calls; select_pressed then resolves the
//   same handle, so the pick is that member's team.
//   A member outside a composed grid keeps an in-list handle on the tile while browsing. Its own vehicle is shown
//   using the stock vehicle table. On an accepted select_pressed, the core composes the grid with the member's
//   one-team piece, then gives the chosen handle to the game's normal selection path.
// - Screen. The view model's root (vm+0x10) gets team_groups (true while a group's list is shown) and team_stock (its
//   opposite) for the grid the UI build adds; each tile node (children of the list node vm+0x948, at +0x40..+0x48)
//   gets group_name and group_pip_<k>, group_pip_<k>_selected and group_pip_<k>_inactive bools for up to 9 members;
//   the picker's entry (the model's current entry: item node at entry+0x8) gets the member's title and "k / n".
//   SWOFTY_TEAM_GROUPS=0 or off turns it off.
// - Probe (SWOFTY_TEAM_GROUPS_PROBE=<group>:<vehicle label>, off by default): next_pip on that group's tile spawns the
//   labelled vehicle instead of stepping, from its vehicle handle (team_groups_logic.hpp vehicle_handle), the way
//   Vm_HomeSoloTeamSelect_Update builds a thumbnail car: Sess_ResolveEntityHandle on the entrants system vm+0x680
//   (0x141bfb3e3), then Game_SceneSpawnParams_CopyConstruct into a 0x6780-byte block (0x141bfb75b) with the default
//   livery entry's arguments (Game_Build_SpecialLiveryList's call at 0x14196ac76: no driver, no customisation set, the
//   entry's +0x5c3d and +0x5c40, no livery override), then the turntable spawn. Each vehicle's block is built once
//   and kept: no destructor of the 0x6780-byte block is known.

namespace frontend::team_groups {

namespace {

namespace mem = swofty::mem;
namespace guards = swofty_core::guards;
namespace reg = swofty_core::registry;
using namespace swofty::game;
using swofty::json::Value;

constexpr const char *MIXIN = "swofty_core.dll (team select groups)";
constexpr const char *REGISTRY = "team.select_group";
constexpr const char *SITE = "site_Ui_SoloTeamSelect_EntrantIdsRead";
constexpr const char *COMMAND = "Game_SoloTeamSelectVm_HandleCommand";
constexpr const char *TICK = "Ui_NoyearCustomMyTeam_FlowState";
constexpr const char *RESOLVE = "Game_SoloTeamSelect_ResolveSelectedTeamAndEntrant";
constexpr const char *SET_VEHICLE = "Ui_SpecialLiveryModel_SetCurrentVehicle_Thunk";
constexpr const char *FIND_ENTRY = "Ui_Find_EntryByHandleKey_Stride6980";
constexpr const char *SPAWN = "Game_GrandPrixContinueVm_SpawnDriverCareerVehicle";
constexpr const char *ENTITY = "Sess_ResolveEntityHandle";
constexpr const char *COPY_PARAMS = "Game_SceneSpawnParams_CopyConstruct";
constexpr const char *PROBE_ENV = "SWOFTY_TEAM_GROUPS_PROBE";

constexpr uint32_t NEXT_PIP = 0x7f0ae32c;
constexpr uint32_t SELECT_PRESSED = 0x02b0357a;
constexpr uint32_t ROW_UP = runtime::era::djb2("gt3_row_up");
constexpr uint32_t ROW_DOWN = runtime::era::djb2("gt3_row_down");
// The 14 slots in team_select.rs end in consecutive letters; djb2 differs only in that final byte.
constexpr uint32_t POINTER_FIRST = runtime::era::djb2("gt3_pointer_a");
constexpr uint32_t POINTER_LAST = runtime::era::djb2("gt3_pointer_n");
constexpr size_t FRAME_IDS_END = 0x230, FRAME_IDS_BEGIN = 0x228;
constexpr size_t VM_ROOT = 0x10, VM_MODE = 0x660, VM_TEAMS = 0x680, VM_MODEL = 0x700, VM_MODEL_COUNT = 0x840;
constexpr size_t VM_TILE_TEAMS = 0x868, VM_TILE_TEAMS_END = 0x870, VM_TILE_LIST = 0x948, VM_SELECTED_TILE = 0xc18;
constexpr size_t VM_SCENE_CAR = 0xc10, VM_LOCKED = 0xc20, VM_CARS = 0xbc0, VM_CARS_END = 0xbc8, CAR_STRIDE = 0x6780;
constexpr size_t VM_SCENE = 0x6a8, VM_CAN_SELECT = 0xc21, SCENE_BUSY_A = 0x130, SCENE_BUSY_B = 0x134;
constexpr size_t MAX_CARS = 256;
constexpr size_t MODE_SETUP = 0x88, SETUP_MODES = 0x260, SELECTED_LIST = 0xe18, LIST_NAME = 0x28, HOLDER_TEXT = 0x10;
constexpr size_t TEAM_TABLES = 0x2c8, TEAM_TABLE = 0x10, TABLE_BEGIN = 0x8, TABLE_END = 0x10, TEAM_ENTRY = 0x10;
constexpr size_t ENTRY_TEAM = 0x8, TEAM_NAME = 0x18;
constexpr size_t ENTRANT_TEAM_HANDLE = 0x58;
constexpr size_t NODE_LIST_BEGIN = 0x40, NODE_LIST_END = 0x48, MAX_TILES = 512, MAX_IDS = 4096;
constexpr size_t ENTRY_ITEM_NODE = 0x8, ENTRY_SPAWN = 0x40;
constexpr size_t PARAMS_P7 = 0x5c3d, PARAMS_P8 = 0x5c40, PARAMS_LIVERY = 0x30, BLOCK_SIZE = CAR_STRIDE + 0x100;
constexpr size_t VEHICLE_LABEL = 0x70;

using Command = uint64_t(void *vm, uint32_t **cmd);
using Tick = void(void *vm);
using Resolve = void **(void *vm, void **out);
using SetVehicle = void(void *model, const void *entrant);
using FindEntry = void *(void *model);
using Spawn = void(void *vm, uint64_t car, const void *spawn);
using ResolveEntity = void *(void *entrants, const uint32_t *handle);
using CopyParams = void *(void *out, const void *vehicle, uint8_t flag, const void *driver, const void *customisation,
                          const void *tail, const void *p7, const void *p8, uint8_t p9, const void *livery);

uintptr_t resolve_at = 0, set_vehicle_at = 0, find_entry_at = 0, spawn_at = 0;
Command *orig_command = nullptr;
Tick *orig_tick = nullptr;

struct State {
    std::vector<Group> groups;
    std::map<std::string, std::string> standing;
    void *vm = nullptr;
    std::string list;
    std::vector<std::string> composition;
    Plan plan;
    bool tiles_dirty = false, ever_grouped = false;
    size_t shown_tile = SIZE_MAX, shown_member = SIZE_MAX;
    void *shown_entry = nullptr;
    size_t published_tile = SIZE_MAX, published_member = SIZE_MAX;
};

std::mutex lock;
State st;
constinit guards::LogFirst<8> plan_lines, miss_lines, step_lines, refused_lines, probe_lines, outside_lines;
constinit guards::LogFirst<4> list_lines;
constinit guards::LogFirst<12> confirm_lines;

struct ProbeState {
    bool read = false;
    Probe probe;
    uintptr_t entity_at = 0, copy_params_at = 0;
    std::map<std::pair<uintptr_t, std::string>, uint8_t *> blocks;
};

ProbeState pr;

struct Mem {
    bool u64(uint64_t a, uint64_t &out) { return mem::read(static_cast<uintptr_t>(a), out); }

    bool u32(uint64_t a, uint32_t &out) { return mem::read(static_cast<uintptr_t>(a), out); }

    bool text(uint64_t a, std::string &out) { return mem::c_string(static_cast<uintptr_t>(a), out, 0x100); }
};

template <class T> T at(const void *base, size_t off)
{
    T v{};
    if (base)
        mem::read(reinterpret_cast<uintptr_t>(base) + off, v);
    return v;
}

Text text_of(const Value &v)
{
    if (v.is_string())
        return {std::string(v.as_string()), false};
    if (v.is_object() && v["literal"].is_string())
        return {std::string(v["literal"].as_string()), true};
    return {};
}

std::string list_name(reg::Store &store, const std::string &package)
{
    auto r = store.get("content.package", package);
    if (r.status != reg::Status::ok || !r.value["entrant_list"].is_string())
        return {};
    return std::string(r.value["entrant_list"].as_string());
}

struct Piece {
    std::string team, list, vehicle;
    size_t seats;
};

std::map<std::string, Piece> read_pieces(reg::Store &store, const std::vector<std::string> &composition)
{
    if (composition.empty())
        return {};
    std::vector<Piece> pieces;
    for (const auto &id : reg::older::in_load_order(store, "content.package")) {
        auto r = store.get("content.package", id);
        if (r.status != reg::Status::ok)
            continue;
        const Value &v = r.value;
        if (!v["piece"].is_bool() || !v["piece"].as_bool() || !v["virtual_list"].is_bool() || !v["virtual_list"].as_bool() ||
            !v["entrant_list"].is_string() || v["teams"].size() != 1)
            continue;
        const Value &team = v["teams"][size_t{0}];
        if (!team["team"].is_string() || !team["vehicle"].is_string() || !team["drivers"].size())
            continue;
        auto vehicle = store.get("vehicle", std::string(team["vehicle"].as_string()));
        if (vehicle.status == reg::Status::ok && vehicle.value["label"].is_string())
            pieces.push_back({std::string(team["team"].as_string()), std::string(v["entrant_list"].as_string()),
                              std::string(vehicle.value["label"].as_string()), team["drivers"].size()});
    }
    // Match the number of seats of the current composition. The same GT3 team has a one-seat Time Trial piece
    // and a two-seat race piece. Mixing them would change the number of entrants and shift the drivers by seat.
    size_t seats = 0;
    for (const auto &list : composition) {
        auto it = std::find_if(pieces.begin(), pieces.end(), [&](const Piece &p) { return p.list == list; });
        if (it == pieces.end() || (seats && it->seats != seats))
            return {};
        seats = it->seats;
    }
    std::map<std::string, Piece> matching;
    for (const auto &piece : pieces)
        if (piece.seats == seats)
            matching.try_emplace(piece.team, piece);
    return matching;
}

std::vector<Group> read_groups(const std::vector<std::string> &composition)
{
    auto &store = runtime::older_store();
    const auto pieces = read_pieces(store, composition);
    std::vector<Group> out;
    for (auto &id : reg::older::in_load_order(store, REGISTRY)) {
        auto r = store.get(REGISTRY, id);
        if (r.status != reg::Status::ok)
            continue;
        const Value &v = r.value;
        Group g;
        g.id = id;
        g.name = text_of(v["name"]);
        g.order = int(v["order"].as_int(0));
        for (size_t i = 0; i < v["lists"].size(); i++)
            if (v["lists"][i].is_string())
                if (std::string l = list_name(store, std::string(v["lists"][i].as_string())); !l.empty())
                    g.lists.push_back(l);
        for (size_t i = 0; i < v["members"].size(); i++) {
            const Value &m = v["members"][i];
            if (!m["team"].is_string())
                continue;
            Member mm;
            mm.team = std::string(m["team"].as_string());
            mm.label = reg::older::key_of(mm.team);
            mm.title = text_of(m["title"]);
            mm.description = text_of(m["description"]);
            if (auto piece = pieces.find(mm.team); piece != pieces.end()) {
                mm.piece = piece->second.list;
                mm.vehicle = piece->second.vehicle;
            }
            g.members.push_back(std::move(mm));
        }
        if (g.members.empty() || g.lists.empty()) {
            if (auto n = refused_lines.note())
                swofty::log("[team select] group %s left out: %s%s", id.c_str(),
                            g.members.empty() ? "it names no member team"
                                              : "none of its lists is a content.package with an entrant list",
                            n.tail ? n.tail : "");
            continue;
        }
        out.push_back(std::move(g));
    }
    return out;
}

bool has_records()
{
    auto &store = runtime::older_store();
    return !reg::older::in_load_order(store, REGISTRY).empty();
}

void *vm_registry() { return g_Vm_Registry.address() ? *g_Vm_Registry : nullptr; }

const uint8_t *selected_entrant_list(const void *vm)
{
    auto *mode = at<const uint8_t *>(vm, VM_MODE);
    auto *holder = at<const uint8_t *>(mode, MODE_SETUP);
    auto *setup = at<const uint8_t *>(holder, SETUP_MODES);
    return at<const uint8_t *>(setup, SELECTED_LIST);
}

std::string selected_list(const void *vm)
{
    auto *name_holder = at<const uint8_t *>(selected_entrant_list(vm), LIST_NAME);
    auto *text = at<const char *>(name_holder, HOLDER_TEXT);
    std::string out;
    if (text && !mem::c_string(reinterpret_cast<uintptr_t>(text), out, 64))
        out.clear();
    return out;
}

std::string team_name(const void *vm, uint32_t handle)
{
    uint8_t kind = uint8_t(handle & 0xff);
    uint16_t index = uint16_t(handle >> 16);
    if (kind >= 3)
        return {};
    auto *teams = at<const uint8_t *>(vm, VM_TEAMS);
    auto *table = at<const uint8_t *>(teams, TEAM_TABLES + kind * TEAM_TABLE);
    auto *begin = at<const uint8_t *>(table, TABLE_BEGIN), *end = at<const uint8_t *>(table, TABLE_END);
    if (!begin || end <= begin || size_t(end - begin) / TEAM_ENTRY <= index)
        return {};
    auto *team = at<const uint8_t *>(begin + index * TEAM_ENTRY, ENTRY_TEAM);
    auto *name = at<const char *>(team, TEAM_NAME);
    std::string out;
    if (name && !mem::c_string(reinterpret_cast<uintptr_t>(name), out, 64))
        out.clear();
    return out;
}

uint32_t selected_list_team(const void *vm, const std::string &label)
{
    const auto *list = selected_entrant_list(vm);
    const auto begin = at<uintptr_t>(list, runtime::era::LIST_ENTRANTS_BEGIN);
    const auto end = at<uintptr_t>(list, runtime::era::LIST_ENTRANTS_END);
    const auto count = runtime::era::entrant_count(begin, end);
    // Sess_Get_SelectedEntrantIds takes this packed handle from the game's parsed entrant record.
    for (int64_t i = 0; i < count; i++) {
        uint32_t handle = OUTSIDE_HANDLE;
        if (mem::read(begin + size_t(i) * runtime::era::ENTRANT_RECORD + ENTRANT_TEAM_HANDLE, handle) &&
            team_name(vm, handle) == label)
            return handle;
    }
    return OUTSIDE_HANDLE;
}

bool outside_bindings()
{
    if (!pr.entity_at)
        pr.entity_at = swofty::api->resolve(ENTITY);
    if (!pr.copy_params_at)
        pr.copy_params_at = swofty::api->resolve(COPY_PARAMS);
    return pr.entity_at && pr.copy_params_at;
}

void set_bool(void *r, void *parent, const char *name, bool value)
{
    uint8_t v = value ? 1 : 0;
    Vm_Set_Bool(r, parent, name, &v, 1);
}

void *root_parent(void *vm)
{
    auto *root = at<uint8_t *>(vm, VM_ROOT);
    return root ? root + 8 : nullptr;
}

void set_mode(void *vm, bool grouped)
{
    void *r = vm_registry(), *parent = root_parent(vm);
    if (!r || !parent)
        return;
    set_bool(r, parent, "team_groups", grouped);
    set_bool(r, parent, "team_stock", !grouped);
}

std::string names_line(const State &s)
{
    std::string out;
    for (auto &t : s.plan.tiles) {
        if (t.group < 0)
            continue;
        out += (out.empty() ? "" : ", ") + s.groups[size_t(t.group)].id + " " + std::to_string(t.handles.size());
    }
    return out;
}

void ids_read(SwoftyContext *c)
{
    auto *vm = reinterpret_cast<void *>(c->r13);
    uintptr_t begin = 0, end = 0;
    if (!vm || !mem::read(c->rsp + FRAME_IDS_BEGIN, begin) || !mem::read(c->rsp + FRAME_IDS_END, end) || !begin || end < begin ||
        (end - begin) % 4 || (end - begin) / 4 > MAX_IDS)
        return;
    std::lock_guard<std::mutex> g(lock);
    std::string list = selected_list(vm);
    auto composition = swofty_core::apply::content::composed_lists(list).lists;
    st.groups = read_groups(composition);
    std::vector<size_t> active = groups_of(st.groups, list);
    if (active.empty()) {
        if (auto line = list_lines.note())
            swofty::log("[team select] list %s: none of the %zu group(s) names it; stock tiles%s",
                        list.empty() ? "(unread)" : list.c_str(), st.groups.size(), line.tail ? line.tail : "");
        if (st.ever_grouped)
            set_mode(vm, false);
        st.vm = nullptr;
        return;
    }
    size_t n = (end - begin) / 4;
    std::vector<uint32_t> ids(n);
    std::vector<std::string> names(n);
    for (size_t i = 0; i < n; i++) {
        mem::read(begin + i * 4, ids[i]);
        names[i] = team_name(vm, ids[i]);
    }
    const bool outside = !composition.empty() && outside_bindings();
    Plan p = plan(ids, names, st.groups, active, st.standing, outside);
    if (!p.grouped) {
        if (auto line = miss_lines.note()) {
            std::string seen;
            for (auto &nm : names)
                seen += (seen.empty() ? "" : ", ") + (nm.empty() ? std::string("?") : nm);
            swofty::log("[team select] %s: %zu group(s) name this list but none of its %zu teams is a member (teams: %s)%s",
                        list.c_str(), active.size(), n, seen.c_str(), line.tail ? line.tail : "");
        }
        if (st.ever_grouped)
            set_mode(vm, false);
        st.vm = nullptr;
        return;
    }
    for (size_t i = 0; i < p.ids.size(); i++)
        *reinterpret_cast<uint32_t *>(begin + i * 4) = p.ids[i];
    *reinterpret_cast<uintptr_t *>(c->rsp + FRAME_IDS_END) = begin + p.ids.size() * 4;
    st.vm = vm;
    st.list = list;
    st.composition = std::move(composition);
    st.plan = std::move(p);
    st.tiles_dirty = true;
    st.ever_grouped = true;
    st.shown_tile = st.shown_member = SIZE_MAX;
    st.shown_entry = nullptr;
    st.published_tile = st.published_member = SIZE_MAX;
    set_mode(vm, true);
    if (auto line = plan_lines.note())
        swofty::log("[team select] %s: %zu teams shown as %zu tiles, %zu of them groups (%s)%s", list.c_str(), n,
                    st.plan.tiles.size(), st.plan.grouped, names_line(st).c_str(), line.tail ? line.tail : "");
}

uint8_t *tile_node(void *vm, size_t i)
{
    auto *list = at<uint8_t *>(vm, VM_TILE_LIST);
    auto **b = at<uint8_t **>(list, NODE_LIST_BEGIN);
    auto **e = at<uint8_t **>(list, NODE_LIST_END);
    if (!b || e < b || size_t(e - b) > MAX_TILES || i >= size_t(e - b))
        return nullptr;
    return at<uint8_t *>(b + i, 0);
}

void write_tile(void *vm, size_t i, const Tile &t)
{
    void *r = vm_registry();
    uint8_t *node = tile_node(vm, i);
    if (!r || !node || t.group < 0)
        return;
    const Group &g = st.groups[size_t(t.group)];
    void *parent = node + 8;
    frontend::vm::set_string(r, parent, "group_name", g.name.text.c_str());
    set_bool(r, parent, "group_name_localised", !g.name.literal);
    char name[32];
    for (size_t k = 0; k < MAX_PIPS; k++) {
        const Pip pip = pip_state(t, k);
        std::snprintf(name, sizeof name, "group_pip_%zu", k);
        set_bool(r, parent, name, pip != Pip::hidden);
        std::snprintf(name, sizeof name, "group_pip_%zu_selected", k);
        set_bool(r, parent, name, pip == Pip::selected);
        std::snprintf(name, sizeof name, "group_pip_%zu_inactive", k);
        set_bool(r, parent, name, pip == Pip::inactive);
    }
}

void write_tiles(void *vm)
{
    for (size_t i = 0; i < st.plan.tiles.size(); i++)
        write_tile(vm, i, st.plan.tiles[i]);
}

void *model_of(void *vm) { return at<uint64_t>(vm, VM_MODEL_COUNT) ? static_cast<uint8_t *>(vm) + VM_MODEL : nullptr; }

std::string display_text(const Text &text)
{
    if (!text.literal && !text.text.empty()) {
        char translated[512];
        if (runtime::lang_table()->text(text.text.c_str(), translated, sizeof translated, nullptr) == SWOFTY_ASSET_OK)
            return translated;
    }
    return text.text;
}

void publish_picker(void *vm, size_t index, const Tile &tile)
{
    if (index == st.published_tile && tile.current == st.published_member)
        return;
    void *r = vm_registry(), *parent = root_parent(vm);
    if (!r || !parent)
        return;
    std::string make, model, count;
    if (tile.group >= 0) {
        const Group &group = st.groups[size_t(tile.group)];
        const Member &member = group.members[tile.members[tile.current]];
        make = display_text(group.name);
        model = member.title.text.empty() ? member.label : display_text(member.title);
        count = place_text(tile);
    }
    frontend::vm::set_string(r, parent, "group_manufacturer_name", make.c_str());
    frontend::vm::set_string(r, parent, "group_model_name", model.c_str());
    frontend::vm::set_string(r, parent, "group_model_count", count.c_str());
    set_bool(r, parent, "group_can_switch_model", tile.group >= 0 && tile.handles.size() > 1);
    st.published_tile = index;
    st.published_member = tile.current;
}

void write_picker(void *vm)
{
    size_t ti = at<size_t>(vm, VM_SELECTED_TILE);
    if (ti >= st.plan.tiles.size())
        return;
    const Tile &t = st.plan.tiles[ti];
    publish_picker(vm, ti, t);
    void *model = model_of(vm);
    if (t.group < 0 || !model || !find_entry_at)
        return;
    void *entry = reinterpret_cast<FindEntry *>(find_entry_at)(model);
    if (!entry || (ti == st.shown_tile && t.current == st.shown_member && entry == st.shown_entry))
        return;
    st.shown_tile = ti;
    st.shown_member = t.current;
    st.shown_entry = entry;
    auto *item = at<uint8_t *>(entry, ENTRY_ITEM_NODE);
    void *r = vm_registry();
    if (!item || !r)
        return;
    const Member &m = st.groups[size_t(t.group)].members[t.members[t.current]];
    std::string title = m.title.text.empty() ? m.label : display_text(m.title);
    std::string line = m.description.text.empty() ? place_text(t) : display_text(m.description) + "  " + place_text(t);
    frontend::vm::set_string(r, item + 8, "livery_title", title.c_str());
    frontend::vm::set_string(r, item + 8, "livery_description", line.c_str());
}

const uint8_t *thumbnail_car(void *vm, const uint8_t *entrant)
{
    auto *b = at<const uint8_t *>(vm, VM_CARS), *e = at<const uint8_t *>(vm, VM_CARS_END);
    uint8_t kind = 0;
    uint16_t key = 0;
    if (!b || e <= b || size_t(e - b) / CAR_STRIDE > MAX_CARS || !mem::read(uintptr_t(entrant), kind) ||
        !mem::read(uintptr_t(entrant) + 2, key))
        return nullptr;
    for (auto *c = b; c + CAR_STRIDE <= e; c += CAR_STRIDE)
        if (at<uint8_t>(c, 0) == kind && at<uint16_t>(c, 2) == key)
            return c;
    return nullptr;
}

void refresh(void *vm)
{
    void *out[2] = {nullptr, nullptr};
    reinterpret_cast<Resolve *>(resolve_at)(vm, out);
    if (!out[1]) {
        if (auto n = step_lines.note())
            swofty::log("[team select] the turntable keeps its car: the selection resolved no entrant%s", n.tail ? n.tail : "");
        return;
    }
    const uint8_t *spawn = nullptr;
    if (void *model = model_of(vm)) {
        reinterpret_cast<SetVehicle *>(set_vehicle_at)(model, out[1]);
        if (auto *entry = static_cast<const uint8_t *>(reinterpret_cast<FindEntry *>(find_entry_at)(model)))
            spawn = entry + ENTRY_SPAWN;
    }
    if (!spawn)
        spawn = thumbnail_car(vm, static_cast<const uint8_t *>(out[1]));
    if (!spawn) {
        if (auto n = step_lines.note())
            swofty::log("[team select] the turntable keeps its car: no special livery entry or thumbnail car holds the "
                        "picked vehicle%s",
                        n.tail ? n.tail : "");
        return;
    }
    reinterpret_cast<Spawn *>(spawn_at)(vm, at<uint16_t>(vm, VM_SCENE_CAR), spawn);
}

bool show_outside(void *vm, const Member &member);

bool step_tile(void *vm)
{
    void *now[2] = {nullptr, nullptr};
    reinterpret_cast<Resolve *>(resolve_at)(vm, now);
    size_t ti = at<size_t>(vm, VM_SELECTED_TILE);
    auto *teams = at<uint32_t *>(vm, VM_TILE_TEAMS), *teams_end = at<uint32_t *>(vm, VM_TILE_TEAMS_END);
    if (ti >= st.plan.tiles.size() || !teams || teams_end <= teams || ti >= size_t(teams_end - teams))
        return false;
    Tile &t = st.plan.tiles[ti];
    size_t previous = t.current;
    if (!step(t))
        return false;
    const Group &g = st.groups[size_t(t.group)];
    const Member &m = g.members[t.members[t.current]];
    uint32_t handle = t.handles[t.current];
    if (handle == OUTSIDE_HANDLE) {
        if (!show_outside(vm, m)) {
            t.current = previous;
            return true;
        }
    } else {
        teams[ti] = handle;
        st.plan.ids[ti] = handle;
        refresh(vm);
    }
    st.standing[g.id] = m.label;
    if (auto n = step_lines.note())
        swofty::log("[team select] %s tile: member %zu of %zu, team %s (%s)%s", g.id.c_str(), t.current + 1, t.handles.size(),
                    m.label.c_str(), handle == OUTSIDE_HANDLE ? "outside the grid" : "in the grid", n.tail ? n.tail : "");
    write_tile(vm, ti, t);
    write_picker(vm);
    return true;
}

const Probe &probe()
{
    if (pr.read)
        return pr.probe;
    pr.read = true;
    char v[160] = {};
    DWORD n = GetEnvironmentVariableA(PROBE_ENV, v, sizeof v);
    if (n && n < sizeof v)
        pr.probe = probe_of(v);
    if (!pr.probe.label.empty()) {
        outside_bindings();
        swofty::log("[team select] probe: next_pip on the %s tile spawns vehicle %s (%s %s, %s %s)", pr.probe.group.c_str(),
                    pr.probe.label.c_str(), ENTITY, pr.entity_at ? "bound" : "unbound", COPY_PARAMS,
                    pr.copy_params_at ? "bound" : "unbound");
    }
    return pr.probe;
}

const uint8_t *vehicle_block(void *entrants, const std::string &label, const uint8_t *entry, uint32_t &handle, void *&vehicle,
                             size_t &count, const char *&why)
{
    Mem m;
    handle = vehicle_handle(m, uint64_t(uintptr_t(entrants)), label, count);
    if (handle == runtime::myteam_heal::NO_VEHICLE) {
        why = "no slot of the stock vehicle table holds it";
        return nullptr;
    }
    vehicle = reinterpret_cast<ResolveEntity *>(pr.entity_at)(entrants, &handle);
    if (!vehicle) {
        why = "its handle resolves to nothing";
        return nullptr;
    }
    const auto cache_key = std::pair{reinterpret_cast<uintptr_t>(vehicle), label};
    if (auto cached = pr.blocks.find(cache_key); cached != pr.blocks.end())
        return cached->second;
    if (pr.blocks.size() >= MAX_CARS) {
        why = "the turntable's outside vehicle cache is full";
        return nullptr;
    }
    static const uint8_t no_livery[PARAMS_LIVERY] = {};
    auto *block = static_cast<uint8_t *>(::operator new(BLOCK_SIZE));
    std::memset(block, 0, BLOCK_SIZE);
    const uint8_t *params = entry + ENTRY_SPAWN;
    reinterpret_cast<CopyParams *>(pr.copy_params_at)(block, vehicle, 0, nullptr, nullptr, nullptr, params + PARAMS_P7,
                                                      params + PARAMS_P8, 0, no_livery);
    pr.blocks.emplace(cache_key, block);
    return block;
}

bool show_outside(void *vm, const Member &member)
{
    void *model = model_of(vm);
    auto *entry = model ? static_cast<const uint8_t *>(reinterpret_cast<FindEntry *>(find_entry_at)(model)) : nullptr;
    void *entrants = at<void *>(vm, VM_TEAMS);
    if (!entry || !entrants || !outside_bindings())
        return false;
    uint32_t handle = 0;
    void *vehicle = nullptr;
    size_t count = 0;
    const char *why = nullptr;
    const uint8_t *block = vehicle_block(entrants, member.vehicle, entry, handle, vehicle, count, why);
    if (!block) {
        if (auto n = outside_lines.note())
            swofty::log("[team select] %s is unavailable on the turntable: %s%s", member.vehicle.c_str(), why,
                        n.tail ? n.tail : "");
        return false;
    }
    reinterpret_cast<Spawn *>(spawn_at)(vm, at<uint16_t>(vm, VM_SCENE_CAR), block);
    return true;
}

bool probe_tile(void *vm)
{
    const Probe &p = probe();
    if (p.label.empty())
        return false;
    size_t ti = at<size_t>(vm, VM_SELECTED_TILE);
    if (ti >= st.plan.tiles.size() || st.plan.tiles[ti].group < 0)
        return false;
    const Group &g = st.groups[size_t(st.plan.tiles[ti].group)];
    if (g.id != p.group && reg::older::key_of(g.id) != p.group)
        return false;
    void *model = model_of(vm);
    auto *entry = model ? static_cast<const uint8_t *>(reinterpret_cast<FindEntry *>(find_entry_at)(model)) : nullptr;
    void *entrants = at<void *>(vm, VM_TEAMS);
    uint32_t handle = runtime::myteam_heal::NO_VEHICLE;
    void *vehicle = nullptr;
    size_t count = 0;
    const char *why = nullptr;
    const uint8_t *block = nullptr;
    if (!pr.entity_at || !pr.copy_params_at)
        why = "a binding it calls is unbound";
    else if (!entry || !entrants)
        why = "the tile has no special livery entry or the entrants system is unread";
    else
        block = vehicle_block(entrants, p.label, entry, handle, vehicle, count, why);
    if (!block) {
        if (auto n = probe_lines.note())
            swofty::log("[team select] probe: vehicle %s not spawned on the %s tile: %s (handle %08x, %zu slots)%s",
                        p.label.c_str(), g.id.c_str(), why, handle, count, n.tail ? n.tail : "");
        return false;
    }
    reinterpret_cast<Spawn *>(spawn_at)(vm, at<uint16_t>(vm, VM_SCENE_CAR), block);
    std::string own;
    if (!mem::c_string(reinterpret_cast<uintptr_t>(vehicle) + VEHICLE_LABEL, own, 0x100))
        own = "?";
    if (auto n = probe_lines.note())
        swofty::log("[team select] probe: vehicle %s spawned on the %s tile from handle %08x (slot %u of %zu): resolved "
                    "vehicle %p labelled %s, its handle %08x, spawn block %p, block handle %08x%s",
                    p.label.c_str(), g.id.c_str(), handle, handle >> 16, count, vehicle, own.c_str(), at<uint32_t>(vehicle, 0),
                    static_cast<const void *>(block), at<uint32_t>(block, 0), n.tail ? n.tail : "");
    if (auto *item = at<uint8_t *>(entry, ENTRY_ITEM_NODE); item && vm_registry()) {
        frontend::vm::set_string(vm_registry(), item + 8, "livery_title", p.label.c_str());
        frontend::vm::set_string(vm_registry(), item + 8, "livery_description", "probe: outside the list");
    }
    return true;
}

// False consumes the pick rather than handing the stock game the representative's handle as if it were the choice.
bool commit_piece(void *vm)
{
    const auto *scene = at<const uint8_t *>(vm, VM_SCENE);
    const uint32_t busy_a = at<uint32_t>(scene, SCENE_BUSY_A);
    const uint32_t busy_b = at<uint32_t>(scene, SCENE_BUSY_B);
    const bool can_select = at<uint8_t>(vm, VM_CAN_SELECT) != 0;
    if (!scene || (busy_a & ~2u) || (busy_b & ~2u) || !can_select) {
        if (auto n = confirm_lines.note())
            swofty::log("[team select] confirm waiting on the game (scene %p, busy %x/%x, can select %u)%s", scene, busy_a,
                        busy_b, unsigned(can_select), n.tail ? n.tail : "");
        return true; // The game's own readiness checks will decline the command.
    }
    void *current[2] = {nullptr, nullptr};
    reinterpret_cast<Resolve *>(resolve_at)(vm, current);
    size_t ti = at<size_t>(vm, VM_SELECTED_TILE);
    if (ti >= st.plan.tiles.size() || st.plan.tiles[ti].group < 0) {
        if (auto n = confirm_lines.note())
            swofty::log("[team select] confirm has no grouped tile at %zu (tiles %zu)%s", ti, st.plan.tiles.size(),
                        n.tail ? n.tail : "");
        return true;
    }
    const Tile &tile = st.plan.tiles[ti];
    const Group &group = st.groups[size_t(tile.group)];
    const Member &member = group.members[tile.members[tile.current]];
    const bool outside = tile.handles[tile.current] == OUTSIDE_HANDLE;
    if (auto n = confirm_lines.note())
        swofty::log("[team select] confirm tile %zu member %zu: %s (%s the grid)%s", ti, tile.current + 1,
                    member.label.c_str(), outside ? "outside" : "in", n.tail ? n.tail : "");
    if (!outside)
        return true;
    auto *teams = at<uint32_t *>(vm, VM_TILE_TEAMS), *end = at<uint32_t *>(vm, VM_TILE_TEAMS_END);
    if (!teams || end <= teams || ti >= size_t(end - teams)) {
        if (auto n = confirm_lines.note())
            swofty::log("[team select] confirm could not read the tile team for %s (tile %zu)%s", member.label.c_str(), ti,
                        n.tail ? n.tail : "");
        return false;
    }

    size_t picked;
    auto next = runtime::era::swap_in_piece(
        st.composition, member.piece,
        [&](const std::string &named, const std::string &) {
            return std::any_of(group.members.begin(), group.members.end(), [&](const Member &m) { return m.piece == named; });
        },
        picked);
    std::string why = "the selected car has no composed grid";
    if (picked == std::string::npos || !era_picker::recompose(st.list.c_str(), next, why)) {
        if (auto n = outside_lines.note())
            swofty::log("[team select] could not put %s in %s: %s%s", member.label.c_str(), st.list.c_str(), why.c_str(),
                        n.tail ? n.tail : "");
        return false;
    }

    const uint32_t representative = teams[ti];
    const uint32_t handle = selected_list_team(vm, member.label);
    void *chosen[2] = {nullptr, nullptr};
    if (handle != OUTSIDE_HANDLE) {
        teams[ti] = handle;
        reinterpret_cast<Resolve *>(resolve_at)(vm, chosen);
    }
    if (!chosen[0] || !chosen[1]) {
        teams[ti] = representative;
        std::string rollback;
        bool restored = era_picker::recompose(st.list.c_str(), st.composition, rollback);
        reinterpret_cast<Resolve *>(resolve_at)(vm, current);
        if (auto n = outside_lines.note())
            swofty::log("[team select] %s did not resolve after recomposing %s (team handle %08x, team %p, entrant %p); %s%s",
                        member.label.c_str(), st.list.c_str(), handle, chosen[0], chosen[1],
                        restored ? "previous grid restored" : rollback.c_str(), n.tail ? n.tail : "");
        return false;
    }
    st.composition = std::move(next);
    swofty::log("[team select] picked %s from outside %s, replacing piece %zu (team handle %08x)", member.label.c_str(),
                st.list.c_str(), picked + 1, handle);
    return true;
}

bool select_tile(void *vm, size_t index)
{
    if (index >= st.plan.tiles.size())
        return false;
    void *r = vm_registry(), *parent = root_parent(vm);
    void *node = tile_node(vm, index);
    auto *set_ref = reinterpret_cast<Vm_Set_NodeRef_t *>(swofty::api->resolve("Vm_Set_NodeRef"));
    auto *release = reinterpret_cast<Vm_Release_Node_t *>(swofty::api->resolve("Vm_Release_Node"));
    auto **empty = reinterpret_cast<void **>(swofty::api->resolve("k_Vm_EmptyNodeHandle"));
    return r && parent && node && set_ref && release && empty &&
           frontend::node_ref::bind(
               &node, empty, [&](void *handle) { return set_ref(r, parent, "selected_team", handle, 1); },
               [&](void *value) { release(r, value); }) == frontend::node_ref::OK;
}

void move_row(void *vm, bool down)
{
    void *current[2]{};
    reinterpret_cast<Resolve *>(resolve_at)(vm, current);
    size_t index = at<size_t>(vm, VM_SELECTED_TILE);
    size_t next = row_target(index, st.plan.tiles.size(), down);
    if (next != index)
        select_tile(vm, next);
}

uint64_t command(void *vm, uint32_t **cmd)
{
    uint32_t hash = 0;
    uintptr_t p = 0;
    if (cmd && mem::read(reinterpret_cast<uintptr_t>(cmd), p) && p && mem::read(p, hash)) {
        std::lock_guard<std::mutex> g(lock);
        const bool locked = at<uint8_t>(vm, VM_LOCKED) != 0;
        const bool grouped = st.vm == vm;
        if (grouped && hash == SELECT_PRESSED) {
            if (auto n = confirm_lines.note())
                swofty::log("[team select] confirmed %s (locked %u)%s", st.list.c_str(), unsigned(locked), n.tail ? n.tail : "");
            if (!locked && !commit_piece(vm))
                return 0;
        }
        if (grouped && !locked && (hash == ROW_UP || hash == ROW_DOWN)) {
            move_row(vm, hash == ROW_DOWN);
            return 0;
        }
        if (grouped && hash >= POINTER_FIRST && hash <= POINTER_LAST) {
            size_t index = hash - POINTER_FIRST;
            if (!locked && select_tile(vm, index))
                swofty::log("[team select] pointer selected tile %zu on %s", index + 1, st.list.c_str());
            return 0;
        }
        if (!locked && hash == NEXT_PIP) {
            if (grouped && (probe_tile(vm) || step_tile(vm)))
                return 0;
            if (st.vm && st.vm != vm)
                if (auto n = miss_lines.note())
                    swofty::log("[team select] next_pip on view model %p, the grouped tiles are on %p%s", vm, st.vm,
                                n.tail ? n.tail : "");
        }
    }
    return orig_command(vm, cmd);
}

void tick(void *vm)
{
    orig_tick(vm);
    std::lock_guard<std::mutex> g(lock);
    if (st.vm != vm)
        return;
    if (st.tiles_dirty) {
        write_tiles(vm);
        st.tiles_dirty = false;
    }
    size_t ti = at<size_t>(vm, VM_SELECTED_TILE);
    if (ti < st.plan.tiles.size()) {
        const Tile &tile = st.plan.tiles[ti];
        if (tile.group >= 0 && tile.handles[tile.current] == OUTSIDE_HANDLE &&
            (st.shown_tile != ti || st.shown_member != tile.current)) {
            const Member &member = st.groups[size_t(tile.group)].members[tile.members[tile.current]];
            if (!show_outside(vm, member))
                return;
        }
    }
    write_picker(vm);
}

class TeamGroups final : public guards::SiteGuard {
public:
    TeamGroups()
        : SiteGuard(guards::CoreSetId::team_groups,
                    {
                        .set = MIXIN,
                        .name = "[team select] groups",
                        .env = "SWOFTY_TEAM_GROUPS",
                        .keeps = {{RESOLVE, &resolve_at},
                                  {SET_VEHICLE, &set_vehicle_at},
                                  {FIND_ENTRY, &find_entry_at},
                                  {SPAWN, &spawn_at}},
                        .needs = {SITE, COMMAND, TICK, RESOLVE, SET_VEHICLE, FIND_ENTRY, SPAWN, "Ne_Make_StrFromCStr",
                                  "Vm_Set_String", "Vm_Set_Bool", "g_Vm_Registry"},
                        .mixins = {{SITE, SWOFTY_MIXIN_SITE, 100, (void *)&ids_read, nullptr},
                                   {COMMAND, SWOFTY_MIXIN_WRAP, 100, (void *)&command, (void **)&orig_command},
                                   {TICK, SWOFTY_MIXIN_WRAP, 100, (void *)&tick, (void **)&orig_tick}},
                        .armed = "team.select_group records show their teams as one tile on the Grand Prix and Time "
                                 "Trial team select, the special liveries button stepping through them",
                    })
    {
    }

private:
    bool ready() const override { return has_records(); }
};

TeamGroups guard;

}

}
