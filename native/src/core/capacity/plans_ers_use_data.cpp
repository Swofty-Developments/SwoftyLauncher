#include "core/capacity/plans_ers_use_data.hpp"

#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>

// The ERS use data owner (lanes/COMMON.md item 11): Game_GameConfig_AddAllSystems allocates it at 0xce0 bytes
// (site_Game_ErsUseData_AllocSize) and its constructor builds four children inside it. Two keep a slot per vehicle and
// fill them with no bound from a vector the size of the field:
//
//   - the off-track stuck monitor at +0x4f0 (vtable KB 0x1457910a0, Steam 0x1457931e0): 27 entries of 0x30 bytes at
//     +0x520 (child +0x30: component pointer, position +0x10, cooldown +0x20, accumulator +0x24), its u32 count at
//     +0xa30 right after them. Vtable slots 8 and 10 (two .trace bodies behind .tls$ jmp thunks, the same code at two
//     addresses) set the count from the VehicleSystem's entity vector, byte-wide, and store three fields per vehicle at
//     child + i*0x30. With 28 vehicles entry 27 lands on the count, and the byte index wraps forever below it: the
//     28-car watchdog kill of drive's run 20261212-174149-f1. Slot 3 (Game_OffTrack_StuckMonitor, .tls$) walks the
//     entries with a pointer 0x24 into the first one.
//   - the overtake tracker at +0xa50 (vtable KB 0x145791110, Steam 0x145793250): 32 SessionSystem record pointers at
//     +0xa80, its u64 count at +0xb80 right after them. Slot 8 (a .trace leaf with no .pdata entry) appends one pointer
//     per SessionSystem record; the 33rd lands on the count. Slot 3 (Game_Overtakes_AddWatch, .tls$) reads the table by
//     index in 14 places; its watch list holds table indices as bytes and stops at 0x80 watches.
//
// The plan grows the owner by an extension per table for ids from the stock capacity to VEHICLES - 1. The three .trace
// builders run as ports (port_logic.hpp) behind their thunks, their stores on ext_scaled stubs; the walk's step is an
// ext_step row, whose tag names the stock end plus the walk's 0x24 (Extension::step_at); AddWatch's 14 reads are
// ext_scaled rows. The ready hook (site_Game_ErsUseData_Allocated) zeroes each new owner's extensions and writes the tag
// before the constructor runs. The builders fill every slot below the count, the extension's included, before anything
// reads it. No code outside these vtable slots reaches the per-vehicle entries. The ports and rows are read on Steam
// 1.0.145, so the plan applies there alone.
//
// The other two children, the event monitors at +0xe8 and +0x2e8, keep 27 entries of 0x10 bytes each and share their
// code, so their extensions are reached from core hooks that tell the children apart by vtable (ers_event_monitors.inc).
//
// SWOFTY_CAP_ERS_USE_DATA=1 turns it on (off by default while it is a prototype).
// SWOFTY_CAP_ERS_USE_DATA_TEST_CAP=n (tests only, 1 to 26) lowers every table's capacity to n, so a stock field runs
// ids n and up through the extensions. Every reader and writer of the slots is a row, a port site or a core hook, so
// the lowered cap changes nothing the game computes. SWOFTY_CAP_ERS_USE_DATA_CHECK=1 compares the event monitors' core
// builder and countdown with the game's (ers_event_monitors.inc).

namespace swofty_core::capacity::ers_use_data {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;
using port::Port;
using port::PortSet;

constexpr const char *ENV = "SWOFTY_CAP_ERS_USE_DATA";
constexpr const char *TEST_CAP_ENV = "SWOFTY_CAP_ERS_USE_DATA_TEST_CAP";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_ERS_USE_DATA_CHECK";
static_assert(runtime::env_switch::reaches_game(ENV) && runtime::env_switch::reaches_game(TEST_CAP_ENV) &&
              runtime::env_switch::reaches_game(CHECK_ENV));
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t OWNER_SIZE = 0xce0;
constexpr uint32_t MONITOR = 0x4f0;
constexpr uint32_t MONITOR_ENTRIES = MONITOR + 0x30, MONITOR_STRIDE = 0x30, MONITOR_SLOTS = 27;
constexpr uint32_t MONITOR_COUNT = MONITOR + 0x540, MONITOR_WALK = 0x24;
constexpr uint32_t TRACKER = 0xa50;
constexpr uint32_t TRACKER_ENTRIES = TRACKER + 0x30, TRACKER_STRIDE = 8, TRACKER_SLOTS = 32;
constexpr uint32_t TRACKER_COUNT = TRACKER + 0x130;
static_assert(MONITOR_ENTRIES + MONITOR_SLOTS * MONITOR_STRIDE == MONITOR_COUNT);
static_assert(TRACKER_ENTRIES + TRACKER_SLOTS * TRACKER_STRIDE == TRACKER_COUNT);
static_assert(TRACKER_COUNT + 8 <= OWNER_SIZE);

constexpr size_t MONITOR_EXTENSION = 0, TRACKER_EXTENSION = 1, SCENERY_EXTENSION = 2, PAIRS_EXTENSION = 3;
constinit Extension EXTENSIONS[] = {
    {.name = "stuck monitor", .base = MONITOR_ENTRIES, .stride = MONITOR_STRIDE, .cap = MONITOR_SLOTS, .step_at = MONITOR_WALK},
    {.name = "overtake tracker", .base = TRACKER_ENTRIES, .stride = TRACKER_STRIDE, .cap = TRACKER_SLOTS},
    {.name = "scenery event monitor", .base = 0xe8 + 0x28, .stride = 0x10, .cap = 27},
    {.name = "vehicle event monitor", .base = 0x2e8 + 0x28, .stride = 0x10, .cap = 27},
};

#include "core/capacity/ers_event_monitors.inc"

constexpr cap::FnAt WALK_STEP[] = {{Build::steam_1_0_145, 0x25231c7, "48 83 c3 30"}};
constexpr cap::FnAt AW_8D[] = {{Build::steam_1_0_145, 0x25236dd, "48 8b 4c ce 30"}};
constexpr cap::FnAt AW_9F[] = {{Build::steam_1_0_145, 0x25236ef, "4e 8b 44 c6 30"}};
constexpr cap::FnAt AW_11D[] = {{Build::steam_1_0_145, 0x252376d, "4e 8b 44 c6 30"}};
constexpr cap::FnAt AW_1B3[] = {{Build::steam_1_0_145, 0x2523803, "48 8b 44 c6 30"}};
constexpr cap::FnAt AW_1BE[] = {{Build::steam_1_0_145, 0x252380e, "4a 8b 44 fe 30"}};
constexpr cap::FnAt AW_218[] = {{Build::steam_1_0_145, 0x2523868, "48 8b 44 c6 30"}};
constexpr cap::FnAt AW_25E[] = {{Build::steam_1_0_145, 0x25238ae, "48 8b 44 c6 30"}};
constexpr cap::FnAt AW_26B[] = {{Build::steam_1_0_145, 0x25238bb, "48 8b 4c ce 30"}};
constexpr cap::FnAt AW_2D0[] = {{Build::steam_1_0_145, 0x2523920, "4a 8b 4c f6 30"}};
constexpr cap::FnAt AW_2F5[] = {{Build::steam_1_0_145, 0x2523945, "4a 8b 44 f6 30"}};
constexpr cap::FnAt AW_3A2[] = {{Build::steam_1_0_145, 0x25239f2, "48 8b 44 c6 30"}};
constexpr cap::FnAt AW_3B5[] = {{Build::steam_1_0_145, 0x2523a05, "48 8b 54 d6 30"}};
constexpr cap::FnAt AW_47E[] = {{Build::steam_1_0_145, 0x2523ace, "48 8b 54 ce 30"}};
constexpr cap::FnAt AW_492[] = {{Build::steam_1_0_145, 0x2523ae2, "4e 8b 44 c6 30"}};
static_assert(cap::fn_table_ok(WALK_STEP) && cap::fn_table_ok(AW_8D) && cap::fn_table_ok(AW_9F) && cap::fn_table_ok(AW_11D) &&
              cap::fn_table_ok(AW_1B3) && cap::fn_table_ok(AW_1BE) && cap::fn_table_ok(AW_218) && cap::fn_table_ok(AW_25E) &&
              cap::fn_table_ok(AW_26B) && cap::fn_table_ok(AW_2D0) && cap::fn_table_ok(AW_2F5) && cap::fn_table_ok(AW_3A2) &&
              cap::fn_table_ok(AW_3B5) && cap::fn_table_ok(AW_47E) && cap::fn_table_ok(AW_492));

constexpr int64_t READ = 0x30;

constexpr Accessor ACCESSORS[] = {
    {"site_Game_ErsUseData_AllocSize", Field::imm, OWNER_SIZE},
    {.site = "Game_OffTrack_StuckMonitor+0x67",
     .field = Field::ext_step,
     .old_value = MONITOR_STRIDE,
     .fn = {"<image>", WALK_STEP}},
    {.site = "Game_Overtakes_AddWatch+0x8d",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_8D}},
    {.site = "Game_Overtakes_AddWatch+0x9f",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_9F}},
    {.site = "Game_Overtakes_AddWatch+0x11d",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_11D}},
    {.site = "Game_Overtakes_AddWatch+0x1b3",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_1B3}},
    {.site = "Game_Overtakes_AddWatch+0x1be",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_1BE}},
    {.site = "Game_Overtakes_AddWatch+0x218",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_218}},
    {.site = "Game_Overtakes_AddWatch+0x25e",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_25E}},
    {.site = "Game_Overtakes_AddWatch+0x26b",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_26B}},
    {.site = "Game_Overtakes_AddWatch+0x2d0",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_2D0}},
    {.site = "Game_Overtakes_AddWatch+0x2f5",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_2F5}},
    {.site = "Game_Overtakes_AddWatch+0x3a2",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_3A2}},
    {.site = "Game_Overtakes_AddWatch+0x3b5",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_3B5}},
    {.site = "Game_Overtakes_AddWatch+0x47e",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_47E}},
    {.site = "Game_Overtakes_AddWatch+0x492",
     .field = Field::ext_scaled,
     .old_value = TRACKER_ENTRIES,
     .value = READ,
     .fn = {"<image>", AW_492}},
};

// The stuck monitor builders store the component pointer through `lea rdx, [rsi+rcx]` (+0x91, carrying the `add rdx,
// 0x30` after it), the position at [rsi+rcx+0x40] (+0x9c) and the cooldown and accumulator at [rsi+rcx+0x50] (+0xa2),
// rcx = i*0x30 and rsi the child. The tracker builder appends at [rcx+rax*8+0x30] (+0x34).
constexpr uint16_t MONITOR_SITES[] = {0x91, 0x9c, 0xa2};
constexpr uint16_t TRACKER_SITES[] = {0x34};
#include "core/capacity/ports_ers_use_data.inc"

constexpr PortSet PORTS[] = {{MONITOR_EXTENSION, MONITOR_PORTS}, {TRACKER_EXTENSION, TRACKER_PORTS}};

bool prepare()
{
    char value[runtime::env_switch::VALUE];
    if (!runtime::env_switch::read(ENV, value)) {
        swofty::log("[cap] ers use data: %s is %s, not 1, so the plan is refused", ENV, value);
        return false;
    }
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] ers use data: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    checking = runtime::env_switch::on(CHECK_ENV);
    DWORD n = 0;
    if (checking)
        swofty::log("[cap] ers use data: %s=1 compares the event monitors' core builder and countdown with the game's",
                    CHECK_ENV);
    n = GetEnvironmentVariableA(TEST_CAP_ENV, value, sizeof value);
    if (!n)
        return true;
    unsigned held = 0;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), held);
    if (n >= sizeof value || r.ec != std::errc{} || r.ptr != value + n || held < 1 || held >= MONITOR_SLOTS) {
        swofty::log("[cap] ers use data: %s must be 1 to %u, so the plan is refused", TEST_CAP_ENV, MONITOR_SLOTS - 1);
        return false;
    }
    for (Extension &x : EXTENSIONS) {
        x.cap = held;
        x.note = "TEST ONLY, SWOFTY_CAP_ERS_USE_DATA_TEST_CAP";
    }
    swofty::log("[cap] ers use data: TEST ONLY: %s=%u puts ids from %u on in the extensions, where the game holds %u, %u "
                "and %u; never set it outside a test",
                TEST_CAP_ENV, held, held, MONITOR_SLOTS, TRACKER_SLOTS, EVENT_SLOTS);
    return true;
}

bool finish(uint64_t, uint64_t)
{
    if (!event_hooks_made() || !event_hooks_enabled())
        return false;
    if (!port::apply_ports(plan, PORTS)) {
        event_hooks_disabled();
        return false;
    }
    swofty::log("[cap] ers use data: %zu stuck monitor and %zu overtake tracker builders ported, %zu rows, %zu event monitor "
                "hooks",
                std::size(MONITOR_PORTS), std::size(TRACKER_PORTS), std::size(ACCESSORS), std::size(SITES));
    return true;
}

}

const Plan plan{
    .name = "ers use data",
    .owner = Owner::heap("site_Game_ErsUseData_AllocSize", OWNER_SIZE),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = finish,
    .extensions = EXTENSIONS,
    .ready = "site_Game_ErsUseData_Allocated",
    .prepare = prepare,
};

}
