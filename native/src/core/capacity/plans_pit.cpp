#include "core/capacity/plans_pit.hpp"

#include "core/capacity/cache_plan.hpp"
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
// safety car's after UpdateMovement's unrolled calls for boxes 0..12, and zeroes the extension's handles where
// Game_PitLane_InitForSession zeroes the stock ones. The spline cache keeps its 24 seats (pit box guard).
//
// Readers that bound the id at 26 keep skipping vehicles 27 and up until their bounds are raised. Each plan applies only
// when its switch is 1 (SWOFTY_CAP_PIT_SYSTEM, SWOFTY_CAP_PIT_MANAGER), on the Steam 1.0.145 build and the KB build its
// rows were checked on, and once its hooks went on.

namespace swofty_core::capacity::pit {

namespace cap = swofty_core::capacity;

#include "core/capacity/plans_pit_system.inc"

#include "core/capacity/plans_pit_manager.inc"

constexpr cap::FnAt TICK_COUNT_STEP[] = {{cap::Build::kb, 0x34cd414, "48 83 c2 10"},
                                         {cap::Build::steam_1_0_145, 0x34cf9a4, "48 83 c2 10"}};
static_assert(cap::fn_table_ok(TICK_COUNT_STEP));

constexpr cap::Accessor SYSTEM_IMAGE_ACCESSORS[] = {
    {.site = "Game_PitLaneSystem_VSlot31+0x64", .field = cap::Field::ext_step, .old_value = PAIR, .fn = {"<image>", TICK_COUNT_STEP}},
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

bool switched_on(const char *name)
{
    char value[2] = {};
    if (GetEnvironmentVariableA(name, value, sizeof value) != 1 || value[0] != '1')
        return false;
    runtime::build_proof::Build b = runtime::running_build();
    return b == runtime::build_proof::Build::steam_1_0_145 || b == runtime::build_proof::Build::kb;
}

bool prepare_system() { return switched_on("SWOFTY_CAP_PIT_SYSTEM") && system_hooks_ready(); }

bool prepare_manager() { return switched_on("SWOFTY_CAP_PIT_MANAGER") && manager_hooks_ready(); }

using BoxWriterFn = void(void *mgr, uint32_t box);

constexpr uint32_t MANAGER_GARAGES = 0x30, GARAGES_LIST = 0x28, LIST_BEGIN = 0x20, LIST_END = 0x28, LIST_STRIDE = 0x10;
constexpr uint32_t GARAGE_ENTRY = 8, GARAGE_BOX = 0x60;
constexpr size_t MAX_GARAGES = 64;
constexpr uint32_t GARAGE_LOOKS = 600;

std::atomic<bool> boxes_live{false};
std::atomic<bool> garages_logged{false};
std::atomic<uint32_t> garage_looks{0};
BoxWriterFn *write_box = nullptr;

template <class T> bool read_at(uint64_t at, T &value) { return at && swofty::mem::read(at, value); }

void log_garage_boxes(uint64_t mgr)
{
    uint64_t garages = 0, list = 0, begin = 0, end = 0;
    if (!read_at(mgr + MANAGER_GARAGES, garages) || !read_at(garages + GARAGES_LIST, list) ||
        !read_at(list + LIST_BEGIN, begin) || !read_at(list + LIST_END, end) || end <= begin ||
        (end - begin) % LIST_STRIDE || (end - begin) / LIST_STRIDE > MAX_GARAGES || garages_logged.exchange(true))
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
    swofty::log("[cap] pit manager: the box writer matches garage entities by box; their boxes:%s (the safety car's is %u)",
                line, SAFETY_CAR_BOX);
}

void on_writers_done(safetyhook::Context &c)
{
    void *mgr = reinterpret_cast<void *>(c.rsi);
    if (!boxes_live.load(std::memory_order_acquire) || !manager_grown(mgr))
        return;
    for (uint32_t box = STOCK_BOXES; box <= SAFETY_CAR_BOX; box++)
        write_box(mgr, box);
    if (!garages_logged.load(std::memory_order_relaxed) &&
        garage_looks.fetch_add(1, std::memory_order_relaxed) < GARAGE_LOOKS)
        log_garage_boxes(c.rsi);
}

void on_handles_zeroed(safetyhook::Context &c)
{
    if (boxes_live.load(std::memory_order_acquire) && manager_grown(reinterpret_cast<void *>(c.rdi)))
        cap::ext::clear(manager_plan, MANAGER_BOX_HANDLES_X, c.rdi);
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
    const FnSite *sites[] = {&WRITERS_DONE_SITE, &HANDLES_ZEROED_SITE};
    constexpr const char *names[] = {"Game_PitLane_UpdateMovement (box writers done)",
                                     "Game_PitLane_InitForSession (box handles zeroed)"};
    constexpr safetyhook::MidHookFn callbacks[] = {on_writers_done, on_handles_zeroed};
    std::array<safetyhook::MidHook, std::size(sites)> hooks;
    for (size_t i = 0; i < hooks.size(); i++) {
        const cap::FnResolved r = cap::running_fn_site(*sites[i]);
        if (r.error) {
            swofty::log("[cap] pit manager: the hook at %s: %s", names[i], r.error);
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
    const PortSet sets[] = {{MANAGER_BOX_RECORDS_X, ports}};
    if (!port::apply_ports(manager_plan, sets)) {
        for (auto &hook : hooks)
            (void)hook.disable();
        return false;
    }
    static auto *installed = new decltype(hooks)(std::move(hooks));
    (void)installed;
    boxes_live.store(true, std::memory_order_release);
    swofty::log("[cap] pit manager: boxes %u to %u in the extensions, the safety car's box %u; the box writer and pose "
                "bodies ported, boxes %u to %u written after the stock ones each movement tick",
                STOCK_BOXES, VEHICLES - 1, SAFETY_CAR_BOX, STOCK_BOXES, SAFETY_CAR_BOX);
    return true;
}

}

constexpr cap::Extension SYSTEM_EXTENSIONS[] = {SYSTEM_PAIR_EXTENSION};

constexpr cap::Extension MANAGER_EXTENSIONS[] = {MANAGER_RECORDS, MANAGER_BOX_RECORDS, MANAGER_BOX_HANDLES};
static_assert(std::size(MANAGER_EXTENSIONS) == MANAGER_BOX_HANDLES_X + 1 && MANAGER_RECORDS_X == 0);

constexpr cap::Plan system_plan{.name = "pit system",
                                .env = "SWOFTY_CAP_PIT_SYSTEM",
                                .owner = cap::Owner::heap("site_Game_PitLane_SystemAllocSize", SYSTEM_SIZE),
                                .accessors = SYSTEM_ALL_ACCESSORS,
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
                                 .extensions = MANAGER_EXTENSIONS,
                                 .ready = "site_Game_PitLane_ManagerAllocSize",
                                 .prepare = prepare_manager,
                                 .ready_handoff = {.allocator_call = MANAGER_ALLOCATOR_CALL},
                                 .owner_ready = manager_owner_ready};

}
