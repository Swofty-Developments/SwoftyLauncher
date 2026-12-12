#include "core/capacity/plans_ai_divebomb.hpp"

#include "core/capacity/relocate.hpp"
#include "core/capacity/wide_plan.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <utility>

// The HumanAttemptingDivebomb behaviour test's masks (lanes/COMMON.md "Shared mechanisms", Field::wide and
// Field::wide_slot). Each AI car's behaviour table (VehicleController +0x30) holds at +0xc8 its HumanAttemptingDivebomb
// test (0x80 bytes, vtable 0x145638e90 on Steam 1.0.145, made inline in Ai_Build_BehaviourSystem), which keeps two masks
// with one bit per vehicle id, each a dword followed by a dword its constructor sets to 32:
//   +0x50 the cars seen attempting a divebomb: Evaluate (vtable slot 4) clears a car's bit once it is no longer
//         alongside or its flags say so, and zeroes the mask when the test does not run; Ai_Lateral_AddNearbyCarProfiles
//         skips a car whose bit is set (`bt`).
//   +0x58 the cars Evaluate considered on its last update: its tail stores the update's mask with the 32 after it as
//         one qword (`movabs rdx, 0x2000000000; or rdx, rcx`), and its next update tests each car against it.
// Evaluate takes each car's bit from the Alongside test's +0x50 and +0x58 masks (plans_ai_neighbours.cpp) and its kept
// mask +0x90, and keeps two copies in frame locals: [rsp+0x14] the cars of this update, [rsp+0x44] the last update's
// mask. Every operation is 32-bit, so ids 32 to 63 alias onto ids 0 to 31. The reset (vtable slot 5, a leaf at
// 0x14064b870) zeroes both dwords; the save and load methods (slots 6 and 7) already move each mask as a qword.
//
// The plan widens each of those instructions to 64 bits (plans_ai_divebomb_sites.inc), so the dword after each mask is
// its upper half: in place where the instruction has a REX prefix, else from a hooked run. The two locals have no upper
// half to take ([rsp+0x18] and [rsp+0x48] are qwords of their own), so each moves while it widens (Field::wide_slot) to
// 8 bytes Evaluate never touches: [rsp+0x14] to [rsp+0x0] and [rsp+0x44] to [rsp+0xa0]. Evaluate makes no call, never
// takes rsp's value and writes rsp only in its prologue and epilogue, so no callee or pointer reaches those bytes, and
// no instruction reads or writes rsp+0x0 to 0x7 or rsp+0xa0 to 0xa7 on any path (build/scan/framecheck.py). The
// `mov ecx, ecx` before the tail runs as `mov rcx, rcx`, and the tail's pair constant loads its mask alone, so the
// stored qword is the 64-bit mask with nothing at bit 37 (no other code reads +0x54 or +0x5c). A mid hook on the
// reset's first store zeroes the upper halves, and one after the constructor's 16-byte store of the two pairs
// (0x1405f44aa) zeroes those of a new test, which would otherwise start with bit 37 set in both masks.
//
// The plan applies after the neighbours plan: Evaluate's loads of the Alongside masks then read their upper halves.
// SWOFTY_CAP_AI_DIVEBOMB=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.

namespace swofty_core::capacity::ai_divebomb {

namespace {

constexpr const char *ENV = "SWOFTY_CAP_AI_DIVEBOMB";
constexpr uint32_t TEST_SIZE = 0x80;
constexpr uint32_t UPPER_HALVES[] = {0x54, 0x5c};

#include "core/capacity/plans_ai_divebomb_sites.inc"

static_assert(wide_plan::rows_ok(AI_DIVEBOMB_SITES));

constexpr runtime::Sig CTOR_STORE{"HumanAttemptingDivebomb test constructor pairs",
                                  "C5 F8 11 43 50 48 C7 43 60 00 00 00 00 C7 43 68 03 00 00 00",
                                  0x5f44aa,
                                  runtime::Sig::addr,
                                  0,
                                  0x5,
                                  0,
                                  ".tls$"};
constexpr size_t CTOR_STORE_LENGTH = 8;

constexpr runtime::Sig RESET{"HumanAttemptingDivebomb test reset",
                             "C7 41 50 00 00 00 00 C7 41 58 00 00 00 00 C3 CC 48 8B 42 08 4C 8B 41 50",
                             0x64b870,
                             runtime::Sig::addr,
                             0,
                             0,
                             0,
                             ".tls$"};
constexpr size_t RESET_LENGTH = 7;

std::atomic<bool> made_seen{false}, reset_seen{false};

void on_ctor_store(safetyhook::Context &c)
{
    wide_plan::zero_upper(plan, c.rbx, UPPER_HALVES, made_seen, "new HumanAttemptingDivebomb test");
}

void on_reset(safetyhook::Context &c) { wide_plan::zero_upper(plan, c.rcx, UPPER_HALVES, reset_seen, "reset"); }

bool prepare() { return wide_plan::steam_only(plan); }

bool finish(uint64_t, uint64_t)
{
    auto ctor = wide_plan::mid(plan, CTOR_STORE, CTOR_STORE_LENGTH, on_ctor_store);
    if (!ctor)
        return false;
    auto reset = wide_plan::mid(plan, RESET, RESET_LENGTH, on_reset);
    if (!reset)
        return false;
    safetyhook::MidHook hooks[] = {std::move(*reset), std::move(*ctor)};
    if (!wide_plan::keep(hooks))
        return false;
    swofty::log("[cap] ai divebomb: the attempting and considered masks take ids 0 to 63, Evaluate's two frame locals "
                "moved to 64-bit slots; a new or reset HumanAttemptingDivebomb test's upper halves start at 0");
    return true;
}

}

const Plan plan{
    .name = "ai divebomb",
    .env = ENV,
    .owner = Owner::heap("Ai_Build_BehaviourSystem+0x324c", TEST_SIZE),
    .moves = {},
    .accessors = AI_DIVEBOMB_SITES,
    .finish = finish,
    .after = "ai neighbours",
    .prepare = prepare,
};

}
