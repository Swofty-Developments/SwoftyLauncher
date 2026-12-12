#include "core/capacity/pit_lane_logic.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/relocate.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/guards/guard.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include "core/guards/garage/pit_box_logic.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

// Pit box guard (re/db/globals.tsv site_Game_PitLane_BoxSlotRead, site_Game_PitLane_BoxPoseFalse).
//
// Game_PitLane_UpdateMovement keeps a car that sits in its garage aligned to its pit box through
// Game_PitLane_ProjectBoxPose(mgr, out, mtx, box, flags), where box is the +0xe0 of the car's pit lane record. The
// function caches one spline handle per box at [mgr + 0x7f8 + box * 8], with no bound on box. The cache has 24 slots:
// Game_PitLane_InitForSession (0x1434ca550) zeroes only +0x7f8..+0x8b7 and keeps tuning parameter handles from
// +0x8b8 ("box_entry_distance_multiplier" and others), and Game_Pitlane_ApplyVehicleResetState (0x1434c03c0) checks
// the box as signed <= 0x17 before its call. A box from 24 to 39 reads a tuning handle as its spline hint, and on a
// null one the miss path writes a spline handle there (0x1434c36a6); the box 99 reads into the per-car records at
// mgr + 0x938. A garage holds two cars; a third car (Classic Career seats more than two cars to a team) has no box,
// its +0xe0 is -1, and the read at 0x1434c3656 faults ("reading mgr + 0x800000000 + 0x7f0"). Garage crew guard
// (#613) already keeps that car out of the crew spawn; the pit lane then reaches it in the hold-in-garage states 10
// and 11 (Game_PitLane_UpdateMovement calls at 0x1434b9199 and 0x1434b92c6, through 0x1434be460).
//
// At site_Game_PitLane_BoxSlotRead the guard looks at the box (edi). A box of 24 or more sends the function to its
// shared epilogue with edi = 2, the value its own failed projection leaves there, so it returns false having written
// nothing and the caller leaves the car where it is. Once the pit manager plan applied (capacity/plans_pit.hpp), the
// seats 24 to VEHICLES - 1 of a grown manager have slots in its box splines extension: for those the guard does what
// the two instructions of its window do (mov r14d, edi; mov r8, [rbx + r14*8 + 0x7f8]) with an r14 that addresses the
// extension slot, and resumes after them, so the store back after a miss (0x1434c36a6) lands in the same slot. edi
// keeps the seat for the call that takes it (0x1434c366b).
//
// SWOFTY_PIT_BOX_GUARD=0 turns it off.
//
// Race tyre change rule (content.package 1.5 rules.race_tyre_change, apply/content/race_fuel.hpp): a wrap on
// Car_Tyre_ChangeToNextCompound skips the pit stop's tyre change (flag 1) in a race while the pressed box keeps its
// tyres; it returns the 0 the function always returns. Installed always (a pass-through without the rule).
// SWOFTY_RACE_TYRE_RULE=0 turns it off.

//
// Box 13 redirect (the 13th team of a 26-car grid, a PitBox13 object): Game_PitLane_UpdateMovement and
// Game_PitLane_MoveDownSpline resolve box 12 from the safety car's placement slot (type 7, slot 0), so the 13th
// team's cars stop on the safety car's spot while its crew stands at PitBox13 (type 8, slot 12). A wrap on both
// functions puts PitBox13's placement into the safety car's slot for the call and restores it after. Once the pit
// manager plan has applied, box 12 resolves from PitBox13's own placement and the safety car has its own box
// (capacity/plans_pit.hpp), so the redirect stands down. SWOFTY_PIT_BOX_13=0 turns it off.
//
// Census sources (lanes/COMMON.md "Shared mechanisms" item 8 in the GT3 repo): while SWOFTY_FIELD_CENSUS is set, the
// same wrap on Game_PitLane_UpdateMovement publishes the pit lane manager (its first argument) as pit.mgr and the pit
// lane system it points to (+0xae8) as pit.sys, and the system's VehicleHelperSystem (+0x298) as vhs, so the census
// can watch these heap objects. Session init publishes all three before the first movement tick, so a load that
// fails before movement still produces a census. SWOFTY_PIT_NATIVE_IDS=1 also logs the native IDs seen by the pit
// lane and how many exceed its stock pair capacity. Both probes are read-only.

namespace swofty_core::hooks {
bool race_tyres_keep(uintptr_t tyre_component, bool pit_stop_call);
}

namespace {

constexpr const char *MIXIN = "swofty_core.dll (pit box guard)";
constexpr const char *READ = "site_Game_PitLane_BoxSlotRead";
constexpr const char *FALSE_ = "site_Game_PitLane_BoxPoseFalse";
constexpr uintptr_t PROJECTION_FAILED = 2;

namespace guards = swofty_core::guards;
namespace pb = runtime::pit_box;

uintptr_t pose_false = 0;
uintptr_t read_resume = 0;
std::atomic<bool> spline_logged{false};
pb::Seen seen{"repairs"};

constexpr const char *BOX13_MIXIN = "swofty_core.dll (pit box 13)";
constexpr const char *UPDATE_MOVEMENT = "Game_PitLane_UpdateMovement";
constexpr const char *MOVE_DOWN_SPLINE = "Game_PitLane_MoveDownSpline";
using InitForSessionFn = void(void *sys);
using UpdateMovementFn = void(void *mgr, float dt);
using MoveDownSplineFn = void(void *pitlane, uint8_t car, void *teleport_req, bool alt_spline, float dt, bool p6, bool blend,
                              bool p8, bool p9);
InitForSessionFn *orig_init_for_session = nullptr;
UpdateMovementFn *orig_update_movement = nullptr;
MoveDownSplineFn *orig_move_down = nullptr;
thread_local int box13_depth = 0;
std::atomic<bool> box13_logged{false};
bool box13_on = false;
bool census_on = false;
bool census_at_init = false;
bool native_ids_at_init = false;
namespace pit = swofty_core::capacity::pit;
constexpr uintptr_t MGR_SYSTEM = pit::MANAGER_SYSTEM;
constexpr uintptr_t SYSTEM_MANAGER = 0x48;
constexpr uintptr_t SYSTEM_HELPER = 0x298;
constexpr uintptr_t SYSTEM_VEHICLE_LIST = 0x2a8;
constexpr uintptr_t LIST_BEGIN = 0x28, LIST_END = 0x30, LIST_STRIDE = 0x10;
constexpr uintptr_t CAR_ID_OWNER = 0x58, NATIVE_ID = 0xe8;
constexpr uintptr_t MAX_VEHICLE_LIST_ENTRIES = 256;
constexpr const char *CENSUS_MIXIN = "swofty_core.dll (pit lane census sources)";
constexpr const char *CENSUS_LOAD_MIXIN = "swofty_core.dll (pit lane census at session init)";
constexpr const char *INIT_FOR_SESSION = "Game_PitLane_InitForSession";
constexpr const char *MANAGER_TRACE_MIXIN = "swofty_core.dll (pit manager assignment trace)";
constexpr const char *ASSIGN_GARAGES = "Game_PitLane_AssignGarageIndices";
constexpr uintptr_t MANAGER_VEHICLE_LIST = 0xb00, MANAGER_SAFETY_LIST = 0xb38;
constexpr uintptr_t SAFETY_BEGIN = 0x30, SAFETY_END = 0x38, SAFETY_STRIDE = 8;
constexpr uintptr_t RECORD_GARAGE = 0xe0;
using AssignGaragesFn = void(void *mgr);
AssignGaragesFn *orig_assign_garages = nullptr;
std::atomic<unsigned> assignment_samples{0};

void publish_system(void *sys)
{
    if (!sys)
        return;
    runtime::field_census::publish("pit.sys", sys);
    auto *y = static_cast<uint8_t *>(sys);
    void *helper = nullptr;
    if (swofty::mem::readable(y + SYSTEM_HELPER, sizeof helper))
        std::memcpy(&helper, y + SYSTEM_HELPER, sizeof helper);
    if (helper)
        runtime::field_census::publish("vhs", helper);
}

void publish_owners(void *mgr)
{
    if (!census_on || !mgr)
        return;
    runtime::field_census::publish("pit.mgr", mgr);
    auto *m = static_cast<uint8_t *>(mgr);
    void *sys = nullptr;
    if (swofty::mem::readable(m + MGR_SYSTEM, sizeof sys))
        std::memcpy(&sys, m + MGR_SYSTEM, sizeof sys);
    publish_system(sys);
}

template <class T> bool read_field(uintptr_t owner, uintptr_t offset, T &value)
{
    return owner && offset <= UINTPTR_MAX - owner && swofty::mem::read(owner + offset, value);
}

struct NativeIds {
    unsigned entries = 0;
    unsigned decoded = 0;
    unsigned overflow = 0;
    int highest = -1;
    uint64_t mask = 0;
    bool valid = false;
};

NativeIds read_native_ids(uintptr_t list, uintptr_t begin_at, uintptr_t end_at, uintptr_t stride)
{
    uintptr_t begin = 0, end = 0;
    if (!read_field(list, begin_at, begin) || !read_field(list, end_at, end) || end < begin || (end - begin) % stride != 0 ||
        end - begin > MAX_VEHICLE_LIST_ENTRIES * stride || (!begin && end))
        return {};
    NativeIds result;
    result.valid = true;
    result.entries = static_cast<unsigned>((end - begin) / stride);
    constexpr unsigned stock = swofty_core::capacity::pit_lane::STOCK_RECORDS;
    for (uintptr_t entry = begin; entry < end; entry += stride) {
        uintptr_t car = 0, id_owner = 0;
        uint8_t id = 0;
        if (!read_field(entry, 0, car) || !read_field(car, CAR_ID_OWNER, id_owner) || !read_field(id_owner, NATIVE_ID, id))
            continue;
        result.decoded++;
        if (id >= stock)
            result.overflow++;
        if (id < 64)
            result.mask |= uint64_t{1} << id;
        if (id > result.highest)
            result.highest = id;
    }
    return result;
}

NativeIds system_native_ids(uintptr_t sys)
{
    // Same owner and vehicle-list walk as the native session init (V230018, re/db/verify.tsv).
    uintptr_t list = 0;
    return read_field(sys, SYSTEM_VEHICLE_LIST, list) ? read_native_ids(list, LIST_BEGIN, LIST_END, LIST_STRIDE) : NativeIds{};
}

void observe_native_ids(uintptr_t sys, uintptr_t mgr)
{
    const auto ids = system_native_ids(sys);
    if (!ids.valid) {
        swofty::log("[pit] native IDs: session init refused an unreadable or invalid vehicle list (system %p, manager %p)",
                    reinterpret_cast<void *>(sys), reinterpret_cast<void *>(mgr));
        return;
    }
    swofty::log("[pit] native IDs: session init: %u entry(s), %u decoded, %u refused, max ID %d, %u at or above stock "
                "pair capacity %u (system %p, manager %p)",
                ids.entries, ids.decoded, ids.entries - ids.decoded, ids.highest, ids.overflow, pit::STOCK_VEHICLES,
                reinterpret_cast<void *>(sys), reinterpret_cast<void *>(mgr));
}

struct ManagerAssignmentLists {
    NativeIds link;
    NativeIds safety;
};

ManagerAssignmentLists inspect_manager_lists(uintptr_t mgr)
{
    // Game_PitLane_AssignGarageIndices V100002: the link loop iterates by normal vector count, while the safety
    // loop indexes the manager by the actual native ID read from each entry in its own pointer vector.
    uintptr_t link = 0, safety = 0;
    read_field(mgr, MANAGER_VEHICLE_LIST, link);
    read_field(mgr, MANAGER_SAFETY_LIST, safety);
    return {read_native_ids(link, LIST_BEGIN, LIST_END, LIST_STRIDE),
            read_native_ids(safety, SAFETY_BEGIN, SAFETY_END, SAFETY_STRIDE)};
}

void log_manager_aliases(unsigned sample, const char *phase, uintptr_t mgr, const ManagerAssignmentLists &lists)
{
    unsigned shown = 0;
    for (unsigned id = pit::STOCK_VEHICLES; id < 64 && shown < 6; ++id) {
        const bool link = lists.link.valid && id < lists.link.entries;
        const bool safety = lists.safety.valid && (lists.safety.mask & (uint64_t{1} << id)) != 0;
        if (!link && !safety)
            continue;
        if (swofty_core::capacity::applied(pit::manager_plan)) {
            const auto pair = reinterpret_cast<uintptr_t>(swofty_core::capacity::ext::slot(pit::manager_plan, 0, mgr, id));
            uintptr_t record = 0;
            uint32_t garage = 0;
            const bool record_ok = pair && read_field(pair, 8, record);
            const bool garage_ok = record_ok && record && read_field(record, RECORD_GARAGE, garage);
            swofty::log("[pit] manager assign #%u %s: high ID %u link %d safety %d reads extension pair +0x%llx: record %p "
                        "(readable %d), +0xe0 0x%x (readable %d)",
                        sample, phase, id, link, safety, (unsigned long long)(pair ? pair - mgr : 0),
                        reinterpret_cast<void *>(record), record_ok, garage, garage_ok);
            ++shown;
            continue;
        }
        const auto offset = pit::stock_manager_header_alias(id);
        if (!offset)
            break;
        uintptr_t alias = 0, first = 0;
        uint32_t garage = 0;
        const bool slot_ok = read_field(mgr, offset, alias);
        const bool first_ok = slot_ok && read_field(alias, 0, first);
        const bool garage_ok = slot_ok && read_field(alias, RECORD_GARAGE, garage);
        swofty::log("[pit] manager assign #%u %s: high ID %u link %d safety %d would read header +0x%x alias %p "
                    "(readable %d); target first word %p (readable %d), +0xe0 0x%x (readable %d)",
                    sample, phase, id, link, safety, offset, reinterpret_cast<void *>(alias), slot_ok,
                    reinterpret_cast<void *>(first), first_ok, garage, garage_ok);
        ++shown;
    }
}

void assign_garages_entry(void *mgr)
{
    const auto sample = assignment_samples.fetch_add(1, std::memory_order_relaxed) + 1;
    if (sample > 6)
        return orig_assign_garages(mgr);
    const auto manager = reinterpret_cast<uintptr_t>(mgr);
    uintptr_t system = 0, back = 0;
    const bool linked = read_field(manager, MGR_SYSTEM, system) && read_field(system, SYSTEM_MANAGER, back) && back == manager;
    const auto ids = linked ? system_native_ids(system) : NativeIds{};
    swofty::log("[pit] manager assign #%u enter: mgr %p sys %p linked %d list valid %d decoded %u/%u highest %d "
                "above stock %u",
                sample, mgr, reinterpret_cast<void *>(system), linked, ids.valid, ids.decoded, ids.entries, ids.highest,
                ids.overflow);
    const auto lists = linked ? inspect_manager_lists(manager) : ManagerAssignmentLists{};
    swofty::log("[pit] manager assign #%u inputs: link vector valid %d entries %u; safety vector valid %d decoded %u/%u max %d",
                sample, lists.link.valid, lists.link.entries, lists.safety.valid, lists.safety.decoded, lists.safety.entries,
                lists.safety.highest);
    log_manager_aliases(sample, "before", manager, lists);
    orig_assign_garages(mgr);
    uintptr_t system_after = 0;
    const bool same = linked && read_field(manager, MGR_SYSTEM, system_after) && system_after == system &&
                      read_field(system, SYSTEM_MANAGER, back) && back == manager;
    swofty::log("[pit] manager assign #%u returned: manager back-pointer still matches %d", sample, same);
    if (same)
        log_manager_aliases(sample, "after", manager, lists);
}

void init_for_session_entry(void *sys)
{
    const auto owner = reinterpret_cast<uintptr_t>(sys);
    uintptr_t mgr = 0;
    read_field(owner, SYSTEM_MANAGER, mgr);
    if (native_ids_at_init)
        observe_native_ids(owner, mgr);
    if (census_at_init) {
        publish_system(sys);
        if (mgr)
            runtime::field_census::publish("pit.mgr", reinterpret_cast<void *>(mgr));
    }
    orig_init_for_session(sys);
}

bool box13_engage(void *mgr, pb::Redirect &r)
{
    if (!box13_on || !mgr || box13_depth > 0 || swofty_core::capacity::applied(pit::manager_plan))
        return false;
    auto *m = static_cast<uint8_t *>(mgr);
    if (!swofty::mem::readable(m + pb::PLACEMENT_OFFSET, sizeof(void *)))
        return false;
    auto *placement = *reinterpret_cast<uint8_t **>(m + pb::PLACEMENT_OFFSET);
    if (!placement || !swofty::mem::readable(placement + pb::SAFETY_CAR_SLOT, sizeof(uint64_t)) ||
        !swofty::mem::readable(placement + pb::BOX_13_SLOT, sizeof(uint64_t)))
        return false;
    if (!r.engage(reinterpret_cast<uint64_t *>(placement + pb::SAFETY_CAR_SLOT),
                  reinterpret_cast<uint64_t *>(placement + pb::BOX_13_SLOT)))
        return false;
    box13_depth++;
    if (!box13_logged.exchange(true))
        swofty::log("[pit] box 13: the pit lane resolves box 12 from PitBox13's placement instead of the safety car's spot");
    return true;
}

void update_movement_entry(void *mgr, float dt)
{
    publish_owners(mgr);
    pb::Redirect r;
    bool on = box13_engage(mgr, r);
    orig_update_movement(mgr, dt);
    if (on) {
        r.release();
        box13_depth--;
    }
}

void move_down_entry(void *pitlane, uint8_t car, void *teleport_req, bool alt_spline, float dt, bool p6, bool blend, bool p8,
                     bool p9)
{
    pb::Redirect r;
    bool on = box13_engage(pitlane, r);
    orig_move_down(pitlane, car, teleport_req, alt_spline, dt, p6, blend, p8, p9);
    if (on) {
        r.release();
        box13_depth--;
    }
}

constexpr const char *TYRE_MIXIN = "swofty_core.dll (race tyre change rule)";
constexpr const char *TYRE_CHANGE = "Car_Tyre_ChangeToNextCompound";
using ChangeFn = uint64_t(void *tyre_component, char pit_stop);
ChangeFn *orig_change = nullptr;

uint64_t change_entry(void *tyre_component, char pit_stop)
{
    if (tyre_component && swofty_core::hooks::race_tyres_keep(reinterpret_cast<uintptr_t>(tyre_component), pit_stop != 0))
        return 0;
    return orig_change(tyre_component, pit_stop);
}

void box_read(SwoftyContext *c)
{
    uint32_t box = uint32_t(c->rdi);
    if (pb::box_usable(box))
        return;
    uint64_t index = 0;
    if (const uint64_t slot = read_resume ? pit::spline_slot(c->rbx, box) : 0; slot && pb::spline_index(c->rbx, slot, index)) {
        if (!spline_logged.exchange(true, std::memory_order_relaxed))
            swofty::log("[pit] guard: seat %u's spline slot is in the pit manager's box splines extension (seats %u to %u)", box,
                        pb::BOX_SLOTS, swofty_core::capacity::VEHICLES - 1);
        c->r14 = index;
        c->r8 = *reinterpret_cast<const uint64_t *>(slot);
        c->rip = read_resume;
        return;
    }
    if (auto line = seen.note(box))
        swofty::log("[pit] guard: a car in the garage has pit box %d, which has no spline slot; it is not aligned%s",
                    int32_t(box), line.tail);
    c->rdi = PROJECTION_FAILED;
    c->rip = pose_false;
}

// Two guards in one core set: the race tyre change rule, then the box guard. The rule stays on when the box guard is
// turned off.
class PitBoxGuard final : public guards::Guard {
public:
    PitBoxGuard() : Guard(guards::CoreSetId::pit_box) {}

private:
    void build(std::vector<runtime::CoreMixins> &out) override
    {
        char tv[16] = {};
        if (guards::env_off("SWOFTY_RACE_TYRE_RULE", tv))
            swofty::log("[pit] race tyre change rule off (SWOFTY_RACE_TYRE_RULE=%s)", tv);
        else if (!swofty::api->resolve(TYRE_CHANGE))
            swofty::log("[pit] race tyre change rule off: this build does not resolve %s", TYRE_CHANGE);
        else
            out.push_back({TYRE_MIXIN, {{TYRE_CHANGE, SWOFTY_MIXIN_WRAP, 100, (void *)&change_entry, (void **)&orig_change}}});
        char b13[16] = {};
        if (guards::env_off("SWOFTY_PIT_BOX_13", b13))
            swofty::log("[pit] box 13 redirect off (SWOFTY_PIT_BOX_13=%s)", b13);
        else if (!swofty::api->resolve(UPDATE_MOVEMENT) || !swofty::api->resolve(MOVE_DOWN_SPLINE))
            swofty::log("[pit] box 13 redirect off: this build does not resolve %s and %s", UPDATE_MOVEMENT, MOVE_DOWN_SPLINE);
        else {
            box13_on = true;
            out.push_back(
                {BOX13_MIXIN,
                 {{UPDATE_MOVEMENT, SWOFTY_MIXIN_WRAP, 100, (void *)&update_movement_entry, (void **)&orig_update_movement},
                  {MOVE_DOWN_SPLINE, SWOFTY_MIXIN_WRAP, 100, (void *)&move_down_entry, (void **)&orig_move_down}}});
        }
        census_at_init = runtime::field_census::requested();
        char native_ids[2] = {};
        native_ids_at_init =
            GetEnvironmentVariableA("SWOFTY_PIT_NATIVE_IDS", native_ids, sizeof native_ids) == 1 && native_ids[0] == '1';
        char manager_trace[2] = {};
        if (GetEnvironmentVariableA("SWOFTY_PIT_MANAGER_TRACE", manager_trace, sizeof manager_trace) == 1 &&
            manager_trace[0] == '1') {
            if (swofty::api->resolve(ASSIGN_GARAGES))
                out.push_back(
                    {MANAGER_TRACE_MIXIN,
                     {{ASSIGN_GARAGES, SWOFTY_MIXIN_WRAP, 100, (void *)&assign_garages_entry, (void **)&orig_assign_garages}}});
            else
                swofty::log("[pit] manager assign trace unavailable: %s did not resolve", ASSIGN_GARAGES);
        }
        if (census_at_init || native_ids_at_init) {
            if (swofty::api->resolve(INIT_FOR_SESSION))
                out.push_back({CENSUS_LOAD_MIXIN,
                               {{INIT_FOR_SESSION, SWOFTY_MIXIN_WRAP, 100, (void *)&init_for_session_entry,
                                 (void **)&orig_init_for_session}}});
            else
                swofty::log("[pit] session init observation unavailable: %s did not resolve", INIT_FOR_SESSION);
        }
        census_on = census_at_init && swofty::api->resolve(UPDATE_MOVEMENT);
        if (census_on && !box13_on)
            out.push_back(
                {CENSUS_MIXIN,
                 {{UPDATE_MOVEMENT, SWOFTY_MIXIN_WRAP, 100, (void *)&update_movement_entry, (void **)&orig_update_movement}}});
        char v[16] = {};
        if (guards::env_off("SWOFTY_PIT_BOX_GUARD", v)) {
            swofty::log("[pit] box guard off (SWOFTY_PIT_BOX_GUARD=%s)", v);
            return;
        }
        pose_false = swofty::api->resolve(FALSE_);
        const uintptr_t read = swofty::api->resolve(READ);
        if (!pose_false || !read) {
            pose_false = 0;
            swofty::log("[pit] box guard off: needs %s and %s, which this build does not resolve", READ, FALSE_);
            return;
        }
        read_resume =
            swofty::mem::readable(read, sizeof pb::BOX_READ_WINDOW) &&
                    std::memcmp(reinterpret_cast<const void *>(read), pb::BOX_READ_WINDOW, sizeof pb::BOX_READ_WINDOW) == 0
                ? read + sizeof pb::BOX_READ_WINDOW
                : 0;
        if (!read_resume)
            swofty::log("[pit] box guard: %s is not the two instructions it expects, so seats 24 and up are refused even "
                        "with the pit manager's box splines extension",
                        READ);
        out.push_back({MIXIN, {{READ, SWOFTY_MIXIN_SITE, 100, (void *)&box_read, nullptr}}});
    }

    void settle() override
    {
        if (offered_set(TYRE_MIXIN))
            swofty::log("[pit] race tyre change rule %s",
                        guards::install_state(runtime::core_mixins_active(TYRE_MIXIN),
                                              "armed: a box with race_tyre_change false keeps its tyres at race stops"));
        if (offered_set(CENSUS_MIXIN) || (census_on && offered_set(BOX13_MIXIN)))
            swofty::log("[pit] census sources %s",
                        guards::install_state(runtime::core_mixins_active(box13_on ? BOX13_MIXIN : CENSUS_MIXIN),
                                              "armed: pit.mgr, pit.sys and vhs are published during movement"));
        if (offered_set(CENSUS_LOAD_MIXIN))
            swofty::log("[pit] session init observation %s",
                        guards::install_state(runtime::core_mixins_active(CENSUS_LOAD_MIXIN),
                                              "armed: pit owner and native vehicle observations"));
        if (offered_set(MANAGER_TRACE_MIXIN))
            swofty::log("[pit] manager assign trace %s",
                        guards::install_state(runtime::core_mixins_active(MANAGER_TRACE_MIXIN),
                                              "armed: read-only stock manager assignment observations"));
        if (offered_set(BOX13_MIXIN))
            swofty::log("[pit] box 13 redirect %s",
                        guards::install_state(runtime::core_mixins_active(BOX13_MIXIN),
                                              "armed: box 12 of a grid with a PitBox13 resolves to PitBox13"));
        if (!offered_set(MIXIN))
            return;
        swofty::log("[pit] box guard %s", guards::install_state(runtime::core_mixins_active(MIXIN),
                                                                "armed: a garage car without a pit box is left where it is"));
    }
};

PitBoxGuard guard;

}
