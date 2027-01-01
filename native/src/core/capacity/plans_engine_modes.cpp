#include "core/capacity/wide_plan.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_engine_modes.hpp"

#include "core/capacity/port.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <windows.h>

#include <iterator>

// The EngineModeAvailabilityManager (Steam vtables 0x14578cd40 and, at +0x20, 0x14578ce70; global 0x146070c28, type
// key 0x146070c78): Game_GameConfig_AddAllSystems allocates it at 0x368 bytes, align 8
// (site_Game_EngineModeAvailabilityManager_AllocSize), and builds it inline, zeroing +0x28 to +0x368. From +0x28 it keeps
// one 0x20-byte lock record per vehicle id, room for 26 and nothing after them: eight dwords of lock reason bits, the
// fuel mix lock in +0x0 to +0xc and the ERS lock in +0x10 to +0x1c. The practice programmes, the session type handler
// and the AvailableFuelMixSubsystem set and clear reasons; Game_ErsSystem_Update reads +0x18 and sets bit 9 of +0x1c;
// the HUD dials, the MFD car settings panel and Ui_Unk_141766b30 read them. Every reader and writer that names a vehicle
// indexes the records by its id with no bound, so from 27 cars the ids past 25 land past the owner: the
// AvailableFuelMixSubsystem's two vehicle loops at race session enter OR bits into the next heap block (drive's
// intermittent fault at the session change), and at 32 cars into the vehicle vector the same loop reads next.
//
// The plan grows the owner in place to 64 records (+0x28 to +0x828); no field moves. The ready hook zeroes the grown
// records before the constructor runs. The walks that cover every record by a fixed end run to 64: vtable slot 17's
// reset (`mov r8d, 0x340`), Game_SessionMsg_Handle_SetClearSlotFlagBits's walk (`cmp rcx, 0x38c`), and in ported copies of three protected bodies (ports_engine_modes.inc) slot 14's reset,
// the AvailableFuelMixSubsystem's session enter walk and the session type handler's eleven walks. Save and load
// (vtable slots 4 and 5 at +0x20, the second protected) keep moving the 26 stock records, so the stream keeps its stock
// size: the records past 25 are not saved or restored (a degrade until a later change widens the stream).
//
// SWOFTY_CAP_ENGINE_MODES=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the session flag slots
// clamp (SWOFTY_CAP_SESSION_FLAG_SLOTS_CLAMP) stands down. With SWOFTY_FIELD_CENSUS set each new owner is published as
// `emam`.

namespace swofty_core::capacity::engine_modes {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;
using port::Port;
using port::PortImm;
using port::PortSet;

constexpr const char *ENV = "SWOFTY_CAP_ENGINE_MODES";
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t STOCK_SIZE = 0x368;
constexpr uint32_t RECORDS = 0x28, RECORD = 0x20, STOCK_RECORDS = 26;
constexpr uint32_t STOCK_BYTES = STOCK_RECORDS * RECORD, GROWN_BYTES = VEHICLES * RECORD;
constexpr uint32_t GROWN_END = RECORDS + GROWN_BYTES;
static_assert(RECORDS + STOCK_RECORDS * RECORD == STOCK_SIZE && VEHICLES % 2 == 0);

// Vtable slot 17 (0x142454820): memset(this + 0x28, 0, 0x340). Game_SessionMsg_Handle_SetClearSlotFlagBits, the .text
// twin of the AvailableFuelMixSubsystem's session enter body, walks every record by the same fixed end as the port.
constexpr cap::FnAt SLOT17_RESET[] = {{Build::steam_1_0_145, 0x2454824, "41 b8 40 03 00 00"}};
constexpr cap::FnAt TWIN_WALK_END[] = {{Build::steam_1_0_145, 0x2907dae, "48 81 f9 8c 03 00 00"}};
static_assert(cap::fn_table_ok(SLOT17_RESET) && cap::fn_table_ok(TWIN_WALK_END));

constexpr uint32_t WALK_START = 0x4c, WALK_STEP = 0x40;
constexpr uint32_t WALK_END = WALK_START + STOCK_RECORDS / 2 * WALK_STEP, GROWN_WALK_END = WALK_START + VEHICLES / 2 * WALK_STEP;
static_assert(WALK_END == 0x38c && GROWN_WALK_END == 0x84c);

constexpr Accessor ACCESSORS[] = {
    {"site_Game_EngineModeAvailabilityManager_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "EngineModeAvailabilityManager reset (slot 17)+0x4",
     .field = Field::imm,
     .old_value = STOCK_BYTES,
     .value = GROWN_BYTES,
     .fn = {"<image>", SLOT17_RESET}},
    {.site = "Game_SessionMsg_Handle_SetClearSlotFlagBits+0xce",
     .field = Field::imm,
     .old_value = WALK_END,
     .value = GROWN_WALK_END,
     .fn = {"<image>", TWIN_WALK_END}},
};

#include "core/capacity/ports_engine_modes.inc"

static_assert(port::ports_ok(PORTS));

constexpr PortSet PORT_SETS[] = {{port::NO_EXTENSION, PORTS}};

bool census = false;

bool prepare()
{
    if (!wide_plan::asked("engine mode records", ENV) || !wide_plan::on_steam("engine mode records"))
        return false;
    census = runtime::field_census::requested();
    return true;
}

void owner_ready(void *owner, uint32_t)
{
    if (census)
        runtime::field_census::publish("emam", owner);
}

bool finish(uint64_t, uint64_t)
{
    if (!port::apply_ports(plan, PORT_SETS))
        return false;
    swofty::log("[cap] engine mode records: %u lock records of 0x%x bytes from +0x%x; %zu rows and %zu ported protected "
                "bodies; save and load keep the %u stock records",
                VEHICLES, RECORD, RECORDS, std::size(ACCESSORS), std::size(PORTS), STOCK_RECORDS);
    return true;
}

}

const Plan plan{
    .name = "engine mode records",
    .env = ENV,
    .owner = Owner::heap("site_Game_EngineModeAvailabilityManager_AllocSize", STOCK_SIZE, GROWN_END),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Game_EngineModeAvailabilityManager_Allocated",
    .prepare = prepare,
    .owner_ready = owner_ready,
};

}
