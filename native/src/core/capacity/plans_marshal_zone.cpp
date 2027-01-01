#include "core/capacity/plans_marshal_zone.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"
#include <swofty/mixin.hpp>
#include <windows.h>
#include <cstdint>
#include <iterator>

// The marshal zone monitor (0x11d0 bytes, allocated by Game_GameConfig_AddAllSystems at site_Sess_MarshalZone_AllocSize
// and built inline after it) keeps one zone state pointer per vehicle id at +0x10b8, 27 of them up to the session
// flags pointer at +0x1190. Its constructor leaves them alone; Sess_MarshalZoneMonitor_Init (0x143580d10 on Steam
// 1.0.145) walks [r15 + 0x10b8] to [r15 + 0x1190] with the car id in rdx and stores each car's +0x118 component, which
// it finds through the VehicleHelperSystem's per-car cache ([helper + rdx*8 + 0xa0], the vehicle helper plan's
// extension past 26). Three readers index the table by car id: Sess_MarshalZone_UpdateZoneVehicles (+0xb5), whose id 27
// read the flags pointer as a zone state (drive's 28-car crash, held off by SWOFTY_CAP_MARSHAL_ZONE_CLAMP),
// Game_NetMarshalZones_Update (+0x81c, bounded by the vehicle count, not by 27) and the monitor's child built in vtable
// slot 2 (Sess_MarshalZoneMonitor_VSlot2 +0x1b7 stores the table's address at child +0x50). Those five instructions are
// every reference to the table in the game's code (a displacement census of every .pdata function for +0x10b8 to
// +0x1190, and of the code outside them).
//
// The plan moves the table to the tail of a grown monitor as 64 pointers. The fill's end becomes the moved table's end,
// so it fills every id; ids from 27 then reach the helper cache through its extension, so the plan applies only after the
// vehicle helper plan. The ready hook zeroes the moved table and the vacated one before the constructor runs.
//
// The zones (0xb0 bytes, built by Sess_MarshalZoneMonitor_Init) keep a car bitset at +0x40 that UpdateZoneVehicles sets
// per car with `or [zone + (id >> 5) * 4 + 0x40]` but clears as a dword (+0x24). The 4 bytes after it are padding the zone's
// constructor never writes, so ids 32 to 63 would set bits there that nothing clears; the clear is widened to a qword.
//
// SWOFTY_CAP_MARSHAL_ZONE=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.
namespace swofty_core::capacity::marshal_zone {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;

constexpr const char *ENV = "SWOFTY_CAP_MARSHAL_ZONE";
static_assert(runtime::env_switch::reaches_game(ENV));
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t OWNER_SIZE = 0x11d0;
constexpr uint32_t TABLE = 0x10b8;
constexpr uint32_t TABLE_END = 0x1190;
constexpr uint32_t SLOTS = 27;
constexpr uint32_t GROWN_TABLE = 0x11d8;
constexpr uint32_t GROWN_END = GROWN_TABLE + VEHICLES * sizeof(uint64_t);
static_assert(TABLE + SLOTS * sizeof(uint64_t) == TABLE_END);
static_assert(GROWN_TABLE >= OWNER_SIZE && GROWN_TABLE % 16 == TABLE % 16);

constexpr Move MOVES[] = {{TABLE, TABLE_END, VEHICLES * sizeof(uint64_t)}};

constexpr cap::FnAt FILL_BEGIN[] = {{Build::steam_1_0_145, 0x3580d34, "49 8d 87 b8 10 00 00"}};
constexpr cap::FnAt FILL_END[] = {{Build::steam_1_0_145, 0x3580d3b, "49 8d 8f 90 11 00 00"}};
constexpr cap::FnAt UPDATE_READ[] = {{Build::steam_1_0_145, 0x357e905, "4c 8b 9c c8 b8 10 00 00"}};
constexpr cap::FnAt CHILD_TABLE[] = {{Build::steam_1_0_145, 0x3582a37, "4c 8d ae b8 10 00 00"}};
constexpr cap::FnAt ZONE_READ[] = {{Build::steam_1_0_145, 0x319799c, "4c 8b bc cb b8 10 00 00"}};
constexpr cap::FnAt ZONE_BITS_CLEAR[] = {{Build::steam_1_0_145, 0x357e874, "41 c7 40 40 00 00 00 00"}};
static_assert(cap::fn_table_ok(FILL_BEGIN) && cap::fn_table_ok(FILL_END) && cap::fn_table_ok(UPDATE_READ) &&
              cap::fn_table_ok(CHILD_TABLE) && cap::fn_table_ok(ZONE_READ) && cap::fn_table_ok(ZONE_BITS_CLEAR));

constexpr Accessor ACCESSORS[] = {
    {"site_Sess_MarshalZone_AllocSize", Field::imm, OWNER_SIZE},
    {.site = "Sess_MarshalZoneMonitor_Init+0x24", .field = Field::disp, .old_value = TABLE, .fn = {"<image>", FILL_BEGIN}},
    {.site = "Sess_MarshalZoneMonitor_Init+0x2b",
     .field = Field::disp,
     .old_value = TABLE_END,
     .value = GROWN_END,
     .fn = {"<image>", FILL_END}},
    {.site = "Sess_MarshalZone_UpdateZoneVehicles+0xb5",
     .field = Field::disp,
     .old_value = TABLE,
     .fn = {"<image>", UPDATE_READ}},
    {.site = "Sess_MarshalZoneMonitor_VSlot2+0x1b7", .field = Field::disp, .old_value = TABLE, .fn = {"<image>", CHILD_TABLE}},
    {.site = "Game_NetMarshalZones_Update+0x81c", .field = Field::disp, .old_value = TABLE, .fn = {"<image>", ZONE_READ}},
    {.site = "Sess_MarshalZone_UpdateZoneVehicles+0x24",
     .field = Field::wide,
     .old_value = 32,
     .fn = {"<image>", ZONE_BITS_CLEAR}},
};

bool prepare()
{
    char value[runtime::env_switch::VALUE];
    if (!runtime::env_switch::read(ENV, value)) {
        swofty::log("[cap] marshal zone: %s is %s, not 1, so the plan is refused", ENV, value);
        return false;
    }
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] marshal zone: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    const Layout l = layout(plan);
    if (!l.ok || l.offset[0] != GROWN_TABLE) {
        swofty::log("[cap] marshal zone: the moved table is not at 0x%x (%s), so the plan is refused", GROWN_TABLE,
                    l.ok ? "the layout moved" : l.error);
        return false;
    }
    return true;
}

bool finish(uint64_t, uint64_t)
{
    swofty::log("[cap] marshal zone: the zone table holds %u vehicles at +0x%x (the game's held %u at +0x%x)", VEHICLES,
                GROWN_TABLE, SLOTS, TABLE);
    return true;
}

}

const Plan plan{
    .name = "marshal zone",
    .env = ENV,
    .owner = Owner::heap("site_Sess_MarshalZone_AllocSize", OWNER_SIZE),
    .moves = MOVES,
    .accessors = ACCESSORS,
    .finish = finish,
    .after = "vehicle helper prototype",
    .ready = "site_Sess_MarshalZone_Allocated",
    .prepare = prepare,
    .ready_zero = {TABLE, TABLE_END},
};

bool grown() { return applied(plan); }

}
