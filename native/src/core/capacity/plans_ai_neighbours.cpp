#include "core/capacity/plans_ai_neighbours.hpp"

#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

// The Alongside behaviour test's neighbour masks (lanes/COMMON.md "Shared mechanisms", Field::wide). Each AI car's
// VehicleController holds at +0x50 its Alongside test (0x98 bytes, vtable 0x145636cb0 on Steam 1.0.145, made in
// Ai_Build_BehaviourSystem), which keeps three masks with one bit per vehicle id, each a dword followed by a dword its
// constructor sets to 32 and nothing reads:
//   +0x50, +0x58 the cars alongside on each side: Ai_BehaviourTestAlongside_Evaluate zeroes them and sets a bit for
//                each car Ai_Vehicle_IsAlongsidePair puts there; MarkReachable (the recursive test lane sim ports), the
//                block, can-be-passed, drafting, overtake, passable space and safe-to-pull-across tests, the lateral
//                and speed limit contributors, the canned events and Ai_Update_VehicleDriver read them with `bt`,
//                `test`, `and`, `or` and compares with zero.
//   +0x90        the cars Evaluate keeps across updates (btr, bts through `or`, `and` with a cleared bit), read by
//                Evaluate and Ai_Lateral_AddNearbyCarProfiles.
// Every operation is 32-bit, so ids 32 to 63 alias onto ids 0 to 31: a car past 31 is seen alongside as the car 32
// below it. The save and load methods (vtable slots 6 and 7) already move each mask as a qword.
//
// The plan widens each of those instructions to 64 bits (plans_ai_neighbours_sites.inc), so the dword after each mask
// is its upper half: in place where the instruction has a REX prefix, else from a hooked run, whose stub re-encodes a
// `jcc` or `jmp` its hook covers (a `bt` or `test` right before its branch). Evaluate's `mov eax, [rdi+0x50]` is a
// branch target's neighbour that no hook can cover alone, so the run starts at the `mov r15d, 1` four instructions
// before it. That and the `mov ecx, r14d` after it are listed only to join the run: r15 is 1 either way, and rcx only
// gives the shl its count before the next instruction past the run overwrites it.
// The `shl`s that build a bit for one of these masks also feed other tests' 32-bit masks, which then see no bit for ids
// 32 to 63 instead of the aliased one.
//
// Two protected bodies (.trace) touch the masks and run from ported copies with wide offsets (port_logic.hpp): the
// reset (vtable slot 5, thunk 0x140622990, a leaf) zeroes all three, and the body behind thunk 0x140650920 tests +0x50
// and +0x58 for zero. A mid hook on the constructor's join after the allocation (0x1405f39be) zeroes the upper halves
// of a new test, which would otherwise start with bit 37 set. Ai_BehaviourTestBlock_Evaluate's `cmp dword [rax+0x58],
// 0` (+0xb80) is 4 bytes before a branch target, so no hook covers it: a mid hook on the `setne al` the three mode
// paths share (+0xb84) sets ZF from the 64-bit masks for the path the test's locals select, the same choice the game's
// code makes (mode 3: either side, else +0x50 when the side's bits 0 and 2 are 1 and 0, else +0x58).
//
// SWOFTY_CAP_AI_NEIGHBOURS=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.

namespace swofty_core::capacity::ai_neighbours {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_AI_NEIGHBOURS";
constexpr cap::Build STEAM = cap::Build::steam_1_0_145;
constexpr uint32_t TEST_SIZE = 0x98;
constexpr uint32_t UPPER_HALVES[] = {0x54, 0x5c, 0x94};
constexpr uint32_t SIDE_A = 0x50, SIDE_B = 0x58;
constexpr uint32_t MODE_LOCAL = 0x34, SIDE_LOCAL = 0x30;
constexpr uintptr_t ZF = 0x40;

#include "core/capacity/plans_ai_neighbours_sites.inc"

template <size_t N> constexpr bool wide_rows_ok(const Accessor (&rows)[N])
{
    for (const Accessor &a : rows)
        if (a.field != Field::wide || a.old_value != 32 || a.value != DERIVE || !is_image(a.fn) || !fn_table_ok(a.fn.at))
            return false;
    return true;
}
static_assert(wide_rows_ok(AI_NEIGHBOUR_SITES));

constexpr runtime::Sig CTOR_JOIN{"Alongside test constructor join",
                                 "C7 80 94 00 00 00 20 00 00 00 49 8B 4D 30 48 89 41 50",
                                 0x5f39be,
                                 runtime::Sig::addr,
                                 0,
                                 0xa,
                                 0,
                                 ".tls$"};
constexpr size_t CTOR_JOIN_LENGTH = 8;

constexpr runtime::Sig BLOCK_FLAGS{"Block test side flags",
                                   "83 78 58 00 0F 95 C0 89 44 24 38 49 8B 51 78",
                                   0x625a24,
                                   runtime::Sig::addr,
                                   0,
                                   0x4,
                                   0,
                                   ".tls$"};
constexpr size_t BLOCK_FLAGS_LENGTH = 7;

#include "core/capacity/ports_ai_neighbours.inc"

static_assert(port::ports_ok(PORTS));

std::atomic<bool> zeroed_seen{false};

void on_ctor_join(safetyhook::Context &c)
{
    if (!c.rax)
        return;
    auto *test = reinterpret_cast<uint8_t *>(c.rax);
    for (uint32_t at : UPPER_HALVES)
        std::memset(test + at, 0, sizeof(uint32_t));
    if (!zeroed_seen.exchange(true))
        swofty::log("[cap] ai neighbours: Alongside test 0x%llx made: upper halves +0x54, +0x5c and +0x94 zeroed (logged "
                    "once)",
                    (unsigned long long)c.rax);
}

void on_block_flags(safetyhook::Context &c)
{
    const auto *test = reinterpret_cast<const uint8_t *>(c.rax);
    const auto *locals = reinterpret_cast<const uint8_t *>(c.rsp);
    uint64_t side_a = 0, side_b = 0;
    uint32_t mode = 0, side = 0;
    std::memcpy(&side_a, test + SIDE_A, sizeof side_a);
    std::memcpy(&side_b, test + SIDE_B, sizeof side_b);
    std::memcpy(&mode, locals + MODE_LOCAL, sizeof mode);
    std::memcpy(&side, locals + SIDE_LOCAL, sizeof side);
    const uint64_t seen = mode == 3 ? side_a | side_b : (side & 5) == 1 ? side_a : side_b;
    c.rflags = seen ? c.rflags & ~ZF : c.rflags | ZF;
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
        swofty::log("[cap] ai neighbours: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    return true;
}

std::optional<safetyhook::MidHook> mid(const runtime::Sig &sig, size_t length, safetyhook::MidHookFn fn)
{
    const uint64_t base = swofty::api->module_base();
    const uintptr_t at = runtime::find(sig, "ai neighbours", "cap");
    if (!at || at != base + sig.rva)
        return std::nullopt;
    auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), fn, safetyhook::MidHook::StartDisabled);
    if (!hook || hook->original_bytes().size() != length || !cap::claim_hook(plan, sig.what, at, length)) {
        swofty::log("[cap] ai neighbours: the hook at %s (0x%llx) did not install over %zu bytes", sig.what,
                    (unsigned long long)at, length);
        return std::nullopt;
    }
    return std::move(*hook);
}

bool finish(uint64_t, uint64_t)
{
    auto ctor = mid(CTOR_JOIN, CTOR_JOIN_LENGTH, on_ctor_join);
    if (!ctor)
        return false;
    auto block = mid(BLOCK_FLAGS, BLOCK_FLAGS_LENGTH, on_block_flags);
    if (!block)
        return false;
    const port::PortSet set{port::NO_EXTENSION, PORTS};
    if (!port::apply_ports(plan, std::span<const port::PortSet>(&set, 1)) || !block->enable() || !ctor->enable())
        return false;
    static auto *installed_ctor = new safetyhook::MidHook(std::move(*ctor));
    static auto *installed_block = new safetyhook::MidHook(std::move(*block));
    (void)installed_ctor;
    (void)installed_block;
    swofty::log("[cap] ai neighbours: the side and kept masks take ids 0 to 63; a new Alongside test's upper halves start "
                "at 0");
    return true;
}

}

bool live() { return applied(plan); }

const Plan plan{
    .name = "ai neighbours",
    .env = ENV,
    .owner = Owner::heap("Ai_Build_BehaviourSystem+0x273e", TEST_SIZE),
    .moves = {},
    .accessors = AI_NEIGHBOUR_SITES,
    .finish = finish,
    .prepare = prepare,
};

}
