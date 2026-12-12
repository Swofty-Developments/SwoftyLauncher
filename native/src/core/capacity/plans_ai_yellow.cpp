#include "core/capacity/plans_ai_yellow.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <utility>

// The VehicleController's yellow mask (lanes/COMMON.md "Shared mechanisms", Field::wide). Each AI car's VehicleController
// (0x180 bytes from Ai_Create_VehicleController on Steam 1.0.145, held by the AiSystem's controller list +0x70 and by
// the car records' +0x30) keeps at +0x168 a mask with one bit per vehicle id: the cars a yellow flag puts this one
// under. Its constructor stores {0, 32} at +0x168 and at +0x160 (the same bitset shape, never set), and only the replay
// stream reads the dword after it, as part of a qword copy of the pair. Sess_Flags_UpdateYellowReasons stores the mask
// from its per-car stack masks (+0xf10) and ORs in the cars of its yellow matrix (+0x1983); the dev tool reset, the
// benchmark mode and disqualification clear it. The AI (Ai_Unk_1405ef470, Ai_Unk_1406427e0, the swerve test, speed
// limit reason 0x0f), race control (Sess_RC_*) and the rules (misconduct, pace car lap order, safety car tether and
// unlap gate) read it with `bt` or `test`. Every operation is 32-bit, so ids 32 to 63 alias onto ids 0 to 31.
//
// The plan widens each of them to 64 bits (plans_ai_yellow_sites.inc), so the dword after the mask is its upper half: in
// place where the instruction has a REX prefix, else from a hooked run. Two `bt`s take a zero-extended id from a movzx
// listed with them, so their runs reach them past the load's span; a third has no room for a hook before its `jb` and is
// reached from the 64-bit add before it, which its run copies as it is. A mid hook on the constructor's store after the
// pair (0x1406049c9) zeroes +0x16c, since the upper half would otherwise start with bit 37 set.
//
// The stack masks UpdateYellowReasons stores from (int[27] at rsp+0xe4) and its 27x27 yellow matrix stay 32-bit and
// 27 cars wide: lane sim's yellow extension makes them 64-bit, and the load before the store (+0xf08) then reads its
// 64-bit mask. Until then the widened store clears the upper half every update and the OR alone sets bits 32 to 63.
// Sess_Flags_ApplyVehicleYellow copies the mask into its own stack int[27] (+0xb0, +0x113), which lane sim's extension
// also covers, so it stays out of this list.
//
// SWOFTY_CAP_AI_YELLOW=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.

namespace swofty_core::capacity::ai_yellow {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_AI_YELLOW";
constexpr cap::Build STEAM = cap::Build::steam_1_0_145;
constexpr uint32_t CONTROLLER_SIZE = 0x180;
constexpr uint32_t UPPER_HALF = 0x16c;

#include "core/capacity/plans_ai_yellow_sites.inc"

template <size_t N> constexpr bool wide_rows_ok(const Accessor (&rows)[N])
{
    for (const Accessor &a : rows)
        if (a.field != Field::wide || a.old_value != 32 || a.value != DERIVE || !is_image(a.fn) || !fn_table_ok(a.fn.at))
            return false;
    return true;
}
static_assert(wide_rows_ok(AI_YELLOW_SITES));

constexpr runtime::Sig PAIR_STORE{"VehicleController bitset pair store",
                                  "C5 F8 29 87 60 01 00 00 48 C7 87 70 01 00 00 02 00 00 00",
                                  0x6049c9,
                                  runtime::Sig::addr,
                                  0,
                                  0x8,
                                  0,
                                  ".tls$"};
constexpr size_t PAIR_STORE_LENGTH = 11;

std::atomic<bool> zeroed_seen{false};

void on_pair(safetyhook::Context &c)
{
    std::memset(reinterpret_cast<uint8_t *>(c.rdi) + UPPER_HALF, 0, sizeof(uint32_t));
    if (!zeroed_seen.exchange(true))
        swofty::log("[cap] ai yellow: VehicleController 0x%llx made: upper half +0x16c zeroed (logged once)",
                    (unsigned long long)c.rdi);
}

bool requested()
{
    char value[2] = {};
    return GetEnvironmentVariableA(ENV, value, sizeof value) == 1 && value[0] == '1';
}

bool prepare()
{
    if (!requested())
        return false;
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] ai yellow: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    return true;
}

bool finish(uint64_t, uint64_t)
{
    const uint64_t base = swofty::api->module_base();
    const uintptr_t at = runtime::find(PAIR_STORE, "ai yellow", "cap");
    if (!at || at != base + PAIR_STORE.rva)
        return false;
    auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), on_pair, safetyhook::MidHook::StartDisabled);
    if (!hook || hook->original_bytes().size() != PAIR_STORE_LENGTH ||
        !cap::claim_hook(plan, PAIR_STORE.what, at, PAIR_STORE_LENGTH)) {
        swofty::log("[cap] ai yellow: the hook at %s (0x%llx) did not install over %zu bytes", PAIR_STORE.what,
                    (unsigned long long)at, PAIR_STORE_LENGTH);
        return false;
    }
    if (!hook->enable())
        return false;
    static auto *installed = new safetyhook::MidHook(std::move(*hook));
    (void)installed;
    swofty::log("[cap] ai yellow: the yellow mask takes ids 0 to 63; a new VehicleController's upper half starts at 0");
    return true;
}

}

const Plan plan{
    .name = "ai yellow",
    .env = ENV,
    .owner = Owner::heap("Ai_Create_VehicleController+0x569", CONTROLLER_SIZE),
    .moves = {},
    .accessors = AI_YELLOW_SITES,
    .finish = finish,
    .prepare = prepare,
};

}
