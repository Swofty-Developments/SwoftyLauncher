#include "core/capacity/plans_car_physics_slots.hpp"

#include "core/capacity/relocate.hpp"
#include "core/guards/cars/tow_pass.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"

#include <swofty/mixin.hpp>

#include <cstring>
#include <iterator>

// RacingVehicles (vtable 0x145bf9eb0, singleton g_Live_RacingVehicles at Steam 0x146ce92b8): its factory (Steam
// 0x14772d780, a .data1 body, the constructor's one caller) allocates 0x3fb0 bytes, align 0x10
// (site_Car_RacingVehicles_AllocSize), and calls the constructor (Steam 0x14463ca30). The object keeps one 0x1f0-byte
// physics slot per car id from +0x170, room for 32, then a 0x40-byte tail: +0x3f70 the token pool Initialise makes (a
// locked vector of {pointer, car id} the tyre, damage, failure and photo mode code take and give back tokens from),
// +0x3f78 a 0x50-byte object (the tyre deformation bodies), +0x3f90 the counter the per-vehicle update jobs share, and
// +0x3fa0/+0x3fa8 the car reset delegate Game_VehicleSystem_Init stores and Car_Chassis_Build copies into each car.
// Car_Physics_PostVehicleUpdate runs Car_Physics_UpdateCarFrame for every car up to the vehicle count, and the frame
// update calls through car id i's slot at +0x170 + i * 0x1f0, so with 33 vehicles (32 cars and the safety car) it
// calls through bytes past the slots (run 20261212-221629-f1, at the end of StateLoadSession).
//
// The plan grows the owner in place: the slots keep their offsets and run on to 64 (+0x170 to +0x7d70), so every slot
// read by index (the frame update's imul at 0x144645718 and 0x14901abe0, both bounded by the vehicle count) holds as
// it is, and the tail moves to +0x7d70. The rows (re/db/relocations/car_physics_slots.tsv) are every instruction that
// addresses the tail or ends a walk over the slots: the constructor (its slot loop end, which is also the base of its
// tail zeroing, and the tail fields it zeroes), Initialise and the teardown (their slot loop ends and the tail
// pointers), the job scheduler's counter, Car_Chassis_Build's copy of the delegate, Game_VehicleSystem_Init's two
// stores of it, and every reader that reaches the tail through a car's +0xd8 or the bodies' back pointer. With the
// owner grown the constructor builds and Initialise and the teardown walk all 64 slots. The ready hook zeroes the grown
// bytes and the vacated tail before the constructor runs.
//
// Car_Physics_PreAdvance's own slipstream pass overruns its stack arrays past 26 cars; the slipstream pass guard
// (core/guards/cars/tow_pass.cpp, SWOFTY_TOW_PASS) runs that pass in the core above 26 and skips every one of those
// writes. The plan refuses unless that guard can arm. [RacingVehicles+0xf0] is the ParameterStudioSystem, whose 32
// vehicle slots its own plan grows.
//
// SWOFTY_CAP_CAR_PHYSICS_SLOTS=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the car physics
// slot clamp (SWOFTY_CAP_CAR_PHYSICS_SLOT_CLAMP) stands down.

namespace swofty_core::capacity::car_physics_slots {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;

constexpr const char *ENV = "SWOFTY_CAP_CAR_PHYSICS_SLOTS";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_CAR_PHYSICS_SLOTS"));
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t STOCK_SIZE = 0x3fb0;
constexpr uint32_t SLOTS = 0x170, SLOT = 0x1f0, STOCK_SLOTS = 32;
constexpr uint32_t TAIL = 0x3f70, POOL = 0x3f70, BODIES = 0x3f78, JOBS = 0x3f90, PAIR = 0x3f98, RESET_FN = 0x3fa0,
                   RESET_CTX = 0x3fa8;
constexpr uint32_t GROWN_TAIL = SLOTS + VEHICLES * SLOT;
static_assert(SLOTS + STOCK_SLOTS * SLOT == TAIL && GROWN_TAIL % 0x10 == 0 && GROWN_TAIL == 0x7d70);

constexpr Move MOVES[] = {{TAIL, STOCK_SIZE, STOCK_SIZE - TAIL}};

// The constructor's store of the new object into g_Live_RacingVehicles: mov [rip + disp32], rsi.
constexpr uintptr_t PUBLISH_RVA = 0x463d023;
constexpr uint8_t PUBLISH[] = {0x48, 0x89, 0x35};

constexpr cap::FnAt AT_00[] = {{Build::steam_1_0_145, 0x463cb1d, "48 8d be 70 3f 00 00"}};
constexpr cap::FnAt AT_01[] = {{Build::steam_1_0_145, 0x463d006, "c7 86 90 3f 00 00 00 00 00 00"}};
constexpr cap::FnAt AT_02[] = {{Build::steam_1_0_145, 0x463d010, "c5 f8 11 86 98 3f 00 00"}};
constexpr cap::FnAt AT_03[] = {{Build::steam_1_0_145, 0x463d018, "48 c7 86 a8 3f 00 00 00 00 00 00"}};
constexpr cap::FnAt AT_04[] = {{Build::steam_1_0_145, 0x463e31f, "48 81 ff 70 3f 00 00"}};
constexpr cap::FnAt AT_05[] = {{Build::steam_1_0_145, 0x463e37c, "48 89 be 70 3f 00 00"}};
constexpr cap::FnAt AT_06[] = {{Build::steam_1_0_145, 0x463e3c2, "48 89 86 78 3f 00 00"}};
constexpr cap::FnAt AT_07[] = {{Build::steam_1_0_145, 0x46460a6, "4c 8d b9 90 3f 00 00"}};
constexpr cap::FnAt AT_08[] = {{Build::steam_1_0_145, 0x46464a2, "48 81 ff 70 3f 00 00"}};
constexpr cap::FnAt AT_09[] = {{Build::steam_1_0_145, 0x4646517, "48 8b be 78 3f 00 00"}};
constexpr cap::FnAt AT_10[] = {{Build::steam_1_0_145, 0x464653e, "48 c7 86 78 3f 00 00 00 00 00 00"}};
constexpr cap::FnAt AT_11[] = {{Build::steam_1_0_145, 0x4646564, "48 8b be 70 3f 00 00"}};
constexpr cap::FnAt AT_12[] = {{Build::steam_1_0_145, 0x46465b8, "48 c7 86 70 3f 00 00 00 00 00 00"}};
constexpr cap::FnAt AT_13[] = {{Build::steam_1_0_145, 0x462b6a6, "c5 f8 28 80 a0 3f 00 00"}};
constexpr cap::FnAt AT_14[] = {{Build::steam_1_0_145, 0x2f442a0, "48 89 88 a0 3f 00 00"}};
constexpr cap::FnAt AT_15[] = {{Build::steam_1_0_145, 0x2f442ae, "48 89 88 a8 3f 00 00"}};
constexpr cap::FnAt AT_16[] = {{Build::steam_1_0_145, 0x9b357b, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_17[] = {{Build::steam_1_0_145, 0x9b379a, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_18[] = {{Build::steam_1_0_145, 0x2bdf49d, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_19[] = {{Build::steam_1_0_145, 0x2bdf535, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_20[] = {{Build::steam_1_0_145, 0x2bdf5d0, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_21[] = {{Build::steam_1_0_145, 0x2bdf66b, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_22[] = {{Build::steam_1_0_145, 0x2bdf867, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_23[] = {{Build::steam_1_0_145, 0x2bdf932, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_24[] = {{Build::steam_1_0_145, 0x2bdfa00, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_25[] = {{Build::steam_1_0_145, 0x2bdfac7, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_26[] = {{Build::steam_1_0_145, 0x2e8ae74, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_27[] = {{Build::steam_1_0_145, 0x2e8af64, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_28[] = {{Build::steam_1_0_145, 0x2e8b057, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_29[] = {{Build::steam_1_0_145, 0x2e8b14e, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_30[] = {{Build::steam_1_0_145, 0x2f18402, "48 8b 80 70 3f 00 00"}};
constexpr cap::FnAt AT_31[] = {{Build::steam_1_0_145, 0x324e0ed, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_32[] = {{Build::steam_1_0_145, 0x463663a, "48 8b b0 70 3f 00 00"}};
constexpr cap::FnAt AT_33[] = {{Build::steam_1_0_145, 0x46366fa, "48 8b b0 70 3f 00 00"}};
constexpr cap::FnAt AT_34[] = {{Build::steam_1_0_145, 0x463673c, "48 8b 88 78 3f 00 00"}};
constexpr cap::FnAt AT_35[] = {{Build::steam_1_0_145, 0x463674c, "48 8b b0 70 3f 00 00"}};
constexpr cap::FnAt AT_36[] = {{Build::steam_1_0_145, 0x46594f1, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_37[] = {{Build::steam_1_0_145, 0x46595e4, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_38[] = {{Build::steam_1_0_145, 0x46596f8, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_39[] = {{Build::steam_1_0_145, 0x4659754, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_40[] = {{Build::steam_1_0_145, 0x465984d, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_41[] = {{Build::steam_1_0_145, 0x465e3a0, "48 8b 80 78 3f 00 00"}};
constexpr cap::FnAt AT_42[] = {{Build::steam_1_0_145, 0x465fd06, "4c 8b 82 78 3f 00 00"}};
constexpr cap::FnAt AT_43[] = {{Build::steam_1_0_145, 0x46b82bf, "48 8b 80 70 3f 00 00"}};
constexpr cap::FnAt AT_44[] = {{Build::steam_1_0_145, 0x46b8405, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_45[] = {{Build::steam_1_0_145, 0x46b84f7, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_46[] = {{Build::steam_1_0_145, 0x46b8590, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_47[] = {{Build::steam_1_0_145, 0x46b8651, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_48[] = {{Build::steam_1_0_145, 0x46b873b, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_49[] = {{Build::steam_1_0_145, 0x4710afe, "48 8b 89 70 3f 00 00"}};
constexpr cap::FnAt AT_50[] = {{Build::steam_1_0_145, 0x4763a61, "48 8b 80 78 3f 00 00"}};
static_assert(cap::fn_table_ok(AT_00) && cap::fn_table_ok(AT_01) && cap::fn_table_ok(AT_02) && cap::fn_table_ok(AT_03) &&
              cap::fn_table_ok(AT_04) && cap::fn_table_ok(AT_05) && cap::fn_table_ok(AT_06) && cap::fn_table_ok(AT_07) &&
              cap::fn_table_ok(AT_08) && cap::fn_table_ok(AT_09) && cap::fn_table_ok(AT_10) && cap::fn_table_ok(AT_11) &&
              cap::fn_table_ok(AT_12) && cap::fn_table_ok(AT_13) && cap::fn_table_ok(AT_14) && cap::fn_table_ok(AT_15) &&
              cap::fn_table_ok(AT_16) && cap::fn_table_ok(AT_17) && cap::fn_table_ok(AT_18) && cap::fn_table_ok(AT_19) &&
              cap::fn_table_ok(AT_20) && cap::fn_table_ok(AT_21) && cap::fn_table_ok(AT_22) && cap::fn_table_ok(AT_23) &&
              cap::fn_table_ok(AT_24) && cap::fn_table_ok(AT_25) && cap::fn_table_ok(AT_26) && cap::fn_table_ok(AT_27) &&
              cap::fn_table_ok(AT_28) && cap::fn_table_ok(AT_29) && cap::fn_table_ok(AT_30) && cap::fn_table_ok(AT_31) &&
              cap::fn_table_ok(AT_32) && cap::fn_table_ok(AT_33) && cap::fn_table_ok(AT_34) && cap::fn_table_ok(AT_35) &&
              cap::fn_table_ok(AT_36) && cap::fn_table_ok(AT_37) && cap::fn_table_ok(AT_38) && cap::fn_table_ok(AT_39) &&
              cap::fn_table_ok(AT_40) && cap::fn_table_ok(AT_41) && cap::fn_table_ok(AT_42) && cap::fn_table_ok(AT_43) &&
              cap::fn_table_ok(AT_44) && cap::fn_table_ok(AT_45) && cap::fn_table_ok(AT_46) && cap::fn_table_ok(AT_47) &&
              cap::fn_table_ok(AT_48) && cap::fn_table_ok(AT_49) && cap::fn_table_ok(AT_50));

constexpr Accessor ACCESSORS[] = {
    {"site_Car_RacingVehicles_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "Ne_VehicleModule_Ctor_14463a1c0+0xed", .field = Field::disp, .old_value = TAIL, .fn = {"<image>", AT_00}},
    {.site = "Ne_VehicleModule_Ctor_14463a1c0+0x5d6", .field = Field::disp, .old_value = JOBS, .fn = {"<image>", AT_01}},
    {.site = "Ne_VehicleModule_Ctor_14463a1c0+0x5e0", .field = Field::disp, .old_value = PAIR, .fn = {"<image>", AT_02}},
    {.site = "Ne_VehicleModule_Ctor_14463a1c0+0x5e8", .field = Field::disp, .old_value = RESET_CTX, .fn = {"<image>", AT_03}},
    {.site = "Game_RacingVehicles_Initialise+0xcef",
     .field = Field::imm,
     .old_value = TAIL,
     .value = GROWN_TAIL,
     .fn = {"<image>", AT_04}},
    {.site = "Game_RacingVehicles_Initialise+0xd4c", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_05}},
    {.site = "Game_RacingVehicles_Initialise+0xd92", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_06}},
    {.site = "Car_Unk_144643800+0x36", .field = Field::disp, .old_value = JOBS, .fn = {"<image>", AT_07}},
    {.site = "Car_Physics_UnregisterHooks+0x262",
     .field = Field::imm,
     .old_value = TAIL,
     .value = GROWN_TAIL,
     .fn = {"<image>", AT_08}},
    {.site = "Car_Physics_UnregisterHooks+0x2d7", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_09}},
    {.site = "Car_Physics_UnregisterHooks+0x2fe", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_10}},
    {.site = "Car_Physics_UnregisterHooks+0x324", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_11}},
    {.site = "Car_Physics_UnregisterHooks+0x378", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_12}},
    {.site = "Car_Chassis_Build+0xca6", .field = Field::disp, .old_value = RESET_FN, .fn = {"<image>", AT_13}},
    {.site = "Game_VehicleSystem_Init+0x700", .field = Field::disp, .old_value = RESET_FN, .fn = {"<image>", AT_14}},
    {.site = "Game_VehicleSystem_Init+0x70e", .field = Field::disp, .old_value = RESET_CTX, .fn = {"<image>", AT_15}},
    {.site = "Game_Failure_Apply+0x39b", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_16}},
    {.site = "Game_Failure_Apply+0x5ba", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_17}},
    {.site = "Game_PhotoMode_ApplyTyreSetToCar+0x10d", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_18}},
    {.site = "Game_PhotoMode_ApplyTyreSetToCar+0x1a5", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_19}},
    {.site = "Game_PhotoMode_ApplyTyreSetToCar+0x240", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_20}},
    {.site = "Game_PhotoMode_ApplyTyreSetToCar+0x2db", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_21}},
    {.site = "Game_PhotoMode_SetTyresOnCar+0xb7", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_22}},
    {.site = "Game_PhotoMode_SetTyresOnCar+0x182", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_23}},
    {.site = "Game_PhotoMode_SetTyresOnCar+0x250", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_24}},
    {.site = "Game_PhotoMode_SetTyresOnCar+0x317", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_25}},
    {.site = "Car_Tyre_SyncPunctureState+0xa4", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_26}},
    {.site = "Car_Tyre_SyncPunctureState+0x194", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_27}},
    {.site = "Car_Tyre_SyncPunctureState+0x287", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_28}},
    {.site = "Car_Tyre_SyncPunctureState+0x37e", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_29}},
    {.site = "Car_TyreDamageMonitor_Update+0x192", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_30}},
    {.site = "Game_NetworkMechanical_VehicleRacingVehicleCar+0x257d",
     .field = Field::disp,
     .old_value = POOL,
     .fn = {"<image>", AT_31}},
    {.site = "Car_Unk_144633d90+0x3a", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_32}},
    {.site = "Car_Unk_144633e50+0x3a", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_33}},
    {.site = "Car_BaseVehicleSystem_VSlot14+0xc", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_34}},
    {.site = "Car_BaseVehicleSystem_VSlot14+0x1c", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_35}},
    {.site = "Car_SuspDamage_ApplyWheelStates+0x201", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_36}},
    {.site = "Car_SuspDamage_ApplyWheelStates+0x2f4", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_37}},
    {.site = "Car_SuspDamage_ApplyWheelStates+0x408", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_38}},
    {.site = "Car_SuspDamage_ApplyWheelStates+0x464", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_39}},
    {.site = "Car_Tyre_SetPunctureState+0x5d", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_40}},
    {.site = "Car_TyreDeformation_Init+0x270", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_41}},
    {.site = "Car_TyreDeformation_CreateTyreBody+0xf6", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_42}},
    {.site = "Car_Tyre_Step+0x32f", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_43}},
    {.site = "Car_Tyre_Step+0x475", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_44}},
    {.site = "Car_Tyre_Step+0x567", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_45}},
    {.site = "Car_Tyre_Step+0x600", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_46}},
    {.site = "Car_Tyre_Step+0x6c1", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_47}},
    {.site = "Car_Tyre_Step+0x7ab", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_48}},
    {.site = "Car_State_Read_Snapshot+0xa0e", .field = Field::disp, .old_value = POOL, .fn = {"<image>", AT_49}},
    {.site = "Car_TyreDeformation_Dtor+0x1e1", .field = Field::disp, .old_value = BODIES, .fn = {"<image>", AT_50}},
};

bool prepare()
{
    char value[runtime::env_switch::VALUE];
    if (!runtime::env_switch::read(ENV, value)) {
        swofty::log("[cap] car physics slots: %s is %s, not 1, so the plan is refused", ENV, value);
        return false;
    }
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] car physics slots: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    if (!runtime::tow_pass::admits()) {
        swofty::log("[cap] car physics slots: the slipstream pass guard cannot arm (SWOFTY_TOW_PASS off or its gate does "
                    "not hold), and without it Car_Physics_PreAdvance overruns its stack arrays past 26 cars, so the plan "
                    "is refused");
        return false;
    }
    const Layout l = layout(plan);
    if (!l.ok || l.offset[0] != GROWN_TAIL || l.size != GROWN_TAIL + (STOCK_SIZE - TAIL)) {
        swofty::log("[cap] car physics slots: the tail is not at 0x%x in a 0x%x-byte owner (%s), so the plan is refused",
                    GROWN_TAIL, GROWN_TAIL + (STOCK_SIZE - TAIL), l.ok ? "the layout moved" : l.error);
        return false;
    }
    return true;
}

bool finish(uint64_t, uint64_t)
{
    const uint64_t at = cap::game_image() + PUBLISH_RVA;
    if (std::memcmp(reinterpret_cast<const void *>(at), PUBLISH, sizeof PUBLISH)) {
        swofty::log("[cap] car physics slots: the constructor's singleton store at 0x%llx differs", (unsigned long long)at);
        return false;
    }
    int32_t disp = 0;
    std::memcpy(&disp, reinterpret_cast<const void *>(at + sizeof PUBLISH), sizeof disp);
    uint64_t live = 0;
    std::memcpy(&live, reinterpret_cast<const void *>(at + sizeof PUBLISH + sizeof disp + disp), sizeof live);
    if (live) {
        swofty::log("[cap] car physics slots: a RacingVehicles object exists already (0x%llx), so the grown size comes too "
                    "late",
                    (unsigned long long)live);
        return false;
    }
    swofty::log("[cap] car physics slots: %u physics slots of 0x%x bytes from +0x%x, the tail at +0x%x in a 0x%x-byte "
                "owner; %zu rows",
                VEHICLES, SLOT, SLOTS, GROWN_TAIL, GROWN_TAIL + (STOCK_SIZE - TAIL), std::size(ACCESSORS));
    return true;
}

}

const Plan plan{
    .name = "car physics slots",
    .env = ENV,
    .owner = Owner::heap("site_Car_RacingVehicles_AllocSize", STOCK_SIZE, GROWN_TAIL),
    .moves = MOVES,
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Car_RacingVehicles_Allocated",
    .prepare = prepare,
    .ready_zero = {TAIL, STOCK_SIZE},
};

bool grown() { return applied(plan); }

}
