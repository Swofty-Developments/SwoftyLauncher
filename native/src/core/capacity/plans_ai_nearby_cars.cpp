#include "core/capacity/plans_ai_nearby_cars.hpp"

#include "core/capacity/relocate.hpp"
#include "core/capacity/wide_plan.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <utility>

// The Lateral NearbyCars contributor's masks (lanes/COMMON.md "Shared mechanisms", Field::wide). Each AI car's behaviour
// system keeps in its lateral contributor list (+0x1d0) a NearbyCars contributor (0x18 bytes, vtable 0x14563a810 on Steam
// 1.0.145, made inline in Ai_Build_BehaviourSystem), which keeps two masks with one bit per vehicle id, each a dword
// followed by a dword its constructor sets to 32:
//   +0x10 the cars of this update: its update (vtable slot 2, Ai_Lateral_Contrib_NearbyCars) zeroes it and runs
//         Ai_Lateral_AddNearbyCarProfiles over two lists of cars, which sets the bit of each car it considers;
//   +0x8  the cars of the last update: the update ends by copying +0x10 over it as a qword, and
//         Ai_Lateral_AddNearbyCarProfiles tests a car that is no longer alongside against it.
// Every operation on them is 32-bit, so ids 32 to 63 alias onto ids 0 to 31. The reset (vtable slot 3, a leaf at
// 0x140665040) zeroes both dwords; the save and load methods (slots 4 and 5) and the update's copy already move each
// mask as a qword. Nothing else reads the contributor: the build stores it only in the list, the list's readers call its
// vtable, and Ai_Lateral_AddNearbyCarProfiles is called only by slot 2.
//
// The plan widens each of those instructions to 64 bits (plans_ai_nearby_cars_sites.inc), so the dword after each mask
// is its upper half: the `shl` and `or` that set a car's bit run as one hooked run, the test of +0x8 as another (its
// `je` re-encoded), and slot 2's zeroing of +0x10 clears the qword. A mid hook on the reset's first store zeroes the
// upper halves, and one at the constructor's join after its 16-byte store of the two pairs (0x1405f1780, r15 is the new
// contributor or 0) zeroes those of a new contributor, which would otherwise start with bit 37 set in both masks.
//
// The plan applies after the neighbours plan: the test of +0x8 takes the car's bit from its widened `shl edx, cl`
// (Ai_Lateral_AddNearbyCarProfiles+0x11d). SWOFTY_CAP_AI_NEARBY_CARS=1 turns it on (off by default while it is a
// prototype), on Steam 1.0.145 only.

namespace swofty_core::capacity::ai_nearby_cars {

namespace {

constexpr const char *ENV = "SWOFTY_CAP_AI_NEARBY_CARS";
constexpr uint32_t CONTRIBUTOR_SIZE = 0x18;
constexpr uint32_t UPPER_HALVES[] = {0xc, 0x14};

#include "core/capacity/plans_ai_nearby_cars_sites.inc"

static_assert(wide_plan::rows_ok(AI_NEARBY_CARS_SITES));

constexpr runtime::Sig CTOR_JOIN{"NearbyCars contributor constructor join",
                                 "C5 FB 12 05 16 FA 03 05 C4 C1 78 11 47 08 48 8B 8B D8 01 00 00",
                                 0x5f1780,
                                 runtime::Sig::addr,
                                 0,
                                 0xe,
                                 0,
                                 ".tls$"};
constexpr size_t CTOR_JOIN_LENGTH = 7;

constexpr runtime::Sig RESET{"NearbyCars contributor reset",
                             "C7 41 08 00 00 00 00 C7 41 10 00 00 00 00 C3",
                             0x665040,
                             runtime::Sig::addr,
                             0,
                             0,
                             0,
                             ".tls$"};
constexpr size_t RESET_LENGTH = 7;

std::atomic<bool> made_seen{false}, reset_seen{false};

void on_ctor_join(safetyhook::Context &c)
{
    wide_plan::zero_upper(plan, c.r15, UPPER_HALVES, made_seen, "new NearbyCars contributor");
}

void on_reset(safetyhook::Context &c) { wide_plan::zero_upper(plan, c.rcx, UPPER_HALVES, reset_seen, "reset"); }

bool prepare() { return wide_plan::steam_only(plan); }

bool finish(uint64_t, uint64_t)
{
    auto ctor = wide_plan::mid(plan, CTOR_JOIN, CTOR_JOIN_LENGTH, on_ctor_join);
    if (!ctor)
        return false;
    auto reset = wide_plan::mid(plan, RESET, RESET_LENGTH, on_reset);
    if (!reset)
        return false;
    safetyhook::MidHook hooks[] = {std::move(*reset), std::move(*ctor)};
    if (!wide_plan::keep(hooks))
        return false;
    swofty::log("[cap] ai nearby cars: the NearbyCars contributor's masks of this and the last update take ids 0 to 63; "
                "a new or reset contributor's upper halves start at 0");
    return true;
}

}

const Plan plan{
    .name = "ai nearby cars",
    .env = ENV,
    .owner = Owner::heap("Ai_Build_BehaviourSystem+0x55f", CONTRIBUTOR_SIZE),
    .moves = {},
    .accessors = AI_NEARBY_CARS_SITES,
    .finish = finish,
    .after = "ai neighbours",
    .prepare = prepare,
};

}
