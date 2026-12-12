#include "core/capacity/plans_ai_safe_to_pull.hpp"

#include "core/capacity/relocate.hpp"
#include "core/capacity/wide_plan.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <utility>

// The SafeToPullAcross behaviour test's masks (lanes/COMMON.md "Shared mechanisms", Field::wide). Each AI car's behaviour
// table (VehicleController +0x30) holds at +0xa8 its SafeToPullAcross test (0x60 bytes, vtable 0x145639410 on Steam
// 1.0.145, made inline in Ai_Build_BehaviourSystem), which keeps two masks with one bit per vehicle id, each a dword
// followed by a dword its constructor sets to 32. Evaluate (vtable slot 4, a leaf) builds both from all ones and clears
// a car's bit when the car's distance in a list is below the threshold it compares: +0x58 from its own car's first list
// of cars, +0x50 from the second lists of the cars in its own car's second list. It stores each with the 32 after it as
// one qword (`movabs r8, 0x2000000000; or rax, r8`). Ai_Lateral_AddNearbyCarProfiles tests a car that is no longer
// alongside against both (through the pointer it keeps at [rsp+0xa0]). Every operation is 32-bit, so ids 32 to 63
// alias onto ids 0 to 31. The reset (vtable slot 5, a leaf at 0x140655550) sets both dwords to all ones; the save and
// load methods (slots 6 and 7) already move each mask as a qword. Nothing else reads the masks (build/scan/chainread.py
// and spillread.py over the AI code for reads through +0xa8, and every vtable slot).
//
// The plan widens each of those instructions to 64 bits (plans_ai_safe_to_pull_sites.inc), so the dword after each mask
// is its upper half: the `mov` of all ones that starts each mask loads 64 ones, the two `btr` take ids up to 63, the
// `mov eax, r9d` and `mov eax, edx` before the stores move 64 bits, and the pair constant loads its mask alone, so each
// stored qword is the 64-bit mask with no 32 in it. After Evaluate the upper halves hold all ones where they held 32,
// which only save and load see. A mid hook on the reset's first store sets the upper halves to all ones, as its stores do
// the lower ones, and one at the constructor's join after its 16-byte store of the two pairs (0x1405f413b, rax is the new
// test or 0) zeroes those of a new test, which would otherwise start with bit 37 set in both masks.
//
// The plan applies after the neighbours plan: Ai_Lateral_AddNearbyCarProfiles' two tests take the car's bit from its
// widened `shl edx, cl` (+0x11d). SWOFTY_CAP_AI_SAFE_TO_PULL=1 turns it on (off by default while it is a prototype), on
// Steam 1.0.145 only.

namespace swofty_core::capacity::ai_safe_to_pull {

namespace {

constexpr const char *ENV = "SWOFTY_CAP_AI_SAFE_TO_PULL";
constexpr uint32_t TEST_SIZE = 0x60;
constexpr uint32_t UPPER_HALVES[] = {0x54, 0x5c};
constexpr uint32_t ALL_ONES = 0xffffffff;

#include "core/capacity/plans_ai_safe_to_pull_sites.inc"

static_assert(wide_plan::rows_ok(AI_SAFE_TO_PULL_SITES));

constexpr runtime::Sig CTOR_JOIN{"SafeToPullAcross test constructor join",
                                 "C5 FB 12 05 5A D0 03 05 C5 F8 11 40 50 49 8B 4D 30 48 89 81 A8 00 00 00",
                                 0x5f413b,
                                 runtime::Sig::addr,
                                 0,
                                 0xd,
                                 0,
                                 ".tls$"};
constexpr size_t CTOR_JOIN_LENGTH = 11;

constexpr runtime::Sig RESET{"SafeToPullAcross test reset",
                             "C7 41 58 FF FF FF FF C7 41 50 FF FF FF FF C3",
                             0x655550,
                             runtime::Sig::addr,
                             0,
                             0,
                             0,
                             ".tls$"};
constexpr size_t RESET_LENGTH = 7;

std::atomic<bool> made_seen{false}, reset_seen{false};

void on_ctor_join(safetyhook::Context &c)
{
    wide_plan::zero_upper(plan, c.rax, UPPER_HALVES, made_seen, "new SafeToPullAcross test");
}

void on_reset(safetyhook::Context &c) { wide_plan::fill_upper(plan, c.rcx, UPPER_HALVES, ALL_ONES, reset_seen, "reset"); }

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
    swofty::log("[cap] ai safe to pull: the SafeToPullAcross masks take ids 0 to 63; a new test's upper halves start at 0 "
                "and a reset one's at all ones");
    return true;
}

}

const Plan plan{
    .name = "ai safe to pull",
    .env = ENV,
    .owner = Owner::heap("Ai_Build_BehaviourSystem+0x2ee2", TEST_SIZE),
    .moves = {},
    .accessors = AI_SAFE_TO_PULL_SITES,
    .finish = finish,
    .after = "ai neighbours",
    .prepare = prepare,
};

}
