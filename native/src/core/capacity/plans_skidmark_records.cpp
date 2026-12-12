#include "core/capacity/plans_skidmark_records.hpp"

#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"
#include "core/capacity/wide_plan.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <utility>

// The skidmark system (the object Render_Skidmarks_Update, Steam 0x144722010, runs on) keeps one 0xb10-byte record per
// car in a heap block at [this+0x41a0]: five 0x230-byte layers (their layer pointers at +0xa8, +0x2d8, +0x508, +0x738
// and +0x968), the car's last position at +0xaf0, its state at +0xb00 and its distance at +0xb04. Its init (Steam
// 0x1447202c0) allocates the block from the render allocator at 0x16200 bytes, align 0x10 (`mov edx, 0x16200` at
// +0x551), builds the 32 records with the record init (0x1447777f0, a leaf) in 32 unrolled calls, stores the block at
// +0x708 and later sets every record's state and distance, two records a step. The update's car loop runs to the live
// vehicle count and writes the state and distance of car i's record, so with 32 cars and the safety car car 32 writes
// past the block (lane ai's census, build/ai/out/rank2.tsv); its car position walk (+0x80c) and its draw pass (+0x9e8)
// index the records by car the same way.
//
// The plan grows the block to 64 records (0x2c400 bytes); every record keeps its offset. Its rows are the allocation
// size and each walk over every record by a fixed end: the init's state walk (+0xece), the update's layer clear (+0x2c6)
// and its nearest-records walk (`cmp r8, 0x20` at +0x644, which picks the three nearest records that have a layer), the
// two clear walks of 0x144713c50 (+0x105, +0x1dde), the layer release of 0x144726210 (+0xce7) and the layer clear of
// 0x14472a290 (+0xc5), and in a ported copy of the protected body behind thunk 0x144721530, its twin layer clear
// (ports_skidmark_records.inc). A mid hook on the init's store of the block builds records 32 to 63 with the record
// init. The teardown (0x144725e50) frees the block whole.
//
// SWOFTY_CAP_SKIDMARK_RECORDS=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the skidmark
// records clamp (SWOFTY_CAP_SKIDMARK_RECORDS_CLAMP) stands down.

namespace swofty_core::capacity::skidmark_records {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;
using port::Port;
using port::PortImm;
using port::PortSet;

constexpr const char *ENV = "SWOFTY_CAP_SKIDMARK_RECORDS";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_SKIDMARK_RECORDS"));

constexpr uint32_t RECORD = 0xb10, STOCK_RECORDS = 32;
constexpr uint32_t STOCK_SIZE = STOCK_RECORDS * RECORD, GROWN_SIZE = VEHICLES * RECORD;
static_assert(STOCK_SIZE == 0x16200 && GROWN_SIZE == 0x2c400 && VEHICLES % 2 == 0);

constexpr cap::FnAt BLOCK_SIZE[] = {{Build::steam_1_0_145, 0x4720811, "ba 00 62 01 00"}};
constexpr cap::FnAt INIT_STATES_END[] = {{Build::steam_1_0_145, 0x472118e, "48 3d 00 62 01 00"}};
constexpr cap::FnAt UPDATE_CLEAR_END[] = {{Build::steam_1_0_145, 0x47222d6, "48 81 ff 00 62 01 00"}};
constexpr cap::FnAt UPDATE_NEAREST_END[] = {{Build::steam_1_0_145, 0x4722654, "49 83 f8 20"}};
constexpr cap::FnAt RESET_CLEAR_END[] = {{Build::steam_1_0_145, 0x4713d55, "48 3d 00 62 01 00"}};
constexpr cap::FnAt RESET_CLEAR_END_2[] = {{Build::steam_1_0_145, 0x4715a2e, "48 3d 00 62 01 00"}};
constexpr cap::FnAt RELEASE_END[] = {{Build::steam_1_0_145, 0x4726ef7, "48 81 f9 00 62 01 00"}};
constexpr cap::FnAt CLEAR_END[] = {{Build::steam_1_0_145, 0x472a355, "48 3d 00 62 01 00"}};
static_assert(cap::fn_table_ok(BLOCK_SIZE) && cap::fn_table_ok(INIT_STATES_END) && cap::fn_table_ok(UPDATE_CLEAR_END) &&
              cap::fn_table_ok(UPDATE_NEAREST_END) && cap::fn_table_ok(RESET_CLEAR_END) && cap::fn_table_ok(RESET_CLEAR_END_2) &&
              cap::fn_table_ok(RELEASE_END) && cap::fn_table_ok(CLEAR_END));

constexpr Accessor ACCESSORS[] = {
    {.site = "skidmark init+0x551 (block size)",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", BLOCK_SIZE}},
    {.site = "skidmark init+0xece",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", INIT_STATES_END}},
    {.site = "Render_Skidmarks_Update+0x2c6",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", UPDATE_CLEAR_END}},
    {.site = "Render_Skidmarks_Update+0x644",
     .field = Field::imm,
     .old_value = STOCK_RECORDS,
     .value = VEHICLES,
     .fn = {"<image>", UPDATE_NEAREST_END}},
    {.site = "skidmark reset 0x144713c50+0x105",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", RESET_CLEAR_END}},
    {.site = "skidmark reset 0x144713c50+0x1dde",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", RESET_CLEAR_END_2}},
    {.site = "skidmark layer release 0x144726210+0xce7",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", RELEASE_END}},
    {.site = "skidmark layer clear 0x14472a290+0xc5",
     .field = Field::imm,
     .old_value = STOCK_SIZE,
     .value = GROWN_SIZE,
     .fn = {"<image>", CLEAR_END}},
};

#include "core/capacity/ports_skidmark_records.inc"

static_assert(port::ports_ok(PORTS));

constexpr PortSet PORT_SETS[] = {{port::NO_EXTENSION, PORTS}};

// The init's last record init call and its store of the block: mov [r14 + 0x41a0], r12.
constexpr runtime::Sig BLOCK_STORE{"skidmark block store",
                                   "48 81 C1 F0 56 01 00 E8 28 6E 05 00 4D 89 A6 A0 41 00 00 49 8B 8E 80 01 00 00",
                                   0x47209c8,
                                   runtime::Sig::addr,
                                   0,
                                   0xc,
                                   0,
                                   ".tls$"};
constexpr size_t BLOCK_STORE_LENGTH = 7;

constexpr uintptr_t RECORD_INIT_RVA = 0x47777f0;
constexpr uint8_t RECORD_INIT[] = {0x48, 0x89, 0xc8, 0xb9, 0x2b, 0x02, 0x00, 0x00, 0xc5, 0xf0, 0x57, 0xc9};

std::atomic<bool> live{false}, built_seen{false};

void on_block_store(safetyhook::Context &c)
{
    if (!c.r12 || !live.load(std::memory_order_acquire))
        return;
    const auto init = reinterpret_cast<void (*)(void *)>(swofty::api->module_base() + RECORD_INIT_RVA);
    for (uint32_t i = STOCK_RECORDS; i < VEHICLES; i++)
        init(reinterpret_cast<uint8_t *>(c.r12) + uint64_t(i) * RECORD);
    if (!built_seen.exchange(true))
        swofty::log("[cap] skidmark records: block 0x%llx: records %u to %u built (logged once)", (unsigned long long)c.r12,
                    STOCK_RECORDS, VEHICLES - 1);
}

bool prepare() { return wide_plan::steam_only(plan); }

bool finish(uint64_t, uint64_t)
{
    const uint64_t init = swofty::api->module_base() + RECORD_INIT_RVA;
    if (std::memcmp(reinterpret_cast<const void *>(init), RECORD_INIT, sizeof RECORD_INIT)) {
        swofty::log("[cap] skidmark records: the record init at 0x%llx differs", (unsigned long long)init);
        return false;
    }
    auto store = wide_plan::mid(plan, BLOCK_STORE, BLOCK_STORE_LENGTH, on_block_store);
    if (!store)
        return false;
    safetyhook::MidHook hooks[] = {std::move(*store)};
    if (!wide_plan::keep(hooks) || !port::apply_ports(plan, PORT_SETS))
        return false;
    live.store(true, std::memory_order_release);
    swofty::log("[cap] skidmark records: %u records of 0x%x bytes (block 0x%x); %zu rows, %zu ported protected body, the "
                "records past %u built at the block's store",
                VEHICLES, RECORD, GROWN_SIZE, std::size(ACCESSORS), std::size(PORTS), STOCK_RECORDS - 1);
    return true;
}

}

const Plan plan{
    .name = "skidmark records",
    .env = ENV,
    .owner = Owner::heap("skidmark init+0x551", STOCK_SIZE),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = finish,
    .prepare = prepare,
};

}
