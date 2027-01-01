#include "core/capacity/plans_yellow_flags.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <optional>
#include <span>
#include <utility>

// The yellow flag state of Sess_Flags (the 0x1d38-byte rules object at GameModule+0x2a8, allocated by
// Game_GameConfig_AddAllSystems at site_Sess_Flags_AllocSize, built by its constructor, Steam 1.0.145 0x143569110):
//   +0x170 int[27]     each car's flag (the UDP m_vehicleFiaFlags values: 0 none, 1 green, 2 blue, 3 yellow)
//   +0x1dc u32[27][27] the car pair matrix, rows 0x6c apart, up to +0xd40
// The constructor zeroes both (one memset from +0x170). Sess_Flags_UpdateYellowReasons (0x14356fee0) runs on the
// object at +0x40 and indexes both by vehicle id: the marshal zone passes set flags 3, 4 and 1 for the cars in a zone's
// bitset, five walks of the vehicle records take the id through std::array::at (27, which throws past it), the pair and
// nearby walks fill and read the matrix by row, and the per-index passes read and store the flags. Vtable slot 25
// (Sess_Rules_DisqualifyForPenaltyPoints, 0x14356d6b0) clears a disqualified car's row and flag. Four other systems read
// a car's flag by id below 27: the race engineer's safety car message (yellow), the trackside marshals (blue), the UDP
// telemetry and the Thrustmaster wheel display. The replay stream copies the matrix as 27 rows of 0x6c bytes
// (0x143584110, its readers 0x1435842b0 and its twin 0x143584440). A displacement census of every .pdata function and of
// the code outside them found no other reference to either array.
//
// The plan moves the flags to +0x1d40 as int[64] and the matrix to +0x1e4c as u32[64][64] with rows 0x100 apart. Every
// displacement follows; the row strides become 0x100 (hooked, as imul's imm8 cannot hold it); the at() bounds and the
// other walks' 27 become 64. The zone passes step two cars at a time and stop when the second car's id is the bound, so
// their bound is 65: car 64's flag lands in the 12 pad bytes between the arrays, and its bit is the zone word after the
// 64-bit bitset (the marshal zone plan, which this one follows, widens that bitset). Hooks keep what the plan cannot
// grow out of a car past 26: UpdateYellowReasons' three reads of the per-car table at [this + 0xd8] (+0x40, 8 bytes per
// car, stock size unproven) read 0, and its test of an incident's car bitset at [entry + 0x60] (a dword) holds no car
// past 31. Slot 25 clears columns 27 to 63 of the row too. The replay writer and readers run in core code: they keep the
// stream's 27 rows of 27 columns, and a read zeroes the rest of each row and the rows past 26.
//
// The stack masks of UpdateYellowReasons (int[27] at rsp+0xe4, ApplyVehicleYellow's +0xb0) and the 27 rows of 33
// columns at +0xdf8 stay 27 cars wide: the yellow reasons guard (SWOFTY_CAP_YELLOW_REASONS=1, which the plan requires)
// keeps its mask walk and ApplyVehicleYellow skips for cars past 26, and makes the mask walk's controller stores for
// them itself (it resets their yellow mask each update, as the game does below 27).
//
// SWOFTY_CAP_YELLOW_FLAG_ARRAYS=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.
namespace swofty_core::capacity::yellow_flags {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;

constexpr const char *ENV = "SWOFTY_CAP_YELLOW_FLAG_ARRAYS";
static_assert(runtime::env_switch::reaches_game(ENV));
constexpr const char *GUARD_ENV = "SWOFTY_CAP_YELLOW_REASONS";
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t OWNER_SIZE = 0x1d38;
constexpr uint32_t REASONS = 0x170;
constexpr uint32_t MATRIX = 0x1dc;
constexpr uint32_t MATRIX_END = 0xd40;
constexpr uint32_t PAIRED_END = VEHICLES + 1;
constexpr uint64_t VEHICLE_ID = 0x38;
constexpr uint64_t ZF = 0x40;
static_assert(REASONS + STOCK_SLOTS * sizeof(uint32_t) == MATRIX);
static_assert(MATRIX + STOCK_SLOTS * STOCK_ROW == MATRIX_END);
static_assert(GROWN_REASONS == ((OWNER_SIZE + 15) & ~15u) && GROWN_REASONS % 16 == REASONS % 16);
static_assert(GROWN_MATRIX >= GROWN_REASONS + PAIRED_END * sizeof(uint32_t) && GROWN_MATRIX % 16 == MATRIX % 16);
static_assert(GROWN_ROW == VEHICLES * sizeof(uint32_t));

constexpr Move MOVES[] = {
    {REASONS, MATRIX, VEHICLES * sizeof(uint32_t)},
    {MATRIX, MATRIX_END, VEHICLES *GROWN_ROW},
};

constexpr cap::FnAt REASON_ZONE3_A[] = {{Build::steam_1_0_145, 0x3570327, "c7 84 86 30 01 00 00 03 00 00 00"}};
constexpr cap::FnAt REASON_ZONE3_B[] = {{Build::steam_1_0_145, 0x3570346, "c7 84 86 34 01 00 00 03 00 00 00"}};
constexpr cap::FnAt REASON_ZONE4_A[] = {{Build::steam_1_0_145, 0x3570387, "c7 84 86 30 01 00 00 04 00 00 00"}};
constexpr cap::FnAt REASON_ZONE4_B[] = {{Build::steam_1_0_145, 0x35703aa, "c7 84 86 34 01 00 00 04 00 00 00"}};
constexpr cap::FnAt REASON_ZONE1_A[] = {{Build::steam_1_0_145, 0x3570417, "c7 84 86 30 01 00 00 03 00 00 00"}};
constexpr cap::FnAt REASON_ZONE1_B[] = {{Build::steam_1_0_145, 0x357043a, "c7 84 86 34 01 00 00 03 00 00 00"}};
constexpr cap::FnAt REASON_TYPE1[] = {{Build::steam_1_0_145, 0x357047a, "c7 84 86 30 01 00 00 01 00 00 00"}};
constexpr cap::FnAt REASON_WALK_READ[] = {{Build::steam_1_0_145, 0x3570506, "42 83 bc 8e 30 01 00 00 04"}};
constexpr cap::FnAt REASON_WALK_STORE[] = {{Build::steam_1_0_145, 0x357055b, "42 c7 84 8e 30 01 00 00 03 00 00 00"}};
constexpr cap::FnAt REASON_DIAGONAL[] = {{Build::steam_1_0_145, 0x35705ed, "83 bc 8e 30 01 00 00 03"}};
constexpr cap::FnAt REASON_INDEX_READ[] = {{Build::steam_1_0_145, 0x3570b08, "44 8b 8c 96 30 01 00 00"}};
constexpr cap::FnAt REASON_INDEX_STORE[] = {{Build::steam_1_0_145, 0x3570b2a, "44 89 94 96 30 01 00 00"}};
constexpr cap::FnAt REASON_PAIR[] = {{Build::steam_1_0_145, 0x3570f93, "83 bc 86 30 01 00 00 03"}};
constexpr cap::FnAt REASON_NEAR_OUTER[] = {{Build::steam_1_0_145, 0x357169d, "8b 8c 8e 30 01 00 00"}};
constexpr cap::FnAt REASON_NEAR_INNER[] = {{Build::steam_1_0_145, 0x35716da, "8b 8c 9e 30 01 00 00"}};
constexpr cap::FnAt REASON_POST[] = {{Build::steam_1_0_145, 0x3571abf, "8b 84 86 30 01 00 00"}};
constexpr cap::FnAt REASON_CAR_SHORTCUT[] = {{Build::steam_1_0_145, 0x3571c35, "83 bc be 30 01 00 00 03"}};
constexpr cap::FnAt REASON_CAR[] = {{Build::steam_1_0_145, 0x3571d13, "83 bc be 30 01 00 00 03"}};
constexpr cap::FnAt MATRIX_BASE[] = {{Build::steam_1_0_145, 0x3570206, "48 8d be 9c 01 00 00"}};
constexpr cap::FnAt ROW_DIAGONAL[] = {{Build::steam_1_0_145, 0x35705bb, "48 6b c1 6c"}};
constexpr cap::FnAt ROW_PAIR_OUTER[] = {{Build::steam_1_0_145, 0x3570f3c, "48 6b c8 6c"}};
constexpr cap::FnAt ROW_PAIR_INNER[] = {{Build::steam_1_0_145, 0x3570f68, "48 6b c0 6c"}};
constexpr cap::FnAt ROW_NEAR[] = {{Build::steam_1_0_145, 0x3571846, "48 6b fb 6c"}};
constexpr cap::FnAt BOUND_REASON_WALK[] = {{Build::steam_1_0_145, 0x35704fc, "49 83 f9 1b"}};
constexpr cap::FnAt BOUND_DIAGONAL[] = {{Build::steam_1_0_145, 0x35705e1, "48 83 f9 1b"}};
constexpr cap::FnAt BOUND_PAIR[] = {{Build::steam_1_0_145, 0x3570f83, "48 83 f8 1b"}};
constexpr cap::FnAt BOUND_NEAR_OUTER[] = {{Build::steam_1_0_145, 0x3571694, "80 f9 1b"}};
constexpr cap::FnAt BOUND_NEAR_INNER[] = {{Build::steam_1_0_145, 0x35716d0, "48 83 fb 1b"}};
constexpr cap::FnAt BOUND_TYPE1[] = {{Build::steam_1_0_145, 0x3570453, "48 83 f8 1b"}};
constexpr cap::FnAt BOUND_ZONE3[] = {{Build::steam_1_0_145, 0x3570336, "48 83 f9 1b"}};
constexpr cap::FnAt BOUND_ZONE4[] = {{Build::steam_1_0_145, 0x3570396, "48 83 f9 1b"}};
constexpr cap::FnAt BOUND_ZONE1[] = {{Build::steam_1_0_145, 0x3570426, "48 83 f9 1b"}};
constexpr cap::FnAt BOUND_CAR[] = {{Build::steam_1_0_145, 0x3571c2f, "48 83 ff 1a"}};
constexpr cap::FnAt S25_MATRIX_BASE[] = {{Build::steam_1_0_145, 0x356d81b, "48 8d ab dc 01 00 00"}};
constexpr cap::FnAt S25_ROW[] = {{Build::steam_1_0_145, 0x356d844, "48 6b c9 6c"}};
constexpr cap::FnAt S25_REASON_CLEAR[] = {{Build::steam_1_0_145, 0x356d8cc, "c7 84 8b 70 01 00 00 00 00 00 00"}};
constexpr cap::FnAt ENGINEER_BOUND[] = {{Build::steam_1_0_145, 0x2a57439, "40 80 ff 1a"}};
constexpr cap::FnAt ENGINEER_REASON[] = {{Build::steam_1_0_145, 0x2a57448, "83 bc 88 70 01 00 00 03"}};
constexpr cap::FnAt MARSHALS_BOUND[] = {{Build::steam_1_0_145, 0x3d29cc, "48 83 fb 1a"}};
constexpr cap::FnAt MARSHALS_REASON[] = {{Build::steam_1_0_145, 0x3d29e0, "83 bc 98 70 01 00 00 02"}};
constexpr cap::FnAt TELEMETRY_REASON[] = {{Build::steam_1_0_145, 0x2d02c68, "8b 94 ba 70 01 00 00"}};
constexpr cap::FnAt WHEEL_BOUND[] = {{Build::steam_1_0_145, 0x2fded4d, "49 83 fe 1a"}};
constexpr cap::FnAt WHEEL_REASON[] = {{Build::steam_1_0_145, 0x2fded5a, "42 8b 9c b0 70 01 00 00"}};

constexpr Accessor ACCESSORS[] = {
    {"site_Sess_Flags_AllocSize", Field::imm, OWNER_SIZE},
    {.site = "Sess_Flags_UpdateYellowReasons+0x447",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_ZONE3_A},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x466",
     .field = Field::disp,
     .old_value = 0x134,
     .fn = {"<image>", REASON_ZONE3_B},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x4a7",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_ZONE4_A},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x4ca",
     .field = Field::disp,
     .old_value = 0x134,
     .fn = {"<image>", REASON_ZONE4_B},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x537",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_ZONE1_A},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x55a",
     .field = Field::disp,
     .old_value = 0x134,
     .fn = {"<image>", REASON_ZONE1_B},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x59a",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_TYPE1},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x626",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_WALK_READ},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x67b",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_WALK_STORE},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x70d",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_DIAGONAL},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0xc28",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_INDEX_READ},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0xc4a",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_INDEX_STORE},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x10b3",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_PAIR},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x17bd",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_NEAR_OUTER},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x17fa",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_NEAR_INNER},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1bdf",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_POST},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1d55",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_CAR_SHORTCUT},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1e33",
     .field = Field::disp,
     .old_value = 0x130,
     .fn = {"<image>", REASON_CAR},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x326",
     .field = Field::disp,
     .old_value = 0x19c,
     .fn = {"<image>", MATRIX_BASE},
     .frame = FRAME},
    {.site = "Sess_Flags_UpdateYellowReasons+0x6db",
     .field = Field::imm_wide,
     .old_value = STOCK_ROW,
     .value = GROWN_ROW,
     .fn = {"<image>", ROW_DIAGONAL}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x105c",
     .field = Field::imm_wide,
     .old_value = STOCK_ROW,
     .value = GROWN_ROW,
     .fn = {"<image>", ROW_PAIR_OUTER}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1088",
     .field = Field::imm_wide,
     .old_value = STOCK_ROW,
     .value = GROWN_ROW,
     .fn = {"<image>", ROW_PAIR_INNER}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1966",
     .field = Field::imm_wide,
     .old_value = STOCK_ROW,
     .value = GROWN_ROW,
     .fn = {"<image>", ROW_NEAR}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x61c",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = VEHICLES,
     .fn = {"<image>", BOUND_REASON_WALK}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x701",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = VEHICLES,
     .fn = {"<image>", BOUND_DIAGONAL}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x10a3",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = VEHICLES,
     .fn = {"<image>", BOUND_PAIR}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x17b4",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = VEHICLES,
     .fn = {"<image>", BOUND_NEAR_OUTER}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x17f0",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = VEHICLES,
     .fn = {"<image>", BOUND_NEAR_INNER}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x573",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = VEHICLES,
     .fn = {"<image>", BOUND_TYPE1}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x456",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = PAIRED_END,
     .fn = {"<image>", BOUND_ZONE3}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x4b6",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = PAIRED_END,
     .fn = {"<image>", BOUND_ZONE4}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x546",
     .field = Field::imm,
     .old_value = STOCK_SLOTS,
     .value = PAIRED_END,
     .fn = {"<image>", BOUND_ZONE1}},
    {.site = "Sess_Flags_UpdateYellowReasons+0x1d4f",
     .field = Field::imm,
     .old_value = STOCK_SLOTS - 1,
     .value = VEHICLES - 1,
     .fn = {"<image>", BOUND_CAR}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x16b",
     .field = Field::disp,
     .old_value = 0x1dc,
     .fn = {"<image>", S25_MATRIX_BASE}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x194",
     .field = Field::imm_wide,
     .old_value = STOCK_ROW,
     .value = GROWN_ROW,
     .fn = {"<image>", S25_ROW}},
    {.site = "Sess_Rules_DisqualifyForPenaltyPoints+0x21c",
     .field = Field::disp,
     .old_value = 0x170,
     .fn = {"<image>", S25_REASON_CLEAR}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0x449",
     .field = Field::imm,
     .old_value = STOCK_SLOTS - 1,
     .value = VEHICLES - 1,
     .fn = {"<image>", ENGINEER_BOUND}},
    {.site = "Game_Engineer_OnSafetyCarMessage+0x458",
     .field = Field::disp,
     .old_value = 0x170,
     .fn = {"<image>", ENGINEER_REASON}},
    {.site = "Game_RaceMarshalSystem_Update+0x3ec",
     .field = Field::imm,
     .old_value = STOCK_SLOTS - 1,
     .value = VEHICLES - 1,
     .fn = {"<image>", MARSHALS_BOUND}},
    {.site = "Game_RaceMarshalSystem_Update+0x400", .field = Field::disp, .old_value = 0x170, .fn = {"<image>", MARSHALS_REASON}},
    {.site = "Game_TelemetryUdp_UpdateCarDrsAndDamage+0x678",
     .field = Field::disp,
     .old_value = 0x170,
     .fn = {"<image>", TELEMETRY_REASON}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x31dd",
     .field = Field::imm,
     .old_value = STOCK_SLOTS - 1,
     .value = VEHICLES - 1,
     .fn = {"<image>", WHEEL_BOUND}},
    {.site = "Game_ThrustmasterLcd_UpdateSectors+0x31ea",
     .field = Field::disp,
     .old_value = 0x170,
     .fn = {"<image>", WHEEL_REASON}},
};

constexpr bool rows_ok()
{
    for (size_t i = 1; i < std::size(ACCESSORS); i++)
        if (!cap::is_image(ACCESSORS[i].fn) || !cap::fn_table_ok(ACCESSORS[i].fn.at))
            return false;
    return true;
}
static_assert(rows_ok());

// cmp dword ptr [rdx + rax*8 + 0x40], 0: the zone pass's per-car table read, car rax, for setne r8b.
constexpr uintptr_t TYPE1_TABLE_RVA = 0x357048f;
constexpr uintptr_t TYPE1_TABLE_NEXT = 0x3570494;
constexpr uint8_t TYPE1_TABLE_BYTES[] = {0x83, 0x7c, 0xc2, 0x40, 0x00};
// test dword ptr [r10 + r8*4], r9d; je: an incident's car bitset, word r8 (the id >> 5), bit r9d.
constexpr uintptr_t INCIDENT_BIT_RVA = 0x3570636;
constexpr uintptr_t INCIDENT_BIT_CLEAR = 0x3570620;
constexpr uint8_t INCIDENT_BIT_BYTES[] = {0x47, 0x85, 0x0c, 0x82, 0x74, 0xe4};
// mov ecx, [rdx + rcx*8 + 0x40]; mov [rsp + 0x44], ecx: the diagonal pass's per-car table read, car rcx.
constexpr uintptr_t DIAGONAL_TABLE_RVA = 0x357065a;
constexpr uintptr_t DIAGONAL_TABLE_NEXT = 0x3570662;
constexpr uint64_t DIAGONAL_TABLE_SLOT = 0x44;
constexpr uint8_t DIAGONAL_TABLE_BYTES[] = {0x8b, 0x4c, 0xca, 0x40, 0x89, 0x4c, 0x24, 0x44};
// cmp dword ptr [rcx + r14*8 + 0x40], 0: the nearby walk's per-car table read, car r14, for setne bpl.
constexpr uintptr_t NEAR_TABLE_RVA = 0x3571737;
constexpr uintptr_t NEAR_TABLE_NEXT = 0x357173d;
constexpr uint8_t NEAR_TABLE_BYTES[] = {0x42, 0x83, 0x7c, 0xf1, 0x40, 0x00};
// mov rcx, [rbx + 0xa8]: slot 25 after its row clear, the record in rax and the matrix base in rbp.
constexpr uintptr_t ROW_TAIL_RVA = 0x356d87d;
constexpr uint8_t ROW_TAIL_BYTES[] = {0x48, 0x8b, 0x8b, 0xa8, 0x00, 0x00, 0x00};
// mov rax, [rdx + 8]; mov dword ptr [rax], 0x1b: the replay writer's entry (this in rcx, the stream in rdx).
constexpr uintptr_t STREAM_WRITE_RVA = 0x3584110;
constexpr uintptr_t STREAM_WRITE_RET = 0x35842a8;
constexpr uint8_t STREAM_WRITE_BYTES[] = {0x48, 0x8b, 0x42, 0x08, 0xc7, 0x00, 0x1b, 0x00, 0x00, 0x00};
// push rsi; mov rax, [rdx + 8]: the replay readers' entries, each with a ret after its pop rsi.
constexpr uintptr_t STREAM_READ_RVA = 0x35842b0;
constexpr uintptr_t STREAM_READ_RET = 0x358443d;
constexpr uintptr_t STREAM_READ_TWIN_RVA = 0x3584440;
constexpr uintptr_t STREAM_READ_TWIN_RET = 0x35845cd;
constexpr uint8_t STREAM_READ_BYTES[] = {0x56, 0x48, 0x8b, 0x42, 0x08};
constexpr uint8_t RET[] = {0xc3};

std::atomic<bool> said_table{}, said_bit{}, said_write{}, said_read{}, said_other{};

uint64_t image(uintptr_t rva) { return cap::game_image() + rva; }

void left_out(std::atomic<bool> &said, const char *what, uint64_t id)
{
    if (!said.exchange(true))
        swofty::log("[cap] yellow flags: %s of vehicle %llu reads as unset (logged once)", what, (unsigned long long)id);
}

// The per-car table at [this + 0xd8] (from Sess_RuleManager_ResolveSubsystems: [[this + 0x78] + 0x3a8]) and the pair
// walk's car-mask object at [this + 0xc8] ([[this + 0x78] + 0x488]) have no proven owner yet: name their vtables once.
std::atomic<bool> said_owners{};

uint64_t vtable_rva(uintptr_t object)
{
    if (!object || !swofty::mem::readable(object, sizeof(uintptr_t)))
        return 0;
    const uintptr_t vt = *reinterpret_cast<const uintptr_t *>(object);
    return vt > cap::game_image() ? vt - cap::game_image() : 0;
}

void owners_said(const safetyhook::Context &c, uintptr_t table)
{
    if (said_owners.exchange(true))
        return;
    uintptr_t sub[0x100 / sizeof(uintptr_t)]{};
    if (swofty::mem::readable(c.rsi, sizeof sub))
        std::memcpy(sub, reinterpret_cast<const void *>(c.rsi), sizeof sub);
    swofty::log("[cap] yellow flags: the per-car table is 0x%llx (vtable rva 0x%llx, this+0xd8 %s), the pair walk's car "
                "masks 0x%llx (vtable rva 0x%llx), the helper 0x%llx (vtable rva 0x%llx)",
                (unsigned long long)table, (unsigned long long)vtable_rva(table), sub[0xd8 / 8] == table ? "agrees" : "differs",
                (unsigned long long)sub[0xc8 / 8], (unsigned long long)vtable_rva(sub[0xc8 / 8]),
                (unsigned long long)sub[0x78 / 8], (unsigned long long)vtable_rva(sub[0x78 / 8]));
}

void on_type1_table(safetyhook::Context &c)
{
    owners_said(c, c.rdx);
    if (c.rax < STOCK_SLOTS)
        return;
    c.rflags |= ZF;
    c.rip = image(TYPE1_TABLE_NEXT);
    left_out(said_table, "the per-car table entry", c.rax);
}

void on_incident_bit(safetyhook::Context &c)
{
    if (!c.r8)
        return;
    c.rip = image(INCIDENT_BIT_CLEAR);
    left_out(said_bit, "an incident's car bit", (c.r8 << 5) | (c.rcx & 31));
}

void on_diagonal_table(safetyhook::Context &c)
{
    owners_said(c, c.rdx);
    if (c.rcx < STOCK_SLOTS)
        return;
    const uint64_t id = c.rcx;
    std::memset(reinterpret_cast<void *>(c.rsp + DIAGONAL_TABLE_SLOT), 0, sizeof(uint32_t));
    c.rcx = 0;
    c.rip = image(DIAGONAL_TABLE_NEXT);
    left_out(said_table, "the per-car table entry", id);
}

void on_near_table(safetyhook::Context &c)
{
    owners_said(c, c.rcx);
    if (c.r14 < STOCK_SLOTS)
        return;
    c.rflags |= ZF;
    c.rip = image(NEAR_TABLE_NEXT);
    left_out(said_table, "the per-car table entry", c.r14);
}

void on_row_tail(safetyhook::Context &c)
{
    const uint64_t id = *reinterpret_cast<const uint8_t *>(c.rax + VEHICLE_ID);
    if (id >= VEHICLES || c.rbp != c.rbx + GROWN_MATRIX)
        return;
    std::memset(reinterpret_cast<uint8_t *>(c.rbp + id * GROWN_ROW + STOCK_ROW), 0, GROWN_ROW - STOCK_ROW);
}

uint8_t *grown_matrix(uint64_t self)
{
    const uint64_t owner = self - FRAME;
    if (owner && owner == cap::ext::latest(plan))
        return reinterpret_cast<uint8_t *>(owner + GROWN_MATRIX);
    if (!said_other.exchange(true))
        swofty::log("[cap] yellow flags: a replay copy ran on 0x%llx, not the grown Sess_Flags at 0x%llx; the game's copy "
                    "ran (logged once)",
                    (unsigned long long)owner, (unsigned long long)cap::ext::latest(plan));
    return nullptr;
}

void stream_said(std::atomic<bool> &said, const char *what, uint32_t rows)
{
    if (!said.exchange(true))
        swofty::log("[cap] yellow flags: the replay %s %u rows of the pair matrix (logged once)", what, rows);
}

// The network flag rows (27 rows of 33 dwords at this + 0xdb8, written by Game_NetworkFlagManager_StartReceivingId and
// OR-reduced by UpdateYellowReasons for the cars it does not simulate): how full they are at the 1st, 1000th and
// 100000th replay write, so a run shows whether an offline race uses them.
constexpr uint64_t NETWORK_ROWS = 0xdb8;
constexpr uint32_t NETWORK_COLUMNS = 33;
std::atomic<uint64_t> writes{};

void network_rows_said(uint64_t self)
{
    const uint64_t n = writes.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n != 1 && n != 1000 && n != 100000)
        return;
    const auto *rows = reinterpret_cast<const uint32_t *>(self + NETWORK_ROWS);
    uint32_t nonzero = 0, used = 0;
    for (uint32_t r = 0; r < STOCK_SLOTS; r++) {
        uint32_t here = 0;
        for (uint32_t k = 0; k < NETWORK_COLUMNS; k++)
            here += rows[r * NETWORK_COLUMNS + k] != 0;
        nonzero += here;
        used += here != 0;
    }
    swofty::log("[cap] yellow flags: replay write %llu: the network flag rows hold %u nonzero dwords in %u of %u rows",
                (unsigned long long)n, nonzero, used, STOCK_SLOTS);
}

void on_stream_write(safetyhook::Context &c)
{
    uint8_t *matrix = grown_matrix(c.rcx);
    if (!matrix)
        return;
    auto *cursor = reinterpret_cast<uint8_t **>(c.rdx + 8);
    const uint32_t rows = STOCK_SLOTS;
    std::memcpy(*cursor, &rows, sizeof rows);
    *cursor += sizeof rows;
    for (uint32_t r = 0; r < STOCK_SLOTS; r++) {
        std::memcpy(*cursor, matrix + r * GROWN_ROW, STOCK_ROW);
        *cursor += STOCK_ROW;
    }
    c.rip = image(STREAM_WRITE_RET);
    stream_said(said_write, "writer wrote", rows);
    network_rows_said(c.rcx);
}

void read_rows(safetyhook::Context &c, uintptr_t ret)
{
    uint8_t *matrix = grown_matrix(c.rcx);
    if (!matrix)
        return;
    auto *cursor = reinterpret_cast<uint8_t **>(c.rdx + 8);
    uint32_t rows = 0;
    std::memcpy(&rows, *cursor, sizeof rows);
    *cursor += sizeof rows;
    for (uint32_t r = 0; r < rows; r++) {
        if (r < VEHICLES) {
            std::memcpy(matrix + r * GROWN_ROW, *cursor, STOCK_ROW);
            std::memset(matrix + r * GROWN_ROW + STOCK_ROW, 0, GROWN_ROW - STOCK_ROW);
        }
        *cursor += STOCK_ROW;
    }
    for (uint32_t r = std::max(rows, STOCK_SLOTS); r < VEHICLES; r++)
        std::memset(matrix + r * GROWN_ROW, 0, GROWN_ROW);
    c.rip = image(ret);
    stream_said(said_read, "reader read", rows);
}

void on_stream_read(safetyhook::Context &c) { read_rows(c, STREAM_READ_RET); }

void on_stream_read_twin(safetyhook::Context &c) { read_rows(c, STREAM_READ_TWIN_RET); }

struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn fn;
    const char *what;
};

constexpr Site SITES[] = {
    {TYPE1_TABLE_RVA, TYPE1_TABLE_BYTES, on_type1_table, "Sess_Flags_UpdateYellowReasons+0x5af"},
    {INCIDENT_BIT_RVA, INCIDENT_BIT_BYTES, on_incident_bit, "Sess_Flags_UpdateYellowReasons+0x756"},
    {DIAGONAL_TABLE_RVA, DIAGONAL_TABLE_BYTES, on_diagonal_table, "Sess_Flags_UpdateYellowReasons+0x77a"},
    {NEAR_TABLE_RVA, NEAR_TABLE_BYTES, on_near_table, "Sess_Flags_UpdateYellowReasons+0x1857"},
    {ROW_TAIL_RVA, ROW_TAIL_BYTES, on_row_tail, "Sess_Rules_DisqualifyForPenaltyPoints+0x1cd"},
    {STREAM_WRITE_RVA, STREAM_WRITE_BYTES, on_stream_write, "Sess_Flags_WriteYellowPairs"},
    {STREAM_READ_RVA, STREAM_READ_BYTES, on_stream_read, "Live_IReplayRecordable_VSlot5"},
    {STREAM_READ_TWIN_RVA, STREAM_READ_BYTES, on_stream_read_twin, "Live_IReplayRecordable_VSlot8"},
};

constexpr uintptr_t RETS[] = {STREAM_WRITE_RET, STREAM_READ_RET, STREAM_READ_TWIN_RET};

bool matches(uintptr_t rva, std::span<const uint8_t> bytes)
{
    return !std::memcmp(reinterpret_cast<const void *>(image(rva)), bytes.data(), bytes.size());
}

bool prepare()
{
    char value[runtime::env_switch::VALUE];
    if (!runtime::env_switch::read(ENV, value)) {
        swofty::log("[cap] yellow flags: %s is %s, not 1, so the plan is refused", ENV, value);
        return false;
    }
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] yellow flags: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    if (!runtime::env_switch::read(GUARD_ENV, value)) {
        swofty::log("[cap] yellow flags: %s is %s; 1 is required (its mask walk keeps the cars past 26 out of the stack "
                    "masks), so the plan is refused",
                    GUARD_ENV, value);
        return false;
    }
    const Layout l = layout(plan);
    if (!l.ok || l.offset[0] != GROWN_REASONS || l.offset[1] != GROWN_MATRIX) {
        swofty::log("[cap] yellow flags: the moved arrays are not at 0x%x and 0x%x (%s), so the plan is refused", GROWN_REASONS,
                    GROWN_MATRIX, l.ok ? "the layout moved" : l.error);
        return false;
    }
    return true;
}

bool finish(uint64_t, uint64_t)
{
    for (uintptr_t ret : RETS)
        if (!matches(ret, RET)) {
            swofty::log("[cap] yellow flags: no ret at 0x%llx", (unsigned long long)image(ret));
            return false;
        }
    std::optional<safetyhook::MidHook> made[std::size(SITES)];
    for (size_t i = 0; i < std::size(SITES); i++) {
        const Site &s = SITES[i];
        const uint64_t at = image(s.rva);
        if (!matches(s.rva, s.bytes)) {
            swofty::log("[cap] yellow flags: the code at %s (0x%llx) differs", s.what, (unsigned long long)at);
            return false;
        }
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), s.fn, safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != s.bytes.size() || !cap::claim_hook(plan, s.what, at, s.bytes.size())) {
            swofty::log("[cap] yellow flags: the hook at %s (0x%llx) did not install over %zu bytes", s.what,
                        (unsigned long long)at, s.bytes.size());
            return false;
        }
        made[i] = std::move(*hook);
    }
    auto *installed = new std::optional<safetyhook::MidHook>[std::size(SITES)];
    for (size_t i = 0; i < std::size(SITES); i++)
        installed[i] = std::move(made[i]);
    for (size_t i = 0; i < std::size(SITES); i++)
        if (!installed[i]->enable()) {
            // A worker can be in an enabled hook's trampoline, so the hooks stay allocated.
            for (size_t k = 0; k < std::size(SITES); k++)
                (void)installed[k]->disable();
            swofty::log("[cap] yellow flags: the hook at %s did not enable", SITES[i].what);
            return false;
        }
    swofty::log("[cap] yellow flags: the flags hold %u vehicles at +0x%x and the pair matrix %ux%u at +0x%x (rows 0x%x); "
                "the game's held %u at +0x%x and +0x%x; %zu hooks",
                VEHICLES, GROWN_REASONS, VEHICLES, VEHICLES, GROWN_MATRIX, GROWN_ROW, STOCK_SLOTS, REASONS, MATRIX,
                std::size(SITES));
    return true;
}

}

const Plan plan{
    .name = "yellow flags",
    .env = ENV,
    .owner = Owner::heap("site_Sess_Flags_AllocSize", OWNER_SIZE),
    .moves = MOVES,
    .accessors = ACCESSORS,
    .finish = finish,
    .after = "marshal zone",
    .ready = "site_Sess_Flags_Allocated",
    .prepare = prepare,
    .ready_zero = {REASONS, MATRIX},
};

bool grown() { return applied(plan); }

}
