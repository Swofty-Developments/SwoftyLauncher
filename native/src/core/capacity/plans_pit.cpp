#include "core/capacity/wide_plan.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_pit.hpp"

#include "core/capacity/cache_plan.hpp"
#include "core/capacity/plans_vehicle_helper.hpp"
#include "core/capacity/pit_system_pairs.hpp"
#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <safetyhook.hpp>
#include <windows.h>

#include <array>
#include <atomic>
#include <cstdio>
#include <iterator>
#include <span>

// The pit lane's capacity plans (plans_pit.hpp).
//
// The system plan keeps the 27 stock {allocator, car state} pairs at +0x60 where they are and puts the pairs of vehicles
// 27 to VEHICLES - 1 past the system's stock 0x320 bytes (+0x320..+0x570, pit_system_pairs.hpp). Its rows come from
// re/db/relocations/pit_system.tsv: the system's allocation size, the car state reads of the Game_PitLane_*
// functions, [sys + (id << 4) + 0x68], and the step of the pit lane state count walk in Game_PitLane_UpdateLimitZones,
// which runs over the whole vehicle list from the car state of pair 0 (Extension::step_at 8). The same walk in the
// system's per-frame tick, Game_PitLaneSystem_VSlot31, has no function binding, so its step is an exact image row on
// the two builds the plan applies to. The ready hook follows the allocation in Game_GameConfig_AddAllSystems, checked
// against the call to Game_PitLane_Ctor after it, and zeroes the extension; the constructor hook (pit_lane.cpp) then
// makes the car states of vehicles 27 and up through the allocator of the stock ones, and the release hook frees them.
// Its finish ports three .data1 bodies that read car states from the pairs (ports_pit_system.inc): the check of the box
// next to a car leaving its own, Game_PitLane_IsBoxSafeToCross, which stock looks only at boxes up to 11 and cars up to
// id 26 and the port lets check every team box; the pit lane's message 0x26 handler, which reads the car state of any
// vehicle the manager plan's raised bounds pass it; and the garage crew event poster's logged car state. Their pair
// reads index the pair extension.
//
// The manager plan keeps the 27 stock {allocator, vehicle record} pairs at +0x930 where they are and puts the pairs of
// vehicles 27 to VEHICLES - 1 in an extension past the manager's stock 0xca0 bytes (extension_logic.hpp). Its rows come
// from re/db/relocations/pit_manager.tsv: the manager's allocation size, the loops of
// Game_PitLane_AssignGarageIndices that read a record for every vehicle with no 27 bound, which stock read the
// manager's own members past the pairs (+0xae8 for vehicle 27) and write through them, its record loop, which now
// makes a record for every vehicle id (pit_lane.cpp frees the extension's records at release), and the record reads
// [mgr + (id << 4) + 0x938] of the Game_PitLane_* functions, so one called for vehicle 27 or up reads its own record.
// The ready hook follows the allocation in Game_PitLane_Ctor (the manager is built inline there) and zeroes the
// extension.
//
// The manager plan also moves the boxes past the stock 13 (lanes/sixty-pit.md): the box records at +0x40 and the box
// spline handles at +0x790 get extensions for boxes 13 and up, and the safety car's box (99 in a car's record, 12 in
// every box read) becomes SAFETY_CAR_BOX, so box 12 is the 13th team's like any other. Its rows are the record and
// handle accesses of the Game_PitLane_* functions, UpdateMovement's box loop (its walk, its count of 13 boxes and its
// stores of each box's distance) and the safety car box compares and loads, among them those of the protected
// functions that have no binding (image rows). The rows leave the garage state words alone: the stores that index them
// keep the safety car's slot 12 (the words have no indexed reader, and the garage state guard matches those bytes).
// Its finish ports the two box bodies in .data1 (ports_pit_manager.inc), calls the box writer for boxes 13 up to the
// safety car's after UpdateMovement's unrolled calls for boxes 0..12, and zeroes the extension's handles and spline
// slots where Game_PitLane_InitForSession zeroes the stock ones. Game_PitLane_ProjectBoxPose caches a zone key per seat
// at +0x7f8 (24 seats); seats 24 and up have their slots in the box splines extension, which the pit box guard
// (guards/garage/pit_box.cpp) hands the function through spline_slot instead of refusing those seats, and
// Game_Pitlane_ApplyVehicleResetState's seat bound (0x17) goes to VEHICLES - 1. It also ports the two .data1 bodies of
// Game_PitLane_SetInitialStatuses that give the safety car its status 4 only up to id 26, so the safety car gets it at
// any id (at 28 cars it is id 28). That step is optional: when those two ports do not check out it is logged and the rest
// of the plan stays.
//
// The manager plan also lets the Game_PitLane_* functions run for vehicles 27 and up: their `cmp id, 0x1a` (0x1b)
// bounds go to VEHICLES - 1 (VEHICLES), UpdateMovement's three walks over the records step into the extension at the
// stock end and end at the extension's end (ext_step, ext_end), and the remaining record and car state reads of the
// cluster are rows. Four slots are computed with a register that holds the id << 4 and another that holds the table,
// which no row can take, so finish hooks move them for ids 27 and up: UpdateMovement's record slot (+0x467) and car
// state slots (+0x2846, +0x29ad) and Game_PitLane_IsReleaseBlockedBy's record slot of the other car (+0x766). Two more
// do for the extension's records what the game does for the stock 27: Game_PitLane_AssignGarageIndices stores
// 0x7fffffff to each record's +0xe0 before it gives the box of each car on the grid, and UpdateMovement calls
// Game_PitLane_UpdateSpeedLimiterState for ids 0..26 unrolled. The bounds let UpdateMovement read the VehicleHelperSystem
// cache for every id, so the plan applies only after the helper plan did. One bound, the one before UpdateMovement's
// 1 << id into the AiManager's masks, belongs to a plan of its own that applies only after the ai masks plan made those
// 64-bit (pit manager masks, re/db/relocations/pit_manager_masks.tsv).
//
// Each plan applies only when its switch is 1 (SWOFTY_CAP_PIT_SYSTEM, SWOFTY_CAP_PIT_MANAGER), on the Steam 1.0.145
// build and the KB build its rows were checked on, and once its hooks went on.

namespace swofty_core::capacity::pit {

namespace cap = swofty_core::capacity;

#include "core/capacity/plans_pit_system.inc"

#include "core/capacity/plans_pit_manager.inc"

#include "core/capacity/plans_pit_manager_masks.inc"

constexpr cap::FnAt TICK_COUNT_STEP[] = {{cap::Build::kb, 0x34cd414, "48 83 c2 10"},
                                         {cap::Build::steam_1_0_145, 0x34cf9a4, "48 83 c2 10"}};
static_assert(cap::fn_table_ok(TICK_COUNT_STEP));

constexpr cap::Accessor SYSTEM_IMAGE_ACCESSORS[] = {
    {.site = "Game_PitLaneSystem_VSlot31+0x64",
     .field = cap::Field::ext_step,
     .old_value = PAIR,
     .fn = {"<image>", TICK_COUNT_STEP}},
};

constexpr auto SYSTEM_ALL_ACCESSORS = cap::cache_plan::join(SYSTEM_ACCESSORS, SYSTEM_IMAGE_ACCESSORS);

namespace {

using cap::Build;
using cap::FnAt;
using cap::FnSite;
using port::Port;
using port::PortImm;
using port::PortSet;

#include "core/capacity/ports_pit_manager.inc"
#include "core/capacity/ports_pit_system.inc"

constexpr size_t SYSTEM_PAIRS_X = 0;

// The hooks of the manager plan's finish, exact image sites: after Game_PitLane_UpdateMovement's unrolled writer calls
// for boxes 0..12 (UpdateMovement +0x3a5b, vmovaps xmm7, [rsi + 0x40], rsi the manager), and at the first of
// Game_PitLane_InitForSession's stores that zero the box handles and the spline cache (+0x13b, vmovaps [rdi + 0x7a0],
// xmm0, rdi the manager).
constexpr uint32_t WRITERS_DONE_KB = 0x34bbe3b, WRITERS_DONE_STEAM = 0x34be3bb;
constexpr uint32_t HANDLES_ZEROED_KB = 0x34ca68b, HANDLES_ZEROED_STEAM = 0x34ccc0b;
constexpr FnAt WRITERS_DONE[] = {{Build::kb, WRITERS_DONE_KB, "c5 f8 28 7e 40"},
                                 {Build::steam_1_0_145, WRITERS_DONE_STEAM, "c5 f8 28 7e 40"}};
constexpr FnAt HANDLES_ZEROED[] = {{Build::kb, HANDLES_ZEROED_KB, "c5 f8 29 87 a0 07 00 00"},
                                   {Build::steam_1_0_145, HANDLES_ZEROED_STEAM, "c5 f8 29 87 a0 07 00 00"}};
static_assert(cap::fn_table_ok(WRITERS_DONE) && cap::fn_table_ok(HANDLES_ZEROED));
constexpr FnSite WRITERS_DONE_SITE{"<image>", WRITERS_DONE};
constexpr FnSite HANDLES_ZEROED_SITE{"<image>", HANDLES_ZEROED};

// The slot hooks and the two that copy the game's work for the stock records (re/db/relocations/pit_manager.tsv hook
// rows): UpdateMovement +0x467 (mov [rsp + 0x60], rcx after rcx = mgr + 0x930 + (id << 4) + 8, r8 = id << 4),
// +0x2846 and +0x29ad (add rax, 0x68 after rax = sys + (id << 4), rbx the system), IsReleaseBlockedBy +0x766 (add rax, 8
// after rax = r10 + r13, r10 = other << 4, r13 = mgr + 0x930), AssignGarageIndices +0x770 (mov rcx, [rsi + 0xb70]
// after the last +0xe0 store) and UpdateMovement +0x3876 (mov rcx, rsi; mov dl, 0x1a before the last speed limiter
// call).
constexpr uint32_t RECORD_SLOT_KB = 0x34b8847, RECORD_SLOT_STEAM = 0x34badc7;
constexpr uint32_t PAIR_SLOT_KB = 0x34bac26, PAIR_SLOT_STEAM = 0x34bd1a6;
constexpr uint32_t PAIR_SLOT_2_KB = 0x34bad8d, PAIR_SLOT_2_STEAM = 0x34bd30d;
constexpr uint32_t OTHER_RECORD_KB = 0x34c4c76, OTHER_RECORD_STEAM = 0x34c71f6;
constexpr uint32_t RECORDS_RESET_KB = 0x34b5880, RECORDS_RESET_STEAM = 0x34b7e00;
constexpr uint32_t LIMITERS_KB = 0x34bbc56, LIMITERS_STEAM = 0x34be1d6;
constexpr FnAt RECORD_SLOT[] = {{Build::kb, RECORD_SLOT_KB, "48 89 4c 24 60"},
                                {Build::steam_1_0_145, RECORD_SLOT_STEAM, "48 89 4c 24 60"}};
constexpr FnAt PAIR_SLOT[] = {{Build::kb, PAIR_SLOT_KB, "48 83 c0 68"}, {Build::steam_1_0_145, PAIR_SLOT_STEAM, "48 83 c0 68"}};
constexpr FnAt PAIR_SLOT_2[] = {{Build::kb, PAIR_SLOT_2_KB, "48 83 c0 68"},
                                {Build::steam_1_0_145, PAIR_SLOT_2_STEAM, "48 83 c0 68"}};
constexpr FnAt OTHER_RECORD[] = {{Build::kb, OTHER_RECORD_KB, "48 83 c0 08"},
                                 {Build::steam_1_0_145, OTHER_RECORD_STEAM, "48 83 c0 08"}};
constexpr FnAt RECORDS_RESET[] = {{Build::kb, RECORDS_RESET_KB, "48 8b 8e 70 0b 00 00"},
                                  {Build::steam_1_0_145, RECORDS_RESET_STEAM, "48 8b 8e 70 0b 00 00"}};
constexpr FnAt LIMITERS[] = {{Build::kb, LIMITERS_KB, "48 89 f1 b2 1a"},
                             {Build::steam_1_0_145, LIMITERS_STEAM, "48 89 f1 b2 1a"}};
static_assert(cap::fn_table_ok(RECORD_SLOT) && cap::fn_table_ok(PAIR_SLOT) && cap::fn_table_ok(PAIR_SLOT_2) &&
              cap::fn_table_ok(OTHER_RECORD) && cap::fn_table_ok(RECORDS_RESET) && cap::fn_table_ok(LIMITERS));
constexpr FnSite RECORD_SLOT_SITE{"<image>", RECORD_SLOT};
constexpr FnSite PAIR_SLOT_SITE{"<image>", PAIR_SLOT};
constexpr FnSite PAIR_SLOT_2_SITE{"<image>", PAIR_SLOT_2};
constexpr FnSite OTHER_RECORD_SITE{"<image>", OTHER_RECORD};
constexpr FnSite RECORDS_RESET_SITE{"<image>", RECORDS_RESET};
constexpr FnSite LIMITERS_SITE{"<image>", LIMITERS};
constexpr uint32_t LIMITER_CALL = 5;
constexpr uint8_t CALL_REL32 = 0xe8;

bool switched_on(const char *name)
{
    if (!wide_plan::asked("pit lane", name))
        return false;
    runtime::build_proof::Build b = runtime::running_build();
    if (b == runtime::build_proof::Build::steam_1_0_145 || b == runtime::build_proof::Build::kb)
        return true;
    swofty::log("[cap] pit lane: this game build is not supported, so the %s plan is refused", name);
    return false;
}

bool prepare_system()
{
    if (!switched_on("SWOFTY_CAP_PIT_SYSTEM"))
        return false;
    if (!system_hooks_ready()) {
        swofty::log("[cap] pit system: its constructor, crew ready and release hooks are not in place");
        return false;
    }
    return true;
}

bool prepare_manager()
{
    if (!switched_on("SWOFTY_CAP_PIT_MANAGER"))
        return false;
    if (!manager_hooks_ready()) {
        swofty::log("[cap] pit manager: its unsubscribe hook is not in place");
        return false;
    }
    if (!cap::applied(vehicle_helper::plan)) {
        swofty::log("[cap] pit manager: needs the vehicle helper plan (SWOFTY_CAP_VEHICLE_HELPER=1), whose cache "
                    "UpdateMovement reads for every id once the bounds are raised");
        return false;
    }
    return true;
}

bool prepare_manager_masks()
{
    if (!switched_on("SWOFTY_CAP_PIT_MANAGER"))
        return false;
    if (!cap::applied(manager_plan)) {
        swofty::log("[cap] pit manager masks: needs the pit manager plan, which was not applied");
        return false;
    }
    return true;
}

using BoxWriterFn = void(void *mgr, uint32_t box);
using SpeedLimiterFn = void(void *mgr, uint8_t id);

constexpr uint32_t MANAGER_GARAGES = 0x30, GARAGES_LIST = 0x28, LIST_BEGIN = 0x20, LIST_END = 0x28, LIST_STRIDE = 0x10;
constexpr uint32_t GARAGE_ENTRY = 8, GARAGE_BOX = 0x60;
constexpr size_t MAX_GARAGES = 64;
constexpr uint32_t GARAGE_LOOKS = 600;

std::atomic<bool> boxes_live{false};
std::atomic<bool> garages_logged{false};
std::atomic<uint32_t> garage_looks{0};
BoxWriterFn *write_box = nullptr;
SpeedLimiterFn *update_speed_limiter = nullptr;

constexpr uint32_t RECORD_POINTER = 8, RECORD_BOX = 0xe0;
constexpr int32_t NO_BOX = 0x7fffffff;

// The id an `id << 4` register names when it is one of the extension's, else -1.
int64_t extension_id(uint64_t shifted)
{
    if (shifted % PAIR || shifted < uint64_t(STOCK_VEHICLES) * PAIR || shifted >= uint64_t(VEHICLES) * PAIR)
        return -1;
    return int64_t(shifted / PAIR);
}

uint64_t record_pair(uint64_t mgr, int64_t id)
{
    return reinterpret_cast<uint64_t>(cap::ext::slot(manager_plan, MANAGER_RECORDS_X, mgr, uint32_t(id)));
}

template <class T> bool read_at(uint64_t at, T &value) { return at && swofty::mem::read(at, value); }

void log_garage_boxes(uint64_t mgr)
{
    uint64_t garages = 0, list = 0, begin = 0, end = 0;
    if (!read_at(mgr + MANAGER_GARAGES, garages) || !read_at(garages + GARAGES_LIST, list) ||
        !read_at(list + LIST_BEGIN, begin) || !read_at(list + LIST_END, end) || end <= begin || (end - begin) % LIST_STRIDE ||
        (end - begin) / LIST_STRIDE > MAX_GARAGES || garages_logged.exchange(true))
        return;
    char line[MAX_GARAGES * 4 + 1] = {};
    size_t used = 0;
    for (uint64_t at = begin; at < end; at += LIST_STRIDE) {
        uint64_t entry = 0;
        int32_t box = -1;
        if (read_at(at + GARAGE_ENTRY, entry))
            read_at(entry + GARAGE_BOX, box);
        int n = std::snprintf(line + used, sizeof line - used, " %d", box);
        if (n < 0 || size_t(n) >= sizeof line - used)
            break;
        used += size_t(n);
    }
    swofty::log("[cap] pit manager: the box writer matches garage entities by box; their boxes:%s (the safety car's is %u)", line,
                SAFETY_CAR_BOX);
}

void on_writers_done(safetyhook::Context &c)
{
    void *mgr = reinterpret_cast<void *>(c.rsi);
    if (!boxes_live.load(std::memory_order_acquire) || !manager_grown(mgr))
        return;
    for (uint32_t box = STOCK_BOXES; box <= SAFETY_CAR_BOX; box++)
        write_box(mgr, box);
    if (!garages_logged.load(std::memory_order_relaxed) && garage_looks.fetch_add(1, std::memory_order_relaxed) < GARAGE_LOOKS)
        log_garage_boxes(c.rsi);
}

void on_handles_zeroed(safetyhook::Context &c)
{
    if (!boxes_live.load(std::memory_order_acquire) || !manager_grown(reinterpret_cast<void *>(c.rdi)))
        return;
    cap::ext::clear(manager_plan, MANAGER_BOX_HANDLES_X, c.rdi);
    cap::ext::clear(manager_plan, MANAGER_BOX_SPLINES_X, c.rdi);
}

void on_record_slot(safetyhook::Context &c)
{
    const int64_t id = extension_id(c.r8);
    if (id < 0 || c.rcx != c.rsi + MANAGER_PAIRS_OLD + c.r8 + RECORD_POINTER || !manager_grown(reinterpret_cast<void *>(c.rsi)))
        return;
    if (const uint64_t pair = record_pair(c.rsi, id))
        c.rcx = pair + RECORD_POINTER;
}

void on_pair_slot(safetyhook::Context &c)
{
    const int64_t id = extension_id(c.rax - c.rbx);
    uint64_t system = 0;
    if (id < 0 || !manager_grown(reinterpret_cast<void *>(c.rsi)) || !read_at(c.rsi + MANAGER_SYSTEM, system) || system != c.rbx)
        return;
    if (void *pair = cap::ext::slot(system_plan, 0, system, uint32_t(id)))
        c.rax = reinterpret_cast<uint64_t>(pair) - SYSTEM_PAIRS_OLD;
}

void on_other_record(safetyhook::Context &c)
{
    const int64_t id = extension_id(c.r10);
    const uint64_t mgr = c.r13 - MANAGER_PAIRS_OLD;
    if (id < 0 || c.rax != c.r13 + c.r10 || !manager_grown(reinterpret_cast<void *>(mgr)))
        return;
    if (const uint64_t pair = record_pair(mgr, id))
        c.rax = pair;
}

void on_records_reset(safetyhook::Context &c)
{
    if (!manager_grown(reinterpret_cast<void *>(c.rsi)))
        return;
    for (uint32_t id = STOCK_VEHICLES; id < VEHICLES; id++) {
        uint64_t record = 0;
        const uint64_t pair = record_pair(c.rsi, id);
        if (pair && read_at(pair + RECORD_POINTER, record) && record)
            *reinterpret_cast<int32_t *>(record + RECORD_BOX) = NO_BOX;
    }
}

void on_limiters(safetyhook::Context &c)
{
    if (!update_speed_limiter || !manager_grown(reinterpret_cast<void *>(c.rsi)))
        return;
    for (uint32_t id = STOCK_VEHICLES; id < VEHICLES; id++)
        update_speed_limiter(reinterpret_cast<void *>(c.rsi), uint8_t(id));
}

// UpdateMovement's last unrolled call, LIMITER_CALL bytes past the speed limiter hook, must be a call of
// Game_PitLane_UpdateSpeedLimiterState: the hook calls the same function for the extension's ids.
SpeedLimiterFn *speed_limiter_at(uint64_t hook)
{
    uint8_t op = 0;
    int32_t rel = 0;
    const uint64_t call = hook + LIMITER_CALL;
    const uint64_t named = swofty::api->resolve("Game_PitLane_UpdateSpeedLimiterState");
    if (!read_at(call, op) || op != CALL_REL32 || !read_at(call + 1, rel) || !named || call + 5 + uint64_t(int64_t(rel)) != named)
        return nullptr;
    return reinterpret_cast<SpeedLimiterFn *>(named);
}

bool finish_manager(uint64_t, uint64_t)
{
    const Build running = runtime::running_build();
    if (running != Build::kb && running != Build::steam_1_0_145)
        return false;
    const bool kb = running == Build::kb;
    const std::span<const Port> ports = kb ? std::span<const Port>(BOX_PORTS_KB) : std::span<const Port>(BOX_PORTS_STEAM);
    const FnAt *writer = cap::fn_at(ports[0].fn, running);
    if (!writer)
        return false;
    const FnSite *sites[] = {&WRITERS_DONE_SITE, &HANDLES_ZEROED_SITE, &RECORD_SLOT_SITE,   &PAIR_SLOT_SITE,
                             &PAIR_SLOT_2_SITE,  &OTHER_RECORD_SITE,   &RECORDS_RESET_SITE, &LIMITERS_SITE};
    constexpr const char *names[] = {"Game_PitLane_UpdateMovement (box writers done)",
                                     "Game_PitLane_InitForSession (box handles and splines zeroed)",
                                     "Game_PitLane_UpdateMovement (record slot)",
                                     "Game_PitLane_UpdateMovement (car state slot)",
                                     "Game_PitLane_UpdateMovement (car state slot, second)",
                                     "Game_PitLane_IsReleaseBlockedBy (other car's record slot)",
                                     "Game_PitLane_AssignGarageIndices (records reset)",
                                     "Game_PitLane_UpdateMovement (speed limiters)"};
    constexpr safetyhook::MidHookFn callbacks[] = {on_writers_done, on_handles_zeroed, on_record_slot,   on_pair_slot,
                                                   on_pair_slot,    on_other_record,   on_records_reset, on_limiters};
    static_assert(std::size(sites) == std::size(names) && std::size(sites) == std::size(callbacks));
    constexpr size_t LIMITERS_AT = 7;
    std::array<safetyhook::MidHook, std::size(sites)> hooks;
    for (size_t i = 0; i < hooks.size(); i++) {
        const cap::FnResolved r = cap::running_fn_site(*sites[i]);
        if (r.error) {
            swofty::log("[cap] pit manager: the hook at %s: %s", names[i], r.error);
            return false;
        }
        if (i == LIMITERS_AT && !(update_speed_limiter = speed_limiter_at(r.at))) {
            swofty::log("[cap] pit manager: the hook at %s: no call of Game_PitLane_UpdateSpeedLimiterState after it", names[i]);
            return false;
        }
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(r.at), callbacks[i], safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() < r.length ||
            !cap::claim_hook(manager_plan, names[i], r.at, hook->original_bytes().size())) {
            swofty::log("[cap] pit manager: the hook at %s (0x%llx) did not install", names[i], (unsigned long long)r.at);
            return false;
        }
        hooks[i] = std::move(*hook);
    }
    write_box = reinterpret_cast<BoxWriterFn *>(cap::game_image() + writer->offset);
    for (auto &hook : hooks)
        if (!hook.enable())
            return false;
    if (!port::apply_ports(manager_plan, MANAGER_BOX_RECORDS_X, ports)) {
        for (auto &hook : hooks)
            (void)hook.disable();
        return false;
    }
    if (!port::apply_ports(manager_plan, MANAGER_RECORDS_X,
                           kb ? std::span<const Port>(STATUS_PORTS_KB) : std::span<const Port>(STATUS_PORTS_STEAM)))
        swofty::log("[cap] pit manager: the initial status ports did not apply, so a safety car past id 26 starts without "
                    "status 4; the rest of the plan stays");
    static auto *installed = new decltype(hooks)(std::move(hooks));
    (void)installed;
    boxes_live.store(true, std::memory_order_release);
    swofty::log("[cap] pit manager: boxes %u to %u in the extensions, the safety car's box %u; the box writer and pose "
                "bodies ported, boxes %u to %u written after the stock ones each movement tick; %zu finish hooks, records "
                "%u to %u walked, reset and speed limited like the stock ones; spline seats %u to %u in the extension (pit box "
                "guard)",
                STOCK_BOXES, VEHICLES - 1, SAFETY_CAR_BOX, STOCK_BOXES, SAFETY_CAR_BOX, hooks.size(), STOCK_VEHICLES,
                VEHICLES - 1, STOCK_SPLINE_SEATS, VEHICLES - 1);
    return true;
}

bool finish_system(uint64_t, uint64_t)
{
    const Build running = runtime::running_build();
    if (running != Build::kb && running != Build::steam_1_0_145) {
        swofty::log("[cap] pit system: no ports of the pit lane's car state bodies for this build, so a car leaving its box "
                    "checks the box next to it only up to box 11 and that box's cars only up to id 26");
        return true;
    }
    const PortSet sets[] = {{SYSTEM_PAIRS_X, running == Build::kb ? std::span<const Port>(SYSTEM_PORTS_KB)
                                                                  : std::span<const Port>(SYSTEM_PORTS_STEAM)}};
    if (!port::apply_ports(system_plan, sets))
        return false;
    swofty::log("[cap] pit system: %zu car state bodies ported; a car leaving its box checks the box next to it up to box "
                "%u and that box's cars up to id %u, and the message 0x26 handler reads every vehicle's car state",
                std::size(SYSTEM_PORTS_KB), LAST_TEAM_BOX, LAST_ID);
    return true;
}

}

constexpr cap::Extension SYSTEM_EXTENSIONS[] = {SYSTEM_PAIR_EXTENSION};
static_assert(std::size(SYSTEM_EXTENSIONS) == SYSTEM_PAIRS_X + 1);

constexpr cap::Extension MANAGER_EXTENSIONS[] = {MANAGER_RECORDS, MANAGER_BOX_RECORDS, MANAGER_BOX_HANDLES, MANAGER_BOX_SPLINES};
static_assert(std::size(MANAGER_EXTENSIONS) == MANAGER_BOX_SPLINES_X + 1 && MANAGER_RECORDS_X == 0);

constexpr cap::Plan system_plan{.name = "pit system",
                                .env = "SWOFTY_CAP_PIT_SYSTEM",
                                .owner = cap::Owner::heap("site_Game_PitLane_SystemAllocSize", SYSTEM_SIZE),
                                .accessors = SYSTEM_ALL_ACCESSORS,
                                .finish = finish_system,
                                .extensions = SYSTEM_EXTENSIONS,
                                .ready = "site_Game_PitLane_SystemAllocSize",
                                .prepare = prepare_system,
                                .ready_handoff = {SYSTEM_ALLOCATOR_CALL, SYSTEM_CONSTRUCTOR_CALL, "Game_PitLane_Ctor"},
                                .owner_ready = system_owner_ready};

constexpr cap::Plan manager_plan{.name = "pit manager",
                                 .env = "SWOFTY_CAP_PIT_MANAGER",
                                 .owner = cap::Owner::heap("site_Game_PitLane_ManagerAllocSize", MANAGER_SIZE),
                                 .accessors = MANAGER_ACCESSORS,
                                 .finish = finish_manager,
                                 .after = "pit system",
                                 .extensions = MANAGER_EXTENSIONS,
                                 .ready = "site_Game_PitLane_ManagerAllocSize",
                                 .prepare = prepare_manager,
                                 .ready_handoff = {.allocator_call = MANAGER_ALLOCATOR_CALL},
                                 .owner_ready = manager_owner_ready};

constexpr cap::Plan manager_masks_plan{.name = "pit manager masks",
                                       .env = "SWOFTY_CAP_PIT_MANAGER",
                                       .owner = cap::Owner::heap("site_Game_PitLane_ManagerAllocSize", MANAGER_SIZE),
                                       .accessors = MANAGER_MASK_ACCESSORS,
                                       .after = "ai masks",
                                       .prepare = prepare_manager_masks};

uint64_t spline_slot(uint64_t mgr, uint32_t seat)
{
    if (seat < STOCK_SPLINE_SEATS || seat >= VEHICLES || !boxes_live.load(std::memory_order_acquire) ||
        !manager_grown(reinterpret_cast<void *>(mgr)))
        return 0;
    return reinterpret_cast<uint64_t>(cap::ext::slot(manager_plan, MANAGER_BOX_SPLINES_X, mgr, seat));
}

}
