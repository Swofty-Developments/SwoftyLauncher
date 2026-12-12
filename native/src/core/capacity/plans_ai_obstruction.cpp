#include "core/capacity/plans_ai_obstruction.hpp"

#include "core/capacity/relocate.hpp"
#include "core/capacity/wide_plan.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <utility>

// The CollidedObstruction behaviour test's masks (lanes/COMMON.md "Shared mechanisms", Field::wide). Each AI car's
// behaviour table (VehicleController +0x30) holds at +0x38 its CollidedObstruction test (0x68 bytes, vtable 0x145638c20
// on Steam 1.0.145, made inline in Ai_Build_BehaviourSystem), which keeps two masks with one bit per vehicle id, each a
// dword followed by a dword its constructor sets to 32 and nothing reads:
//   +0x50, +0x58 the cars it collided with or is obstructed by: Evaluate sets a bit with `or` for each car in its
//                contact list on either count; the reset (vtable slot 5, a leaf at 0x140647cf0) zeroes them. Recovery's
//                weight, the slow state flag and the canned events compare them with zero.
// Every operation is 32-bit, so ids 32 to 63 alias onto ids 0 to 31. The save and load methods (vtable slots 6 and 7)
// already move each mask as a qword.
//
// The plan widens each of those instructions to 64 bits (plans_ai_obstruction_sites.inc), so the dword after each mask
// is its upper half: in place where the instruction has a REX prefix, else from a hooked run, whose stub re-encodes the
// `je` after Recovery's compare. The reset's dword stores are in a leaf with no unwind entry, so a mid hook on its
// first store zeroes the upper halves instead, and one on the constructor's join after the allocation (0x1405f38ad)
// zeroes those of a new test, which would otherwise start with bit 37 set.
//
// SWOFTY_CAP_AI_OBSTRUCTION=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.

namespace swofty_core::capacity::ai_obstruction {

namespace {

constexpr const char *ENV = "SWOFTY_CAP_AI_OBSTRUCTION";
constexpr uint32_t TEST_SIZE = 0x68;
constexpr uint32_t UPPER_HALVES[] = {0x54, 0x5c};

#include "core/capacity/plans_ai_obstruction_sites.inc"

static_assert(wide_plan::rows_ok(AI_OBSTRUCTION_SITES));

constexpr runtime::Sig CTOR_JOIN{"CollidedObstruction test constructor join",
                                 "66 C7 40 60 00 00 49 8B 4D 30 48 89 41 38",
                                 0x5f38ad,
                                 runtime::Sig::addr,
                                 0,
                                 0x6,
                                 0,
                                 ".tls$"};
constexpr size_t CTOR_JOIN_LENGTH = 8;

constexpr runtime::Sig RESET{"CollidedObstruction test reset",
                             "C7 41 50 00 00 00 00 C7 41 58 00 00 00 00 66 C7 41 60 00 00 C3",
                             0x647cf0,
                             runtime::Sig::addr,
                             0,
                             0,
                             0,
                             ".tls$"};
constexpr size_t RESET_LENGTH = 7;

std::atomic<bool> made_seen{false}, reset_seen{false};

void on_ctor_join(safetyhook::Context &c)
{
    wide_plan::zero_upper(plan, c.rax, UPPER_HALVES, made_seen, "new CollidedObstruction test");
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
    swofty::log("[cap] ai obstruction: the collided and obstructed masks take ids 0 to 63; a new or reset "
                "CollidedObstruction test's upper halves start at 0");
    return true;
}

}

const Plan plan{
    .name = "ai obstruction",
    .env = ENV,
    .owner = Owner::heap("Ai_Build_BehaviourSystem+0x264e", TEST_SIZE),
    .moves = {},
    .accessors = AI_OBSTRUCTION_SITES,
    .finish = finish,
    .prepare = prepare,
};

}
