#include "core/capacity/plans_ai_masks.hpp"

#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

// The AiManager's vehicle masks (lanes/COMMON.md "Shared mechanisms", Field::wide). The AiManager (0xf8 bytes, vtable
// 0x1456361e0 on Steam 1.0.145, made inline in Game_GameConfig_AddAllSystems, held by g_Game_VehicleStateRoot, the pit
// lane manager +0xb08, the pit lane system +0x2b8, the session states +0xd40 and the controller system +0x80) keeps
// three masks with one bit per vehicle id, each a dword followed by a dword its constructor sets to 32 and nothing reads:
//   +0x88 full reset: all ones at race start (Game_SessionStatePreRaceToRace_OnExitFinalizeAndPostBus and the spectator
//         check state, through +0xd40) and from the dev tool reset (vtable slot 17). Ai_Manager_Update (slot 34) fully
//         resets each car whose bit is set, then zeroes the mask.
//   +0x90 reset: set by the pit lane (Game_PitLane_UpdateMovement's reset to track, state 14) and by protected callbacks,
//         read by Ai_Manager_Update and Ai_Unk_143897ed0, zeroed by Ai_Manager_Update every frame.
//   +0x98 state: set and cleared per car by Ai_Manager_Update, zeroed by Sess_Build_AiSystem (slot 11), read by the pit
//         lane (follow limit, speed cap, release and arrival window checks) and Sess_ControllerSystem_ApplyRecord.
// Every operation on them is 32-bit, so ids 32 to 63 alias onto ids 0 to 31: a `shl` or a `bt` takes its count mod 32,
// and a car past 31 resets, or is read as, the car 32 below it.
//
// The plan widens each of those instructions to 64 bits (plans_ai_masks_sites.inc), so the dword after each mask is
// its upper half and ids 32 to 63 get bits of their own: in place where the instruction has a REX prefix, else from a
// hooked run (wide_logic.hpp; ApplyRecord's `bt` before its `jae` joins the load's run past the hook's span). A mid hook
// on the constructor's store after the three 32s zeroes them, since the upper halves would otherwise start with bit 37
// set. The pit lane's bit in Game_PitLane_UpdateMovement goes through its stack slot rsp+0x88 as a qword: rsp+0x8c is a
// float local of the code that runs before the car loop and is never read after it (checked on the function's flow
// graph through its state switch), so the loop's store over it is safe.
//
// Three protected bodies (.trace) touch the masks too, and run from ported copies with wide offsets (port_logic.hpp):
//   0x14f36f6c0 (thunk 0x142f44450): `or [AiManager+0x90], 1 << id` after a vtable call; this plan ports it.
//   0x147e94930 (thunk 0x140604aa0, vtable slot 14): zeroes +0x98, which as a dword left its upper half's bits until the
//   next Sess_Build_AiSystem; this plan ports it.
//   0x14fef5b70 (thunk 0x1434d1be0): the pit lane's reset to track, the same `or` through the pit lane system's +0x2b8.
//   The vehicle helper plan ports it for its cache and widens the `shl` and `or` of its copy once this plan applied
//   (live()), so this plan is listed before it.
// Game_Pitlane_Multiplayer_resetToTrack's two `or`s are in the list although multiplayer rooms stay under 32 cars.
//
// SWOFTY_CAP_AI_MASKS=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.

namespace swofty_core::capacity::ai_masks {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_AI_MASKS";
constexpr cap::Build STEAM = cap::Build::steam_1_0_145;
constexpr uint32_t MANAGER_SIZE = 0xf8;
constexpr uint32_t UPPER_HALVES[] = {0x8c, 0x94, 0x9c};

#include "core/capacity/plans_ai_masks_sites.inc"

template <size_t N> constexpr bool wide_rows_ok(const Accessor (&rows)[N])
{
    for (const Accessor &a : rows)
        if (a.field != Field::wide || a.old_value != 32 || a.value != DERIVE || !is_image(a.fn) || !fn_table_ok(a.fn.at))
            return false;
    return true;
}
static_assert(wide_rows_ok(AI_MASK_SITES));

constexpr runtime::Sig WIDTHS{"AiManager mask width stores",
                              "C5 F8 11 8F 8C 00 00 00 C7 87 9C 00 00 00 20 00 00 00 66 C7 87 A0 00 00 00 01 00",
                              0x7e5d3e,
                              runtime::Sig::addr,
                              0,
                              0x12,
                              0,
                              ".tls$"};
constexpr size_t WIDTHS_LENGTH = 9;

#include "core/capacity/ports_ai_masks.inc"

static_assert(port::ports_ok(PORTS));

std::atomic<bool> zeroed_seen{false};

void on_widths(safetyhook::Context &c)
{
    auto *manager = reinterpret_cast<uint8_t *>(c.rdi);
    for (uint32_t at : UPPER_HALVES)
        std::memset(manager + at, 0, sizeof(uint32_t));
    if (!zeroed_seen.exchange(true))
        swofty::log("[cap] ai masks: AiManager 0x%llx made: upper halves +0x8c, +0x94 and +0x9c zeroed (logged once)",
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
        swofty::log("[cap] ai masks: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    return true;
}

bool finish(uint64_t, uint64_t)
{
    const uint64_t base = swofty::api->module_base();
    const uintptr_t at = runtime::find(WIDTHS, "ai masks", "cap");
    if (!at || at != base + WIDTHS.rva)
        return false;
    auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), on_widths, safetyhook::MidHook::StartDisabled);
    if (!hook || hook->original_bytes().size() != WIDTHS_LENGTH || !cap::claim_hook(plan, WIDTHS.what, at, WIDTHS_LENGTH)) {
        swofty::log("[cap] ai masks: the hook at %s (0x%llx) did not install over %zu bytes", WIDTHS.what,
                    (unsigned long long)at, WIDTHS_LENGTH);
        return false;
    }
    const port::PortSet set{port::NO_EXTENSION, PORTS};
    if (!port::apply_ports(plan, std::span<const port::PortSet>(&set, 1)) || !hook->enable())
        return false;
    static auto *installed = new safetyhook::MidHook(std::move(*hook));
    (void)installed;
    swofty::log("[cap] ai masks: the full reset, reset and state masks take ids 0 to 63; a new AiManager's upper halves "
                "start at 0");
    return true;
}

}

bool live() { return applied(plan); }

const Plan plan{
    .name = "ai masks",
    .env = ENV,
    .owner = Owner::heap("Game_GameConfig_AddAllSystems+0x749", MANAGER_SIZE),
    .moves = {},
    .accessors = AI_MASK_SITES,
    .finish = finish,
    .prepare = prepare,
};

}
