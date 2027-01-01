#include "core/boxes/box_grid.hpp"

#include "core/boxes/box_grid_logic.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/loader/core_sets.hpp"
#include "core/runtime/loader/hook_install.hpp"
#include "core/runtime/loader/hook_set.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include "core/apply/content/appliers.hpp"
#include "core/apply/tracks/box.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/env_switch.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Grid rules per box (content.package 1.5 rules.grid): qualifying scoring and the 107 % rule.
//
// The game ranks the race grid from the weekend's group-1 (Qualifying) classification: Weekend+0x488 is a
// std::map<u8 group, GroupResult>; a GroupResult holds 0x60-byte rows at +0x08..+0x10 (group position at row+0x50,
// 0x1c = unclassified) and the per-driver best lap of the group's latest session at +0x28..+0x30 ({u32 driver key,
// f32 time}). Sess_Record_GroupTimes (0x140af2880) writes those times after every qualifying-type session, driven or
// simulated; Sess_Build_GroupResult (0x140afa220) builds the rows when the group's last session ends or a save loads;
// the grid setup (Game_GridSetup_SetupStartingGrid 0x141210160 -> Game_GridSetup_FindQualiResult) reads the rows.
// This is the path the F1 1990 addon used for its best-of-two grid (addons/f1-1990 grid_best_of.cpp, 1.6 era).
//
// The era picker hands the pressed box's rules.grid here (box_grid_set). With a rule that re-ranks (qualifying
// best_of or aggregate, or rule_107), two wraps run:
// - after Sess_Record_GroupTimes, the group's times are kept per (group, session) of the weekend, so a driver's best
//   lap of every qualifying-type session stays known after the next session replaces it in the GroupResult;
// - after Sess_Build_GroupResult (group 1) and after each Sess_Record_GroupTimes, the group-1 row positions are
//   rewritten through the game's own Sess_Find_GroupRowPosition with runtime::box_grid::rank. Group 2 (sprint
//   shootout) times count only on a weekend without a sprint race (no race_2 session), the two-qualifying shape.
// The 107 % rule moves a car outside the limit behind every car inside it: the game has no non-qualifier, and a car
// removed from the start (retirement or disqualification at the lights) would change the race's entrant handling,
// so starting from the back is the safe form. A stock box or a box without a grid rule leaves the game's grid.
//
// rules.grid.rows moves the race grid's slots into the box's row pattern (3-2-3, 4-3-4). The game drops a car on its
// grid slot in Sess_VehiclePlacement_PlaceOnSlot (0x142f343d0, (placement, vehicle id, type, slot, tolerance), type 5 =
// grid): the slot's request is placement+0x38+type*0x100+slot*8 (request +0x18 slot, +0x1c type), the function
// refreshes it with Sess_VehiclePlacement_ResolveTransform (0x142f62580) and places the car at the request's
// transform (+0x20, position at +0x50/+0x54/+0x58, y up). With a row pattern two wraps run: the PlaceOnSlot wrap
// resolves the track's stock grid slots (the same call the game makes for each of them), computes the slot's place in
// the pattern (runtime::box_grid::row_position: pattern row r on stock row r's centre line, spread across it) and
// arms an override for that one request; the ResolveTransform wrap writes the position after the game's resolve, and
// the PlaceOnSlot wrap puts the request's own position back after the car is placed, so the track's slots never change.
// Any slot the maths can't place (missing stock slot, odd grid) keeps the game's own position.
//
// SWOFTY_BOX_GRID=0 turns it off.

namespace {

constexpr const char *MIXIN = "swofty_core.dll (grid rules per box)";
// Match the record lookup, the missing-prestige fallback and the first instruction on the branch's destination
// together. The Steam and EA builds place the block at different addresses but use the same instructions.
constexpr runtime::Sig SCORE_RECORD{
    "site_Game_GridScorePrestigeRecord",
    "49 C1 E1 04 4F 8B 44 08 08 C5 FA 10 35 ?? ?? ?? ?? 41 80 B8 88 05 00 00 00 C5 F8 28 FE 74 14 "
    "45 8B 80 84 05 00 00 C4 C1 FA 2A C0 C5 FA 59 B8 A4 02 00 00 48 83 C2 5C E8",
    0x120e5c5,
    runtime::Sig::addr,
    0,
    0x11};
constexpr uintptr_t SCORE_DEFAULT = 0x22; // From cmp through movaps and je +0x14 to the shared entity lookup.
constexpr const char *RECORD_FN = "Sess_Record_GroupTimes";
constexpr const char *BUILD_FN = "Sess_Build_GroupResult";
constexpr const char *FIND_FN = "Sess_Find_GroupRowPosition";
constexpr const char *PLACE_FN = "Sess_VehiclePlacement_PlaceOnSlot";
constexpr const char *RESOLVE_FN = "Sess_VehiclePlacement_ResolveTransform";
constexpr const char *SPLINE_GRID_ENV = "SWOFTY_CAP_SPLINE_GRID";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_SPLINE_GRID"));
constexpr uint8_t PLACE_GRID_MARKER = 0, PLACE_GRID = 5;
constexpr uint32_t PLACE_SLOTS = 32, PLACE_MAX_SLOTS = 64;
constexpr size_t PLACE_REQUESTS = 0x38, PLACE_TYPE_STRIDE = 0x100;
constexpr size_t PLACE_STOCK_OWNERS = 0x988, PLACE_HIGH_OWNERS = 0xae0, PLACE_HIGH_REQUESTS = 0xb20;
constexpr size_t REQUEST_KIND = 0x1c, REQUEST_MAT = 0x20, REQUEST_POS = 0x50;

constexpr size_t WEEKEND_SESSIONS_BEGIN = 0x220, WEEKEND_SESSIONS_END = 0x228, WEEKEND_CURRENT = 0x238;
constexpr size_t WEEKEND_PARTICIPANTS_BEGIN = 0x288, WEEKEND_PARTICIPANTS_END = 0x290, WEEKEND_GROUPS = 0x488;
constexpr size_t SESSION_STRIDE = 0xa0, SESSION_ID = 0x08;
constexpr size_t NODE_PARENT = 0x08, NODE_LEFT = 0x00, NODE_RIGHT = 0x10, NODE_IS_NIL = 0x19, NODE_KEY = 0x20, NODE_VALUE = 0x28;
constexpr size_t RESULT_ROWS_BEGIN = 0x08, RESULT_ROWS_END = 0x10, RESULT_TIMES_BEGIN = 0x28, RESULT_TIMES_END = 0x30;
constexpr size_t PARTICIPANT_FLAGS = 0x4b, PARTICIPANT_KEY = 0x50;
constexpr uint8_t PARTICIPANT_SKIP = 0x20;
constexpr uint8_t QUALIFYING = 1, SHOOTOUT = 2;
constexpr uint32_t RACE_2 = 16;
constexpr size_t MAX_SESSIONS = 32, MAX_TIMES = 64, MAX_PARTICIPANTS = 64;
constexpr uint32_t LIVE_SESSION = 0xffffffffu;
constexpr int LOG_APPLIES = 12;

namespace bg = runtime::box_grid;
namespace mem = swofty::mem;

using Record_t = void(void *weekend, uint8_t group, void *entries);
using Build_t = void(void *weekend, uint8_t group, void *result);
using Find_t = int32_t *(void *weekend, void *result, uint32_t driver_key);
Find_t *find_fn = nullptr;
using Place_t = void(void *placement, uint8_t vehicle, uint8_t type, uint32_t slot, float tolerance);
using Resolve_t = void(void *placement, void *request);

// The grid rules set: the group times record and result build, and the placement pair for row patterns.
struct GridHooks : runtime::loader::HookSet<> {
    runtime::loader::Original<Record_t> record_times;
    runtime::loader::Original<Build_t> build_result;
    runtime::loader::Original<Place_t> place_on_slot;
    runtime::loader::Original<Resolve_t> resolve_transform;
};

constinit GridHooks hooks;
bool score_setup = false;
uintptr_t score_entity = 0;
std::atomic<bool> warned_missing_score{false};

void score_record(safetyhook::Context &context)
{
    // The rank callback has already loaded its default adjustment into xmm6. An entrant can be present before
    // the corresponding prestige record is available, so keep the game's disabled-prestige score in that case.
    constexpr size_t count_offset = 0x584;
    constexpr size_t count_and_flag = sizeof(uint32_t) + sizeof(uint8_t);
    if (context.r8 && mem::readable(context.r8 + count_offset, count_and_flag))
        return;
    context.xmm7 = context.xmm6;
    context.rip = score_entity;
    if (!warned_missing_score.exchange(true, std::memory_order_relaxed))
        swofty::log("[grid] an entrant's prestige record is unavailable; using the default rank adjustment");
}

void install_score_guard()
{
    static safetyhook::MidHook hook;
    uintptr_t at = runtime::find(SCORE_RECORD, "grid score record", "grid");
    if (!at)
        return;
    score_entity = at + SCORE_DEFAULT;
    auto result = runtime::loader::install(hook, at, SCORE_RECORD.what, score_record);
    if (result)
        swofty::log("[grid] missing prestige records use the default rank adjustment");
    else
        swofty::log("[grid] score record guard did not install: %s", result.why.c_str());
}
std::atomic<bool> rows_on{false}; // a row pattern is active (fast path for every other placement)
std::atomic<bool> spline_on{false};
bool spline_always = false;
thread_local uintptr_t override_request = 0;
thread_local bg::Vec3 override_pos{};
thread_local bool in_spline_refresh = false;
int rows_logged = 0;

struct PristineGrid {
    uintptr_t placement = 0;
    uintptr_t slot0 = 0;
    uintptr_t slot1 = 0;
    std::vector<bg::Mat4> markers;
};

struct AppliedSplineGrid {
    uintptr_t placement = 0;
    uintptr_t slot0 = 0;
    uintptr_t lane = 0;
    size_t slots_count = 0;
    std::vector<bg::Mat4> slots;
};

std::mutex spline_mutex;
PristineGrid pristine_grid;
AppliedSplineGrid applied_spline_grid;

bool wanted = false;
bool rules_armed = false;
std::optional<bg::Rule> active;
std::string active_box;
uintptr_t weekend_seen = 0;
std::map<std::pair<uint8_t, uint32_t>, std::map<uint32_t, float>> snapshots; // (group, session) -> key -> best lap
std::string last_signature;
int applies_logged = 0;

template <class T> T rd(uintptr_t at, T fallback = T{})
{
    T v{};
    return mem::read(at, v) ? v : fallback;
}

uintptr_t group_result(uintptr_t weekend, uint8_t group)
{
    uintptr_t head = rd<uintptr_t>(weekend + WEEKEND_GROUPS);
    if (!head)
        return 0;
    uintptr_t n = rd<uintptr_t>(head + NODE_PARENT);
    for (int guard = 0; n && guard < 64 && !rd<uint8_t>(n + NODE_IS_NIL, 1); ++guard) {
        uint8_t key = rd<uint8_t>(n + NODE_KEY, 0xff);
        if (key == group)
            return n + NODE_VALUE;
        n = rd<uintptr_t>(n + (group < key ? NODE_LEFT : NODE_RIGHT));
    }
    return 0;
}

std::map<uint32_t, float> times_of(uintptr_t result)
{
    std::map<uint32_t, float> out;
    uintptr_t b = rd<uintptr_t>(result + RESULT_TIMES_BEGIN), e = rd<uintptr_t>(result + RESULT_TIMES_END);
    if (!b || e < b || (e - b) / 8 > MAX_TIMES)
        return out;
    for (uintptr_t p = b; p < e; p += 8) {
        uint32_t key = 0;
        float t = 0.f;
        if (mem::read(p, key) && mem::read(p + 4, t) && bg::has_time(t))
            out[key] = t;
    }
    return out;
}

// A weekend whose sprint shootout group feeds a sprint race (race_2) keeps group 2 out of the race grid.
bool shootout_counts(uintptr_t weekend)
{
    uintptr_t s = rd<uintptr_t>(weekend + WEEKEND_SESSIONS_BEGIN), e = rd<uintptr_t>(weekend + WEEKEND_SESSIONS_END);
    if (!s || e < s || (e - s) / SESSION_STRIDE > MAX_SESSIONS)
        return false;
    for (; s < e; s += SESSION_STRIDE)
        if (rd<uint32_t>(s + SESSION_ID) == RACE_2)
            return false;
    return true;
}

void forget_weekend(uintptr_t weekend)
{
    if (weekend == weekend_seen)
        return;
    weekend_seen = weekend;
    snapshots.clear();
    last_signature.clear();
}

// Caller holds hooks.lock.
void apply(uintptr_t weekend, const char *why)
{
    if (!active || !active->reranks() || !find_fn)
        return;
    uintptr_t quali = group_result(weekend, QUALIFYING);
    if (!quali || rd<uintptr_t>(quali + RESULT_ROWS_BEGIN) == rd<uintptr_t>(quali + RESULT_ROWS_END))
        return;
    bool shootout = shootout_counts(weekend);
    // The sessions to rank by: every kept (group, session) snapshot, and the live group times of a group that has none.
    std::vector<const std::map<uint32_t, float> *> sessions;
    std::map<uint32_t, float> live[2];
    for (uint8_t g : {QUALIFYING, SHOOTOUT}) {
        if (g == SHOOTOUT && !shootout)
            continue;
        bool kept = false;
        for (auto &[k, times] : snapshots)
            if (k.first == g) {
                sessions.push_back(&times);
                kept = true;
            }
        if (!kept) {
            uintptr_t r = g == QUALIFYING ? quali : group_result(weekend, g);
            if (r) {
                live[g - 1] = times_of(r);
                if (!live[g - 1].empty())
                    sessions.push_back(&live[g - 1]);
            }
        }
    }
    uintptr_t pb = rd<uintptr_t>(weekend + WEEKEND_PARTICIPANTS_BEGIN), pe = rd<uintptr_t>(weekend + WEEKEND_PARTICIPANTS_END);
    if (!pb || pe < pb || (pe - pb) / 8 > MAX_PARTICIPANTS)
        return;
    std::vector<bg::Driver> drivers;
    std::vector<int32_t *> slots;
    for (uintptr_t p = pb; p < pe; p += 8) {
        uintptr_t part = rd<uintptr_t>(p);
        if (!part || (rd<uint8_t>(part + PARTICIPANT_FLAGS) & PARTICIPANT_SKIP))
            continue;
        uint32_t key = rd<uint32_t>(part + PARTICIPANT_KEY);
        int32_t *pos = find_fn(reinterpret_cast<void *>(weekend), reinterpret_cast<void *>(quali), key);
        if (!pos || std::find(slots.begin(), slots.end(), pos) != slots.end() || !mem::readable(uintptr_t(pos), 4))
            continue;
        bg::Driver d;
        d.key = key;
        d.game_position = *pos;
        for (auto *s : sessions) {
            auto it = s->find(key);
            d.session_best.push_back(it == s->end() ? 0.f : it->second);
        }
        slots.push_back(pos);
        drivers.push_back(std::move(d));
    }
    if (drivers.empty())
        return;
    bg::Ranked r = bg::rank(drivers, *active);
    std::string sig;
    for (size_t i = 0; i < drivers.size(); i++)
        sig += std::to_string(drivers[i].key) + ":" + std::to_string(r.positions[i]) + ";";
    if (r.changed)
        for (size_t i = 0; i < drivers.size(); i++)
            *slots[i] = r.positions[i];
    if (sig == last_signature || applies_logged >= LOG_APPLIES)
        return;
    last_signature = sig;
    applies_logged++;
    swofty::log("[grid] box %s (%s): %s over %zu session(s), %zu drivers%s%s; %s", active_box.c_str(), why,
                bg::describe(*active).c_str(), sessions.size(), drivers.size(),
                r.aggregate_one_session ? " (aggregate with one session: ranked by the best lap)" : "",
                r.limit > 0.f ? (", pole " + bg::time_text(r.pole) + " 107 % " + bg::time_text(r.limit)).c_str() : "",
                r.changed ? "group positions rewritten" : "the game's order already matches");
    for (size_t i = 0; i < drivers.size(); i++) {
        std::string times;
        for (float t : drivers[i].session_best)
            times += (times.empty() ? "" : " ") + bg::time_text(t);
        swofty::log("[grid]   driver %u/%u times [%s] score %s (%s): position %d -> %d", drivers[i].key & 0xff,
                    drivers[i].key >> 16, times.c_str(), bg::time_text(r.scores[i].time).c_str(), bg::class_name(r.classes[i]),
                    drivers[i].game_position, r.positions[i]);
    }
}

void record_entry(void *weekend, uint8_t group, void *entries)
{
    hooks.record_times(weekend, group, entries);
    if (group != QUALIFYING && group != SHOOTOUT)
        return;
    std::lock_guard<std::mutex> g(hooks.lock);
    if (!active || !active->reranks())
        return;
    uintptr_t w = uintptr_t(weekend);
    forget_weekend(w);
    uintptr_t r = group_result(w, group);
    if (r) {
        auto times = times_of(r);
        if (!times.empty() && snapshots.size() < MAX_SESSIONS)
            snapshots[{group, rd<uint32_t>(w + WEEKEND_CURRENT, LIVE_SESSION)}] = std::move(times);
    }
    apply(w, group == QUALIFYING ? "qualifying times" : "shootout times");
}

void build_entry(void *weekend, uint8_t group, void *result)
{
    hooks.build_result(weekend, group, result);
    if (group != QUALIFYING)
        return;
    std::lock_guard<std::mutex> g(hooks.lock);
    if (!active || !active->reranks())
        return;
    forget_weekend(uintptr_t(weekend));
    apply(uintptr_t(weekend), "qualifying built");
}

uintptr_t placement_request(uintptr_t placement, uint8_t kind, uint32_t slot)
{
    if (slot < PLACE_SLOTS)
        return rd<uintptr_t>(placement + PLACE_REQUESTS + size_t(kind) * PLACE_TYPE_STRIDE + size_t(slot) * 8);
    if (slot < PLACE_MAX_SLOTS && swofty_core::capacity::placement_grown(placement))
        return rd<uintptr_t>(placement + PLACE_HIGH_REQUESTS + size_t(kind) * PLACE_TYPE_STRIDE +
                             size_t(slot - PLACE_SLOTS) * 8);
    return 0;
}

uintptr_t grid_request(uintptr_t placement, uint32_t slot) { return placement_request(placement, PLACE_GRID, slot); }

uintptr_t grid_owner_addr(uintptr_t placement, uint32_t slot)
{
    if (slot < PLACE_SLOTS)
        return placement + PLACE_STOCK_OWNERS + slot;
    if (slot < PLACE_MAX_SLOTS && swofty_core::capacity::placement_grown(placement))
        return placement + PLACE_HIGH_OWNERS + slot;
    return 0;
}

uint8_t grid_owner(uintptr_t placement, uint32_t slot)
{
    const uintptr_t at = grid_owner_addr(placement, slot);
    return at ? rd<uint8_t>(at, 0xff) : 0xff;
}

size_t active_grid_slots(uintptr_t placement)
{
    const uint32_t cap = swofty_core::capacity::placement_grown(placement) ? PLACE_MAX_SLOTS : PLACE_SLOTS;
    size_t count = 0;
    for (uint32_t s = 0; s < cap; ++s)
        if (grid_owner(placement, s) != 0xff)
            count = size_t(s) + 1;
    return count;
}

bool read_spline_lane(uintptr_t lane_ptr, bg::SplineLane &out)
{
    if (!lane_ptr || rd<uint8_t>(lane_ptr + 0x88) == 0)
        return false;
    const uintptr_t nb = rd<uintptr_t>(lane_ptr + 0x18);
    const uintptr_t ne = rd<uintptr_t>(lane_ptr + 0x20);
    if (!nb || ne <= nb || (ne - nb) % 8 != 0)
        return false;
    const size_t n_nodes = (ne - nb) / 8;
    if (n_nodes < 16 || n_nodes > 16384)
        return false;
    const uintptr_t last_node = rd<uintptr_t>(ne - 8);
    const float total_len = last_node ? rd<float>(last_node + 0xb0) : 0.f;
    if (!std::isfinite(total_len) || !(total_len >= 200.f && total_len <= 50000.f))
        return false;

    out = {};
    out.closed = true;
    out.length = total_len;
    out.nodes.reserve(n_nodes);
    for (size_t i = 0; i < n_nodes; ++i) {
        const uintptr_t np = rd<uintptr_t>(nb + i * 8);
        if (!np || !mem::readable(np, 0xc8))
            return false;
        bg::SplineNode node{};
        node.d0 = rd<float>(np + 0xb4);
        node.d1 = rd<float>(np + 0xb0);
        node.len = rd<float>(np + 0xc0);
        if (!std::isfinite(node.d0) || !std::isfinite(node.d1) || !std::isfinite(node.len))
            return false;
        for (int c = 0; c < 4; ++c) {
            for (int a = 0; a < 3; ++a) {
                node.pos_c[c][a] = rd<float>(np + 0x30 + size_t(c) * 0x10 + size_t(a) * 4);
                node.tan_c[c][a] = rd<float>(np + 0x70 + size_t(c) * 0x10 + size_t(a) * 4);
            }
        }
        out.nodes.push_back(node);
    }
    return !out.nodes.empty();
}

bool find_main_spline_lane(float pole_x, float pole_z, uintptr_t &io_lane_ptr, bg::SplineLane *out_lane)
{
    namespace cap = swofty_core::capacity;
    uint64_t mgr = cap::ext::latest(cap::pit::manager_plan);
    if (!mgr) {
        const uint64_t sys = cap::ext::latest(cap::pit::system_plan);
        if (sys)
            mgr = rd<uint64_t>(uintptr_t(sys) + 0x48);
    }
    if (!mgr)
        return false;
    const uintptr_t p1 = rd<uintptr_t>(uintptr_t(mgr) + 0x28);
    const uintptr_t p2 = p1 ? rd<uintptr_t>(p1 + 0x38) : 0;
    const uintptr_t ai_state = p2 ? rd<uintptr_t>(p2 + 0x190) : 0;
    const uintptr_t rb = ai_state ? rd<uintptr_t>(ai_state + 0x78) : 0;
    const uintptr_t re = ai_state ? rd<uintptr_t>(ai_state + 0x80) : 0;
    if (!rb || re <= rb || (re - rb) % 8 != 0 || (re - rb) / 8 > 16)
        return false;

    if (!out_lane) {
        for (uintptr_t rp = rb; rp < re; rp += 8) {
            const uintptr_t route = rd<uintptr_t>(rp);
            const uintptr_t lane = route ? rd<uintptr_t>(route + 0x58) : 0;
            if (lane && lane == io_lane_ptr)
                return true;
        }
        return false;
    }

    float best_dist = 1e30f;
    uintptr_t best_ptr = 0;
    bg::SplineLane best_lane{};
    for (uintptr_t rp = rb; rp < re; rp += 8) {
        const uintptr_t route = rd<uintptr_t>(rp);
        const uintptr_t lane_ptr = route ? rd<uintptr_t>(route + 0x58) : 0;
        bg::SplineLane candidate{};
        if (!read_spline_lane(lane_ptr, candidate))
            continue;
        const auto proj = bg::project_spline_xz(candidate, pole_x, pole_z);
        if (proj.dist_xz <= 35.f && proj.dist_xz < best_dist) {
            best_dist = proj.dist_xz;
            best_ptr = lane_ptr;
            best_lane = std::move(candidate);
        }
    }
    if (!best_ptr)
        return false;
    io_lane_ptr = best_ptr;
    *out_lane = std::move(best_lane);
    return true;
}

void ensure_spline_grid(uintptr_t pl)
{
    if (!pl || !spline_on.load(std::memory_order_relaxed) || rows_on.load(std::memory_order_relaxed) || in_spline_refresh)
        return;
    const size_t count = active_grid_slots(pl);
    if (count < 2 || (!spline_always && count <= bg::SPLINE_GRID_STOCK_MAX))
        return;
    const uintptr_t t0_0 = placement_request(pl, PLACE_GRID_MARKER, 0);
    const uintptr_t t0_1 = placement_request(pl, PLACE_GRID_MARKER, 1);
    if (!t0_0 || !t0_1)
        return;

    std::lock_guard<std::mutex> g(spline_mutex);
    if (pristine_grid.placement != pl || pristine_grid.slot0 != t0_0 || pristine_grid.slot1 != t0_1) {
        std::vector<bg::Mat4> markers;
        for (uint32_t k = 0; k < bg::SPLINE_GRID_STOCK_MAX; ++k) {
            const uintptr_t mk = placement_request(pl, PLACE_GRID_MARKER, k);
            if (!mk || !mem::readable(mk + REQUEST_MAT, sizeof(bg::Mat4)))
                break;
            bg::Mat4 mat{};
            std::memcpy(&mat, reinterpret_cast<const void *>(mk + REQUEST_MAT), sizeof mat);
            if (!std::isfinite(mat.m[12]) || !std::isfinite(mat.m[13]) || !std::isfinite(mat.m[14]))
                break;
            markers.push_back(mat);
        }
        if (markers.size() < 4)
            return;
        pristine_grid = {pl, t0_0, t0_1, std::move(markers)};
        applied_spline_grid = {};
    }

    if (applied_spline_grid.placement == pl && applied_spline_grid.slot0 == t0_0 &&
        applied_spline_grid.slots_count == count && applied_spline_grid.lane != 0) {
        uintptr_t check_lane = applied_spline_grid.lane;
        if (find_main_spline_lane(0.f, 0.f, check_lane, nullptr))
            return;
    }

    uintptr_t lane_ptr = 0;
    bg::SplineLane lane{};
    if (!find_main_spline_lane(pristine_grid.markers[0].m[12], pristine_grid.markers[0].m[14], lane_ptr, &lane))
        return;

    auto plan = bg::build_spline_grid(lane, pristine_grid.markers, count, spline_always);
    if (!plan)
        return;

    size_t written_markers = 0;
    for (size_t s = 0; s < plan->slots.size(); ++s) {
        const uintptr_t mk = placement_request(pl, PLACE_GRID_MARKER, uint32_t(s));
        if (mk && mem::readable(mk + REQUEST_MAT, sizeof(bg::Mat4))) {
            std::memcpy(reinterpret_cast<void *>(mk + REQUEST_MAT), &plan->slots[s], sizeof(bg::Mat4));
            ++written_markers;
        }
    }
    applied_spline_grid = {pl, t0_0, lane_ptr, count, plan->slots};

    in_spline_refresh = true;
    for (size_t s = 0; s < count; ++s) {
        const uintptr_t req5 = placement_request(pl, PLACE_GRID, uint32_t(s));
        if (req5)
            hooks.resolve_transform(reinterpret_cast<void *>(pl), reinterpret_cast<void *>(req5));
    }
    in_spline_refresh = false;

    swofty::log("[grid] spline grid: placed %zu slots (%zu markers) along track spline (track %.1f m, straight %.1f m, "
                "step %.2f m/car, span %.1f m, s %.1f -> %.1f, curved %zu)",
                count, written_markers, double(plan->track_length), double(plan->straight_room), double(plan->step),
                double(float(count - 1) * plan->step), double(plan->s_pole), double(plan->s_last), plan->curved_slots);
}

void resolve_entry(void *placement, void *request)
{
    if (!in_spline_refresh && placement && request && spline_on.load(std::memory_order_relaxed) &&
        !rows_on.load(std::memory_order_relaxed)) {
        if (rd<uint8_t>(uintptr_t(request) + REQUEST_KIND, 0xff) == PLACE_GRID)
            ensure_spline_grid(uintptr_t(placement));
    }
    hooks.resolve_transform(placement, request);
    if (override_request && uintptr_t(request) == override_request) {
        float p[3] = {override_pos.x, override_pos.y, override_pos.z};
        if (mem::readable(override_request + REQUEST_POS, sizeof p))
            std::memcpy(reinterpret_cast<void *>(override_request + REQUEST_POS), p, sizeof p);
    }
}

void place_entry(void *placement, uint8_t vehicle, uint8_t type, uint32_t slot, float tolerance)
{
    if (type == PLACE_GRID && placement && spline_on.load(std::memory_order_relaxed) &&
        !rows_on.load(std::memory_order_relaxed)) {
        const uintptr_t pl = uintptr_t(placement);
        ensure_spline_grid(pl);
        if (slot < PLACE_MAX_SLOTS && !placement_request(pl, PLACE_GRID, slot)) {
            std::optional<bg::Mat4> fallback;
            {
                std::lock_guard<std::mutex> g(spline_mutex);
                if (applied_spline_grid.placement == pl && slot < applied_spline_grid.slots.size())
                    fallback = applied_spline_grid.slots[slot];
            }
            const uint32_t donor = slot & 1u;
            const uintptr_t donor_m0 = placement_request(pl, PLACE_GRID_MARKER, donor);
            const uintptr_t donor_r5 = placement_request(pl, PLACE_GRID, donor);
            const uintptr_t donor_own = grid_owner_addr(pl, donor);
            if (fallback && donor_m0 && donor_r5 && donor_own && mem::readable(donor_m0 + REQUEST_MAT, sizeof(bg::Mat4)) &&
                mem::readable(donor_r5 + REQUEST_MAT, sizeof(bg::Mat4)) && mem::readable(donor_own, 1)) {
                bg::Mat4 saved_m0{}, saved_r5{};
                uint8_t saved_owner = 0xff;
                std::memcpy(&saved_m0, reinterpret_cast<const void *>(donor_m0 + REQUEST_MAT), sizeof saved_m0);
                std::memcpy(&saved_r5, reinterpret_cast<const void *>(donor_r5 + REQUEST_MAT), sizeof saved_r5);
                std::memcpy(&saved_owner, reinterpret_cast<const void *>(donor_own), 1);
                std::memcpy(reinterpret_cast<void *>(donor_m0 + REQUEST_MAT), &*fallback, sizeof *fallback);
                std::memcpy(reinterpret_cast<void *>(donor_own), &vehicle, 1);
                in_spline_refresh = true;
                hooks.place_on_slot(placement, vehicle, PLACE_GRID, donor, tolerance);
                in_spline_refresh = false;
                std::memcpy(reinterpret_cast<void *>(donor_m0 + REQUEST_MAT), &saved_m0, sizeof saved_m0);
                std::memcpy(reinterpret_cast<void *>(donor_r5 + REQUEST_MAT), &saved_r5, sizeof saved_r5);
                std::memcpy(reinterpret_cast<void *>(donor_own), &saved_owner, 1);
                return;
            }
        }
    }
    if (type != PLACE_GRID || slot >= PLACE_SLOTS || !rows_on.load(std::memory_order_relaxed)) {
        hooks.place_on_slot(placement, vehicle, type, slot, tolerance);
        return;
    }
    std::vector<int> pattern;
    std::string box;
    {
        std::lock_guard<std::mutex> g(hooks.lock);
        if (active && active->moves_slots()) {
            pattern = active->rows;
            box = active_box;
        }
    }
    uintptr_t pl = uintptr_t(placement), req = pattern.empty() ? 0 : grid_request(pl, slot);
    std::optional<bg::Vec3> at;
    if (req) {
        // The track's stock grid: every slot's request, resolved the way the game resolves it before placing a car.
        std::vector<bg::Vec3> stock;
        for (uint32_t k = 0; k < PLACE_SLOTS; k++) {
            uintptr_t r = grid_request(pl, k);
            float p[3] = {};
            if (!r || !mem::readable(r + REQUEST_POS, sizeof p))
                break;
            hooks.resolve_transform(placement, reinterpret_cast<void *>(r));
            std::memcpy(p, reinterpret_cast<const void *>(r + REQUEST_POS), sizeof p);
            if (!std::isfinite(p[0]) || !std::isfinite(p[1]) || !std::isfinite(p[2]))
                break;
            stock.push_back({p[0], p[1], p[2]});
        }
        at = bg::row_position(pattern, stock, int(slot));
        if (rows_logged < LOG_APPLIES) {
            rows_logged++;
            if (at)
                swofty::log("[grid] box %s: grid slot %u -> row pattern place (%.1f, %.1f, %.1f), %zu stock slots", box.c_str(),
                            slot, at->x, at->y, at->z, stock.size());
            else
                swofty::log("[grid] box %s: grid slot %u keeps the track's slot (%zu stock slots)", box.c_str(), slot,
                            stock.size());
        }
    }
    float saved[3] = {};
    bool armed = at && mem::readable(req + REQUEST_POS, sizeof saved);
    if (armed)
        std::memcpy(saved, reinterpret_cast<const void *>(req + REQUEST_POS), sizeof saved);
    if (armed) {
        override_request = req;
        override_pos = *at;
    }
    hooks.place_on_slot(placement, vehicle, type, slot, tolerance);
    if (armed) {
        override_request = 0;
        std::memcpy(reinterpret_cast<void *>(req + REQUEST_POS), saved, sizeof saved);
    }
}

bool read_spline_grid_switch(bool &always_out)
{
    always_out = false;
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA(SPLINE_GRID_ENV, v, sizeof v);
    if (n && n < sizeof v) {
        if (!strcmp(v, "0") || !strcmp(v, "off"))
            return false;
        if (!strcmp(v, "always")) {
            always_out = true;
            return true;
        }
        if (!strcmp(v, "1") || !strcmp(v, "on"))
            return true;
    }
    return swofty_core::capacity::placement_requested();
}

}

namespace runtime {

void box_grid_set(const std::optional<box_grid::Rule> &rule, const std::string &box)
{
    std::lock_guard<std::mutex> g(hooks.lock);
    bool same =
        box == active_box && rule.has_value() == active.has_value() &&
        (!rule || (rule->qualifying == active->qualifying && rule->rule_107 == active->rule_107 && rule->rows == active->rows));
    if (same)
        return;
    active = rule;
    active_box = box;
    rows_on.store(rule && rule->moves_slots(), std::memory_order_relaxed);
    rows_logged = 0;
    snapshots.clear();
    weekend_seen = 0;
    last_signature.clear();
}

static std::vector<CoreMixins> box_grid_mixins()
{
    std::vector<CoreMixins> out;
    if (!code_ready())
        return out;
    if (!score_setup) {
        score_setup = true;
        install_score_guard();
    }
    if (hooks.gate.offered())
        return out;
    const bool want_rules = swofty_core::apply::content::any_grid_rule();
    bool always = false;
    const bool want_spline = read_spline_grid_switch(always);
    if (!want_rules && !want_spline)
        return out;
    hooks.gate.offer();
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA("SWOFTY_BOX_GRID", v, sizeof v);
    if (n && n < sizeof v && (!strcmp(v, "0") || !strcmp(v, "off"))) {
        swofty::log("[grid] grid rules per box off (SWOFTY_BOX_GRID=%s)", v);
        return out;
    }
    std::vector<SwoftyMixin> specs;
    if (want_rules) {
        uintptr_t find = swofty::api->resolve(FIND_FN);
        if (find && swofty::api->resolve(RECORD_FN) && swofty::api->resolve(BUILD_FN)) {
            find_fn = reinterpret_cast<Find_t *>(find);
            rules_armed = true;
            specs.push_back({RECORD_FN, SWOFTY_MIXIN_WRAP, 100, (void *)&record_entry, hooks.record_times.slot()});
            specs.push_back({BUILD_FN, SWOFTY_MIXIN_WRAP, 100, (void *)&build_entry, hooks.build_result.slot()});
        } else {
            swofty::log("[grid] grid rules per box off: needs %s, %s and %s, which this build does not all resolve", RECORD_FN,
                        BUILD_FN, FIND_FN);
        }
    }
    if (swofty::api->resolve(PLACE_FN) && swofty::api->resolve(RESOLVE_FN)) {
        specs.push_back({PLACE_FN, SWOFTY_MIXIN_WRAP, 100, (void *)&place_entry, hooks.place_on_slot.slot()});
        specs.push_back({RESOLVE_FN, SWOFTY_MIXIN_WRAP, 100, (void *)&resolve_entry, hooks.resolve_transform.slot()});
        if (want_spline) {
            spline_always = always;
            spline_on.store(true, std::memory_order_release);
        }
    } else if (want_rules) {
        swofty::log("[grid] row patterns off: this build does not resolve %s and %s", PLACE_FN, RESOLVE_FN);
    } else {
        swofty::log("[grid] spline grid off: this build does not resolve %s and %s", PLACE_FN, RESOLVE_FN);
    }
    if (specs.empty())
        return out;
    wanted = true;
    out.push_back({MIXIN, specs});
    return out;
}

static void box_grid_commit()
{
    if (!wanted || !hooks.gate.settle())
        return;
    const bool active_set = core_mixins_active(MIXIN);
    if (rules_armed)
        swofty::log("[grid] grid rules per box %s",
                    loader::install_state(active_set,
                                          "armed: a box's rules.grid re-ranks the weekend's qualifying classification",
                                          "did not install (see the [core] lines); every box keeps the game's grid"));
    if (spline_on.load(std::memory_order_acquire))
        swofty::log("[grid] spline grid %s",
                    loader::install_state(active_set,
                                          "armed: standing grids past 24 cars pack behind pole along the live track spline",
                                          "did not install (see the [core] lines); standing grids keep authored markers"));
}

static loader::FunctionSet box_grid_core_set{loader::CoreSetId::box_grid, box_grid_mixins, box_grid_commit};

}

// Video redirects per box (content.package videos, core/apply/content/box_videos.hpp). Every UI video opens through
// Ne_VideoPlayer_OpenFile(player, path, options, ...), which copies the C string path (adding videos/ when it is
// missing) into its own 0x104 buffer before Bink opens it. The wrap hands the game the redirected path while the
// session's box has a redirect for it; the string lives in a fixed buffer per thread until the next open on that
// thread, longer than the call that copies it. Off with SWOFTY_BOX_VIDEOS=0; installed only when a package names one.
namespace {

constexpr const char *VIDEO_MIXIN = "swofty_core.dll (video redirects per box)";
constexpr const char *OPEN_FN = "Ne_VideoPlayer_OpenFile";
constexpr int VIDEO_LOG_LINES = 16;
constexpr int TRACK_VIDEO_LOG_LINES = 64;

using Open_t = void(void *player, const char *path, void *options, uint8_t a, uint8_t b, uint8_t c);

struct VideoHooks : runtime::loader::HookSet<> {
    runtime::loader::Original<Open_t> open_file;
};

constinit VideoHooks video_hooks;
bool videos_wanted = false;
std::string video_box;
std::vector<swofty_core::apply::content::VideoRedirect> video_redirects;
std::atomic<bool> videos_on{false};
std::atomic<int> video_lines{0};
std::atomic<int> track_video_lines{0};
std::atomic<bool> track_videos_logged{false};
thread_local char video_path[0x100];

bool has_prefix_nocase(std::string_view s, std::string_view pre)
{
    if (s.size() < pre.size())
        return false;
    for (std::size_t i = 0; i < pre.size(); i++) {
        char c = s[i] >= 'A' && s[i] <= 'Z' ? char(s[i] - 'A' + 'a') : s[i];
        if (c != pre[i])
            return false;
    }
    return true;
}

void log_track_video(const char *path)
{
    std::string_view p = path;
    if (has_prefix_nocase(p, "videos/"))
        p.remove_prefix(7);
    if (!has_prefix_nocase(p, "track_map/") || track_video_lines.fetch_add(1, std::memory_order_relaxed) >= TRACK_VIDEO_LOG_LINES)
        return;
    bool added = has_prefix_nocase(p, "track_map/swofty/") || has_prefix_nocase(p, "track_map/26/swofty/");
    swofty::log("[videos] circuit intro opened: %s%s", path, added ? " (an added track's own)" : "");
}

void open_entry(void *player, const char *path, void *options, uint8_t a, uint8_t b, uint8_t c)
{
    const char *use = path;
    if (path && track_videos_logged.load(std::memory_order_relaxed))
        log_track_video(path);
    if (path && videos_on.load(std::memory_order_relaxed)) {
        std::optional<std::string> to;
        std::string box;
        {
            std::lock_guard<std::mutex> g(video_hooks.lock);
            to = swofty_core::apply::content::video_redirect(video_redirects, path);
            box = video_box;
        }
        if (to && to->size() < sizeof video_path) {
            memcpy(video_path, to->c_str(), to->size() + 1);
            use = video_path;
            if (video_lines.fetch_add(1, std::memory_order_relaxed) < VIDEO_LOG_LINES)
                swofty::log("[videos] box %s: %s -> %s", box.c_str(), path, video_path);
        }
    }
    video_hooks.open_file(player, use, options, a, b, c);
}

}

namespace runtime {

void box_videos_select(const std::string &box)
{
    std::lock_guard<std::mutex> g(video_hooks.lock);
    if (!videos_wanted || box == video_box)
        return;
    video_box = box;
    auto pick = swofty_core::apply::content::videos_for_box(box);
    video_redirects = std::move(pick.redirects);
    videos_on.store(!video_redirects.empty(), std::memory_order_relaxed);
    if (!box.empty())
        swofty::log("[videos] %s", pick.line.c_str());
}

static std::vector<CoreMixins> box_videos_mixins()
{
    std::vector<CoreMixins> out;
    if (video_hooks.gate.offered() || !code_ready())
        return out;
    bool redirects = swofty_core::apply::content::any_video_redirect();
    bool track_videos = swofty_core::apply::tracks::any_track_video();
    if (!redirects && !track_videos)
        return out;
    video_hooks.gate.offer();
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA("SWOFTY_BOX_VIDEOS", v, sizeof v);
    if (n && n < sizeof v && (!strcmp(v, "0") || !strcmp(v, "off"))) {
        swofty::log("[videos] video redirects per box off (SWOFTY_BOX_VIDEOS=%s)", v);
        return out;
    }
    if (!swofty::api->resolve(OPEN_FN)) {
        swofty::log("[videos] video redirects per box off: this build does not resolve %s", OPEN_FN);
        return out;
    }
    videos_wanted = true;
    track_videos_logged.store(track_videos, std::memory_order_relaxed);
    out.push_back({VIDEO_MIXIN, {{OPEN_FN, SWOFTY_MIXIN_WRAP, 100, (void *)&open_entry, video_hooks.open_file.slot()}}});
    return out;
}

static void box_videos_commit()
{
    if (!videos_wanted || !video_hooks.gate.settle())
        return;
    swofty::log("[videos] video redirects per box %s",
                loader::install_state(core_mixins_active(VIDEO_MIXIN),
                                      "armed: a box's content.package videos swap the paths Ne_VideoPlayer_OpenFile opens",
                                      "did not install (see the [core] lines); every box plays the stock videos"));
}

static loader::FunctionSet box_videos_core_set{loader::CoreSetId::box_videos, box_videos_mixins, box_videos_commit};

}
