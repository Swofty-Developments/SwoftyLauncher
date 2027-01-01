#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_track_surface.hpp"

#include "core/capacity/cache_plan.hpp"
#include "core/capacity/relocate.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <span>

// The track surface game system (Game_TrackInformationGameSystem, vtable 0x145877790 on Steam 1.0.145):
// Game_GameConfig_AddAllSystems allocates it at 0xfd8 bytes (site_Game_TrackInformationGameSystem_AllocSize) and
// builds it inline. Per car it keeps four wheel records of 0x1c bytes from +0x24 (stride 0x70) and a surface pointer
// at +0xe28, both for 32 cars, with the system's own fields from +0xf28 on. Game_TrackSurface_UpdateWheelRecords walks
// the live vehicle table, writes the records by table index and reads the pointers by car id;
// Game_TrackInformationGameSystem_VSlot11 fills the pointers at session setup for every car of the table; the physics
// wheel sample (Car_Surface_SampleAt) reads a car's records by its id. From 33 vehicles the walk faults on car 32's
// null pointer at +0xf28 (drive's run 20261212-224412-f1) and the sample reads past the records.
//
// The plan moves both arrays past the stock bytes and grows them to VEHICLES cars: the records to +0xfe4 and the
// pointers to +0x2be8 (a 0x2df0-byte owner); the system's fields stay where they are. The rows are every instruction
// that addresses the arrays from the owner: the constructor's record loop (start and end), VSlot11's pointer store, the
// update's record base, pointer read and averaging pass. Car_Surface_SampleAt builds the record base from its own
// registers and reads two fields beside it, three instructions in eight bytes, so a mid hook there adds the move's
// distance to the record base register instead. The ready hook zeroes the grown bytes and the vacated pointers before
// the constructor runs; the constructor's loop then initialises all VEHICLES record sets, and its 16 stores that
// zero the stock pointers still write the vacated bytes, which no reader uses.
//
// SWOFTY_CAP_TRACK_SURFACE=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the track surface
// clamp (SWOFTY_CAP_TRACK_SURFACE_CARS_CLAMP) stands down. Every car uses the moved arrays, so a stock field already
// runs every row and there is no test capacity knob.
// SWOFTY_CAP_TRACK_SURFACE_CHECK=1 (diagnostics) keeps a copy of the vacated bytes from the first update and compares
// it at every update: a change is code the plan missed that still writes the stock layout, logged as
// `[cap] track surface check`. With SWOFTY_FIELD_CENSUS set each new owner is published as `tsurf`: watching
// +0x24..+0xf28 there finds any reader the plan missed.

namespace swofty_core::capacity::track_surface {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_TRACK_SURFACE";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_TRACK_SURFACE_CHECK";
constexpr cap::Build STEAM = cap::Build::steam_1_0_145;

constexpr uint32_t STOCK_SIZE = 0xfd8;
constexpr uint32_t STOCK_CARS = 32;
constexpr uint32_t RECORDS = 0x24, RECORD = 0x70, RECORDS_END = RECORDS + STOCK_CARS * RECORD;
constexpr uint32_t POINTERS = 0xe28, POINTERS_END = POINTERS + STOCK_CARS * 8;
constexpr uint32_t PASS = 0x8c;
static_assert(RECORDS_END == 0xe24 && POINTERS_END == 0xf28 && PASS > RECORDS && PASS < RECORDS + RECORD);

constexpr uint32_t GROWN_RECORDS = VEHICLES * RECORD, GROWN_POINTERS = VEHICLES * 8;
constexpr uint32_t round16(uint32_t v) { return (v + 15u) & ~15u; }
constexpr uint32_t placed(uint32_t cursor, uint32_t from) { return cursor + ((from - cursor) & 15u); }
constexpr uint32_t NEW_RECORDS = placed(round16(STOCK_SIZE), RECORDS);
constexpr uint32_t NEW_POINTERS = placed(NEW_RECORDS + GROWN_RECORDS, POINTERS);
constexpr uint32_t GROWN_SIZE = round16(NEW_POINTERS + GROWN_POINTERS);
constexpr uint64_t SHIFT = NEW_RECORDS - RECORDS;
constexpr uint32_t VACATED = POINTERS_END - RECORDS;
static_assert(NEW_RECORDS == 0xfe4 && NEW_POINTERS == 0x2be8 && GROWN_SIZE == 0x2df0);

constexpr Move MOVES[] = {{RECORDS, RECORDS_END, GROWN_RECORDS}, {POINTERS, POINTERS_END, GROWN_POINTERS}};

constexpr cap::FnAt CTOR_FIRST[] = {{cap::Build::steam_1_0_145, 0x7ecf6b, "48 8d 47 24"}};
constexpr cap::FnAt CTOR_END[] = {{cap::Build::steam_1_0_145, 0x7ecf72, "48 81 c1 24 0e 00 00"}};
constexpr cap::FnAt SETUP_POINTER[] = {{cap::Build::steam_1_0_145, 0x37ce8b4, "4a 89 84 f6 28 0e 00 00"}};
constexpr cap::FnAt UPDATE_POINTER[] = {{cap::Build::steam_1_0_145, 0x37cf7a5, "48 8b 8c ce 28 0e 00 00"}};
constexpr cap::FnAt UPDATE_RECORD[] = {{cap::Build::steam_1_0_145, 0x37cf961, "48 83 c5 24"}};
constexpr cap::FnAt PASS_READ[] = {{cap::Build::steam_1_0_145, 0x37cfb6e, "4c 8d 86 8c 00 00 00"}};
constexpr cap::FnAt PASS_WRITE[] = {{cap::Build::steam_1_0_145, 0x37cfca2, "48 81 c6 8c 00 00 00"}};
static_assert(cap::fn_table_ok(CTOR_FIRST) && cap::fn_table_ok(CTOR_END) && cap::fn_table_ok(SETUP_POINTER) &&
              cap::fn_table_ok(UPDATE_POINTER) && cap::fn_table_ok(UPDATE_RECORD) && cap::fn_table_ok(PASS_READ) &&
              cap::fn_table_ok(PASS_WRITE));

constexpr Accessor ACCESSORS[] = {
    {"site_Game_TrackInformationGameSystem_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "Game_GameConfig_AddAllSystems+0x7b0b", .field = Field::disp8, .old_value = RECORDS, .fn = {"<image>", CTOR_FIRST}},
    {.site = "Game_GameConfig_AddAllSystems+0x7b12",
     .field = Field::imm,
     .old_value = RECORDS_END,
     .value = NEW_RECORDS + GROWN_RECORDS,
     .fn = {"<image>", CTOR_END}},
    {.site = "Game_TrackInformationGameSystem_VSlot11+0x1824",
     .field = Field::disp,
     .old_value = POINTERS,
     .fn = {"<image>", SETUP_POINTER}},
    {.site = "Game_TrackSurface_UpdateWheelRecords+0x855",
     .field = Field::disp,
     .old_value = POINTERS,
     .fn = {"<image>", UPDATE_POINTER}},
    {.site = "Game_TrackSurface_UpdateWheelRecords+0xa11",
     .field = Field::imm_wide,
     .old_value = RECORDS,
     .value = NEW_RECORDS,
     .fn = {"<image>", UPDATE_RECORD}},
    {.site = "Game_TrackSurface_UpdateWheelRecords+0xc1e", .field = Field::disp, .old_value = PASS, .fn = {"<image>", PASS_READ}},
    {.site = "Game_TrackSurface_UpdateWheelRecords+0xd52",
     .field = Field::imm,
     .old_value = PASS,
     .value = NEW_RECORDS + (PASS - RECORDS),
     .fn = {"<image>", PASS_WRITE}},
};

constexpr runtime::Sig SAMPLE_BASE{"track surface sample record base",
                                   "4C 8D 04 D2 4F 8D 04 40 49 01 D0 48 6B C0 70 48 01 C8 4E 8D 3C 00 49 83 C7 24",
                                   0x2f4a40b,
                                   runtime::Sig::addr,
                                   0,
                                   0x12,
                                   0,
                                   ".tls$"};
constexpr size_t SAMPLE_BASE_LENGTH = 8;
constexpr runtime::Sig UPDATE_ENTRY{"track surface wheel record update",
                                    "48 8B 81 48 0F 00 00 80 B8 7F 0A 3F 00 00 0F 84 7F 0D 00 00 48 89 CE 48 8B B9 88 0F 00 00",
                                    0x37cefc5,
                                    runtime::Sig::addr,
                                    0,
                                    0x14,
                                    0,
                                    ".tls$"};
constexpr size_t UPDATE_ENTRY_LENGTH = 10;

bool checking = false;
bool census = false;
constinit uint8_t snapshot[VACATED] = {};
uint64_t watched = 0;
uint64_t compared = 0, changed = 0;

void on_sample(safetyhook::Context &c) { c.rax += SHIFT; }

void on_update(safetyhook::Context &c)
{
    const uint64_t owner = c.rcx;
    const auto *vacated = reinterpret_cast<const uint8_t *>(owner + RECORDS);
    if (owner != watched) {
        std::memcpy(snapshot, vacated, VACATED);
        watched = owner;
        swofty::log("[cap] track surface check: watching the 0x%x vacated bytes of the owner at 0x%llx", VACATED,
                    (unsigned long long)owner);
        return;
    }
    const uint64_t n = ++compared;
    if (std::memcmp(snapshot, vacated, VACATED) != 0) {
        uint32_t at = 0;
        while (at < VACATED && snapshot[at] == vacated[at])
            at++;
        if (++changed <= 4)
            swofty::log("[cap] track surface check: +0x%x changed (0x%02x to 0x%02x): code the plan missed writes the stock "
                        "layout",
                        RECORDS + at, snapshot[at], vacated[at]);
        std::memcpy(snapshot, vacated, VACATED);
    }
    if (n == 1 || n == 1000 || n == 100000 || n == 10000000)
        swofty::log("[cap] track surface check: %llu updates compared the vacated bytes, %llu found them changed",
                    (unsigned long long)n, (unsigned long long)changed);
}

bool requested(const char *name) { return runtime::env_switch::on(name); }

bool prepare()
{
    if (!requested(ENV))
        return false;
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] track surface: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    const Layout l = layout(plan);
    if (!l.ok || l.offset[0] != NEW_RECORDS || l.offset[1] != NEW_POINTERS || l.size != GROWN_SIZE) {
        swofty::log("[cap] track surface: the layout puts the arrays at +0x%x and +0x%x in 0x%x bytes, the rows expect "
                    "+0x%x and +0x%x in 0x%x, so the plan is refused",
                    l.offset[0], l.offset[1], l.size, NEW_RECORDS, NEW_POINTERS, GROWN_SIZE);
        return false;
    }
    checking = requested(CHECK_ENV);
    census = runtime::field_census::requested();
    return true;
}

void owner_ready(void *owner, uint32_t)
{
    if (census)
        runtime::field_census::publish("tsurf", owner);
}

constexpr cache_plan::Reset HOOKS[] = {{&SAMPLE_BASE, SAMPLE_BASE_LENGTH, on_sample},
                                       {&UPDATE_ENTRY, UPDATE_ENTRY_LENGTH, on_update}};

bool finish(uint64_t, uint64_t)
{
    if (!cache_plan::finish(plan, "track surface", std::span<const cache_plan::Reset>(HOOKS, checking ? 2 : 1), {})) {
        swofty::log("[cap] track surface: the sample hook%s did not install", checking ? " or the check hook" : "");
        return false;
    }
    swofty::log("[cap] track surface: %u cars of wheel records at +0x%x and surface pointers at +0x%x (stock %u at +0x%x and "
                "+0x%x); %zu rows and the sample's record base%s",
                VEHICLES, NEW_RECORDS, NEW_POINTERS, STOCK_CARS, RECORDS, POINTERS, std::size(ACCESSORS),
                checking ? "; check on" : "");
    return true;
}

}

const Plan plan{
    .name = "track surface",
    .owner = Owner::heap("site_Game_TrackInformationGameSystem_AllocSize", STOCK_SIZE),
    .moves = MOVES,
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Game_TrackInformationGameSystem_Allocated",
    .prepare = prepare,
    .ready_zero = {POINTERS, POINTERS_END},
    .owner_ready = owner_ready,
};

}
