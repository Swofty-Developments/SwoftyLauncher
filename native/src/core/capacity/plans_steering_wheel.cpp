#include "core/capacity/wide_plan.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_steering_wheel.hpp"

#include "core/capacity/port.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <windows.h>

#include <iterator>

// Car_SteeringWheelShaderSystem (Steam vtable 0x1457fa270, KB 0x1457f8130): Game_GameConfig_AddAllSystems allocates it
// at 0x11a0 bytes, align 0x10 (site_Car_SteeringWheelShaderSystem_AllocSize), and builds it inline. It keeps one
// 0xa8-byte record per car from +0x70, room for 26, with the u64 count right after them at +0x1180 and two floats the
// LED update compares against at +0x1190 and +0x1194 (the constructor stores {3.0, 0.5}). The builder (vtable slot 17,
// 0x142f42e40) appends a record for every vehicle in the list and increments the count with no bound, so from 27 cars
// the records run over the count and floats and into the next heap block (drive's run 20261212-181743-f1).
//
// The plan grows the owner in place: the records keep their offsets and run on to 64 (+0x70 to +0x2a70), and the 0x20
// bytes from the count on move to +0x2a70. Every instruction that addresses them is a row, in ordinary code, or a
// rewrite in a ported copy of the two protected bodies that read the count: vtable slot 14 (thunk 0x142f43660, which
// unlinks the records and zeroes the count) and the car message handler slot 11 subscribes (thunk 0x142f438f0, a leaf
// that sets a record's flag at +4 for a car index below the count). Every reader of the records bounds its index by the
// count: the LED update, the builder, the destructor, slot 14, the handler, Game_TelemetryUdp_UpdateRace,
// Game_ThrustmasterLcd_UpdateSectors, Ui_Update_LapTimingPanel and Hud_DynamicDialVm_Update. The LED update's own
// guard keeps the cars past 26 off the 27-slot tables it reads from other systems. The ready hook zeroes the grown
// bytes and the vacated ones before the constructor runs; the builder writes every byte of a record it appends.
//
// SWOFTY_CAP_STEERING_WHEEL=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the steering wheel
// record clamp (SWOFTY_CAP_STEERING_WHEEL_CLAMP) stands down. With SWOFTY_FIELD_CENSUS set each new owner is published
// as `swss`.

namespace swofty_core::capacity::steering_wheel {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;
using port::Port;
using port::PortSet;
using port::Rewrite;

constexpr const char *ENV = "SWOFTY_CAP_STEERING_WHEEL";
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t STOCK_SIZE = 0x11a0;
constexpr uint32_t RECORDS = 0x70, RECORD = 0xa8, STOCK_RECORDS = 26;
constexpr uint32_t COUNT = 0x1180, LIMIT = 0x1190, ON = 0x1194, TAIL = STOCK_SIZE - COUNT;
constexpr uint32_t GROWN_END = RECORDS + VEHICLES * RECORD;
static_assert(RECORDS + STOCK_RECORDS * RECORD == COUNT && GROWN_END % 0x10 == 0);

constexpr Move MOVES[] = {{COUNT, STOCK_SIZE, TAIL}};
constexpr int32_t NEW_COUNT = int32_t(GROWN_END), NEW_LIMIT = int32_t(GROWN_END + (LIMIT - COUNT)),
                  NEW_ON = int32_t(GROWN_END + (ON - COUNT));

constexpr cap::FnAt CTOR_COUNT[] = {{Build::steam_1_0_145, 0x7f2611, "48 c7 87 80 11 00 00 00 00 00 00"}};
constexpr cap::FnAt CTOR_LIMITS[] = {{Build::steam_1_0_145, 0x7f2646, "48 89 87 90 11 00 00"}};
constexpr cap::FnAt LEDS_COUNT[] = {{Build::steam_1_0_145, 0x2f42285, "48 8b 81 80 11 00 00"}};
constexpr cap::FnAt LEDS_LIMIT[] = {{Build::steam_1_0_145, 0x2f42457, "c5 f8 2e 8e 90 11 00 00"}};
constexpr cap::FnAt LEDS_ON_A[] = {{Build::steam_1_0_145, 0x2f424c2, "c5 f8 2e 86 94 11 00 00"}};
constexpr cap::FnAt LEDS_ON_B[] = {{Build::steam_1_0_145, 0x2f42528, "c5 f8 2e 86 94 11 00 00"}};
constexpr cap::FnAt LEDS_ON_C[] = {{Build::steam_1_0_145, 0x2f42555, "c5 f8 2e 86 94 11 00 00"}};
constexpr cap::FnAt BUILD_READ[] = {{Build::steam_1_0_145, 0x2f42e5f, "48 8b 81 80 11 00 00"}};
constexpr cap::FnAt BUILD_ZERO[] = {{Build::steam_1_0_145, 0x2f42f0d, "48 c7 86 80 11 00 00 00 00 00 00"}};
constexpr cap::FnAt BUILD_INC[] = {{Build::steam_1_0_145, 0x2f42f90, "48 ff 86 80 11 00 00"}};
constexpr cap::FnAt BUILD_APPEND[] = {{Build::steam_1_0_145, 0x2f434ab, "48 69 86 80 11 00 00 a8 00 00 00"}};
constexpr cap::FnAt DTOR_READ[] = {{Build::steam_1_0_145, 0x2fe9bd4, "48 8b 81 80 11 00 00"}};
constexpr cap::FnAt DTOR_ZERO[] = {{Build::steam_1_0_145, 0x2fe9c7d, "48 c7 86 80 11 00 00 00 00 00 00"}};
constexpr cap::FnAt TELEMETRY[] = {{Build::steam_1_0_145, 0x2cfc59d, "4d 39 8e 80 11 00 00"}};
constexpr cap::FnAt LCD_A[] = {{Build::steam_1_0_145, 0x2fdc170, "49 39 90 80 11 00 00"}};
constexpr cap::FnAt LCD_B[] = {{Build::steam_1_0_145, 0x2fdc190, "49 39 90 80 11 00 00"}};
constexpr cap::FnAt LCD_C[] = {{Build::steam_1_0_145, 0x2fdee15, "4d 39 88 80 11 00 00"}};
constexpr cap::FnAt LAP_TIMING[] = {{Build::steam_1_0_145, 0x1d63267, "49 39 84 24 80 11 00 00"}};
constexpr cap::FnAt DIAL_A[] = {{Build::steam_1_0_145, 0x14ee32f, "48 39 91 80 11 00 00"}};
constexpr cap::FnAt DIAL_B[] = {{Build::steam_1_0_145, 0x14ef22e, "49 39 87 80 11 00 00"}};
static_assert(cap::fn_table_ok(CTOR_COUNT) && cap::fn_table_ok(CTOR_LIMITS) && cap::fn_table_ok(LEDS_COUNT) &&
              cap::fn_table_ok(LEDS_LIMIT) && cap::fn_table_ok(LEDS_ON_A) && cap::fn_table_ok(LEDS_ON_B) &&
              cap::fn_table_ok(LEDS_ON_C) && cap::fn_table_ok(BUILD_READ) && cap::fn_table_ok(BUILD_ZERO) &&
              cap::fn_table_ok(BUILD_INC) && cap::fn_table_ok(BUILD_APPEND) && cap::fn_table_ok(DTOR_READ) &&
              cap::fn_table_ok(DTOR_ZERO) && cap::fn_table_ok(TELEMETRY) && cap::fn_table_ok(LCD_A) && cap::fn_table_ok(LCD_B) &&
              cap::fn_table_ok(LCD_C) && cap::fn_table_ok(LAP_TIMING) && cap::fn_table_ok(DIAL_A) && cap::fn_table_ok(DIAL_B));

constexpr Accessor ACCESSORS[] = {
    {"site_Car_SteeringWheelShaderSystem_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "Game_GameConfig_AddAllSystems+0xd1b1", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", CTOR_COUNT}},
    {.site = "Game_GameConfig_AddAllSystems+0xd1e6", .field = Field::disp, .old_value = LIMIT, .fn = {"<image>", CTOR_LIMITS}},
    {.site = "Car_SteeringWheelLeds_Update+0xd5", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", LEDS_COUNT}},
    {.site = "Car_SteeringWheelLeds_Update+0x2a7", .field = Field::disp, .old_value = LIMIT, .fn = {"<image>", LEDS_LIMIT}},
    {.site = "Car_SteeringWheelLeds_Update+0x312", .field = Field::disp, .old_value = ON, .fn = {"<image>", LEDS_ON_A}},
    {.site = "Car_SteeringWheelLeds_Update+0x378", .field = Field::disp, .old_value = ON, .fn = {"<image>", LEDS_ON_B}},
    {.site = "Car_SteeringWheelLeds_Update+0x3a5", .field = Field::disp, .old_value = ON, .fn = {"<image>", LEDS_ON_C}},
    {.site = "Game_DataGathererSystem_BindCarSpeedNodes+0x1f",
     .field = Field::disp,
     .old_value = COUNT,
     .fn = {"<image>", BUILD_READ}},
    {.site = "Game_DataGathererSystem_BindCarSpeedNodes+0xcd",
     .field = Field::disp,
     .old_value = COUNT,
     .fn = {"<image>", BUILD_ZERO}},
    {.site = "Game_DataGathererSystem_BindCarSpeedNodes+0x150",
     .field = Field::disp,
     .old_value = COUNT,
     .fn = {"<image>", BUILD_INC}},
    {.site = "Game_DataGathererSystem_BindCarSpeedNodes+0x66b",
     .field = Field::disp,
     .old_value = COUNT,
     .fn = {"<image>", BUILD_APPEND}},
    {.site = "Car_SteeringWheelShaderSystem_ScalarDeletingDtor+0x24",
     .field = Field::disp,
     .old_value = COUNT,
     .fn = {"<image>", DTOR_READ}},
    {.site = "Car_SteeringWheelShaderSystem_ScalarDeletingDtor+0xcd",
     .field = Field::disp,
     .old_value = COUNT,
     .fn = {"<image>", DTOR_ZERO}},
    {.site = "Game_TelemetryUdp_UpdateRace+0x7ed", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", TELEMETRY}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x600", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", LCD_A}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x620", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", LCD_B}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x32a5", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", LCD_C}},
    {.site = "Ui_Update_LapTimingPanel+0x2837", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", LAP_TIMING}},
    {.site = "Hud_DynamicDialVm_Update+0x120f", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", DIAL_A}},
    {.site = "Hud_DynamicDialVm_Update+0x210e", .field = Field::disp, .old_value = COUNT, .fn = {"<image>", DIAL_B}},
};

#include "core/capacity/ports_steering_wheel.inc"

static_assert(port::ports_ok(PORTS));
static_assert(NEW_LIMIT == 0x2a80 && NEW_ON == 0x2a84);

constexpr PortSet PORT_SETS[] = {{port::NO_EXTENSION, PORTS}};

bool census = false;

bool prepare()
{
    if (!wide_plan::asked("steering wheel records", ENV) || !wide_plan::on_steam("steering wheel records"))
        return false;
    census = runtime::field_census::requested();
    return true;
}

void owner_ready(void *owner, uint32_t)
{
    if (census)
        runtime::field_census::publish("swss", owner);
}

bool finish(uint64_t, uint64_t)
{
    if (!port::apply_ports(plan, PORT_SETS))
        return false;
    swofty::log("[cap] steering wheel records: %u records of 0x%x bytes from +0x%x, the count and limits at +0x%x; %zu rows "
                "and %zu ported protected bodies",
                VEHICLES, RECORD, RECORDS, uint32_t(NEW_COUNT), std::size(ACCESSORS), std::size(PORTS));
    return true;
}

}

const Plan plan{
    .name = "steering wheel records",
    .owner = Owner::heap("site_Car_SteeringWheelShaderSystem_AllocSize", STOCK_SIZE, GROWN_END),
    .moves = MOVES,
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Car_SteeringWheelShaderSystem_Allocated",
    .prepare = prepare,
    .ready_zero = {COUNT, STOCK_SIZE},
    .owner_ready = owner_ready,
};

}
