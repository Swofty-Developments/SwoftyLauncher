#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_ai_overtake_sides.hpp"

#include "core/capacity/cache_plan.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstring>

// The AI's overtake test (lanes/COMMON.md item 11). Ai_Build_BehaviourSystem makes one BehaviourTestOvertake per AI car
// (0xf0 bytes, vtable 0x145639140 on Steam 1.0.145, site_Ai_BehaviourTestOvertake_AllocSize) and stores it at
// [ctl+0x30]+0x48. Its last field is a u32[27] at +0x84, one side decision per vehicle id (0 or 2 for a side, 4 for
// none). Its Evaluate (vtable slot 4, Steam 0x14064d6f0) fills a u32[27] on its stack at rsp+0xd4 with 4, stores a
// decision at rsp+0xd4+id*4 for every car in the AI car's nearby list (0x14064efb5, and its override at 0x14064f01e),
// with no bound, then copies the 27 stack slots over the test's table (0x14064f437 to 0x14064f4b9). Ids 27 to 63 run
// from rsp+0x140 to rsp+0x1d0, over Evaluate's saved xmm6 to xmm15, which its caller then gets back corrupted. Evaluate
// itself (0x14064ebc1) and the nearby gap contributor (0x14066688c, 0x140667a0f) read the table at +0x84+id*4, past the
// 0xf0-byte test for ids 27 and up.
//
// The plan grows the test's tail so the table holds VEHICLES slots in place: every reader of +0x84+id*4 then reads a
// slot of the test, with no change to its code. Mid hooks on the two stack stores take the ids at or past the capacity
// into a per-thread u32[VEHICLES] and resume after the store, and a mid hook after Evaluate's copy writes those slots
// into the test and fills the per-thread array with 4 again, which is the game's stack fill. Evaluate runs on one
// thread from its fill to its copy. The game fills its 27 slots with 4 in the constructor, in Reset (vtable slot 5,
// reached only through the jump at 0x14064d670) and in the deserializer (vtable slot 7, 0x14064fdf2); the ready hook and
// mid hooks on the other two fill the grown slots the same way. The serializer (slot 6) streams exactly 27 slots, so the
// grown slots are not in the stream. Every instance is made with a session's AI, after the plan applies; the ready
// hook's owner lines are the census of that.
//
// SWOFTY_CAP_AI_OVERTAKE_SIDES=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.
// SWOFTY_CAP_AI_OVERTAKE_SIDES_CHECK=1 (diagnostics) also copies every stack store of an id below the capacity into a
// per-thread array filled with 4, and compares it with the game's stack slots after the copy: `[cap] ai overtake sides
// check`.
// SWOFTY_CAP_AI_OVERTAKE_SIDES_TEST_CAP=n (tests only, 1 to 26) takes the ids from n on through the hooks, so a stock
// field runs them. The hook after the copy writes their slots over the 4 the game copied for them, which leaves the
// table as the game would have.

namespace swofty_core::capacity::ai_overtake_sides {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_AI_OVERTAKE_SIDES";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_AI_OVERTAKE_SIDES_CHECK";
constexpr const char *TEST_CAP_ENV = "SWOFTY_CAP_AI_OVERTAKE_SIDES_TEST_CAP";

constexpr uint32_t STOCK_SIZE = 0xf0;
constexpr uint32_t SIDES = 0x84;
constexpr uint32_t STOCK_SLOTS = 27;
constexpr uint32_t GROWN_END = SIDES + VEHICLES * sizeof(uint32_t);
constexpr uint32_t NO_SIDE = 4;
constexpr uint64_t STACK_SIDES = 0xd4;
static_assert(SIDES + STOCK_SLOTS * sizeof(uint32_t) == STOCK_SIZE);

constexpr cap::Build STEAM = cap::Build::steam_1_0_145;
constexpr runtime::Sig SIDE_STORE{
    "overtake side store", "4C 8B 54 24 68 42 89 94 94 D4 00 00 00 49 8B 4D 00", 0x64efb5, runtime::Sig::addr, 0, 5, 0, ".tls$"};
constexpr runtime::Sig SIDE_OVERRIDE{"overtake side override",
                                     "01 C0 39 D0 0F 84 0F E9 FF FF 42 89 84 94 D4 00 00 00 E9 3C FB FF FF",
                                     0x64f01e,
                                     runtime::Sig::addr,
                                     0,
                                     0xa,
                                     0,
                                     ".tls$"};
constexpr runtime::Sig SIDES_COPIED{"overtake sides copied",
                                    "8B 84 24 3C 01 00 00 41 89 83 EC 00 00 00 31 C0 C5 F8 28 B4 24 40 01 00 00",
                                    0x64f4c0,
                                    runtime::Sig::addr,
                                    0,
                                    0xe,
                                    0,
                                    ".tls$"};
constexpr runtime::Sig RESET_JUMP{
    "overtake test reset", "E9 9B 6C 9D 07 0F 8D 1A FF 41 00 8C", 0x64d670, runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr runtime::Sig RESTORE_FILL{"overtake test restore fill",
                                    "49 B8 04 00 00 00 04 00 00 00 4C 89 81 E4 00 00 00 C7 81 EC 00 00 00 04 00 00 00",
                                    0x64fdf2,
                                    runtime::Sig::addr,
                                    0,
                                    0x11,
                                    0,
                                    ".tls$"};
constexpr size_t STORE_LENGTH = 8;
constexpr size_t COPIED_LENGTH = 11;
constexpr size_t RESET_LENGTH = 5;
constexpr size_t RESTORE_LENGTH = 10;

constexpr Accessor ACCESSORS[] = {{"site_Ai_BehaviourTestOvertake_AllocSize", Field::imm, STOCK_SIZE}};

constexpr std::array<uint32_t, VEHICLES> no_sides()
{
    std::array<uint32_t, VEHICLES> sides{};
    sides.fill(NO_SIDE);
    return sides;
}

thread_local std::array<uint32_t, VEHICLES> moved = no_sides();
thread_local std::array<uint32_t, VEHICLES> mirror = no_sides();

uint32_t held = STOCK_SLOTS;
bool checking = false;
uint64_t store_resume = 0;
uint64_t override_resume = 0;
std::atomic<uint64_t> compared{0}, differed{0};
std::atomic<bool> moved_seen{false}, unbounded_seen{false}, reset_seen{false}, restore_seen{false};

uint32_t *sides_of(uint64_t test) { return reinterpret_cast<uint32_t *>(test + SIDES); }

void store(safetyhook::Context &c, uint32_t side, uint64_t resume)
{
    const uint64_t id = c.r10;
    if (id < held) {
        if (checking)
            mirror[id] = side;
        return;
    }
    if (id < VEHICLES) {
        moved[id] = side;
        if (!moved_seen.exchange(true))
            swofty::log("[cap] ai overtake sides: id %llu's side stored past the stack's %u slots (logged once)",
                        (unsigned long long)id, held);
    } else if (!unbounded_seen.exchange(true)) {
        swofty::log("[cap] ai overtake sides: id %llu is past %u; its side is left out (logged once)", (unsigned long long)id,
                    VEHICLES);
    }
    c.rip = resume;
}

void on_store(safetyhook::Context &c) { store(c, uint32_t(c.rdx), store_resume); }

void on_override(safetyhook::Context &c) { store(c, uint32_t(c.rax), override_resume); }

void check(const safetyhook::Context &c)
{
    uint64_t calls = compared.fetch_add(1, std::memory_order_relaxed) + 1;
    for (uint32_t id = 0; id < held; id++) {
        uint32_t stack = 0;
        std::memcpy(&stack, reinterpret_cast<const void *>(c.rsp + STACK_SIDES + id * sizeof(uint32_t)), sizeof stack);
        if (stack == mirror[id])
            continue;
        uint64_t d = differed.fetch_add(1, std::memory_order_relaxed) + 1;
        if (d <= 4)
            swofty::log("[cap] ai overtake sides check: id %u differs: stack %u, hook %u", id, stack, mirror[id]);
    }
    std::fill(mirror.begin(), mirror.begin() + held, NO_SIDE);
    if (calls == 1 || calls == 1000 || calls == 100000 || calls == 10000000)
        swofty::log("[cap] ai overtake sides check: %llu calls compared, %llu slots differ", (unsigned long long)calls,
                    (unsigned long long)differed.load(std::memory_order_relaxed));
}

void on_copied(safetyhook::Context &c)
{
    if (checking)
        check(c);
    const uint64_t test = c.r11;
    if (test && cap::ext::latest(plan))
        std::memcpy(sides_of(test) + held, moved.data() + held, (VEHICLES - held) * sizeof(uint32_t));
    std::fill(moved.begin() + held, moved.end(), NO_SIDE);
}

void fill_grown(uint64_t test)
{
    uint32_t *sides = sides_of(test);
    std::fill(sides + STOCK_SLOTS, sides + VEHICLES, NO_SIDE);
}

void refill(uint64_t test, std::atomic<bool> &seen, const char *what)
{
    if (!test || !cap::ext::latest(plan))
        return;
    fill_grown(test);
    if (!seen.exchange(true))
        swofty::log("[cap] ai overtake sides: the %s filled ids %u to %u with no side (logged once)", what, STOCK_SLOTS,
                    VEHICLES - 1);
}

void on_reset(safetyhook::Context &c) { refill(c.rcx, reset_seen, "reset"); }

void on_restore(safetyhook::Context &c) { refill(c.rcx, restore_seen, "restore"); }

void owner_ready(void *owner, uint32_t) { fill_grown(reinterpret_cast<uint64_t>(owner)); }

bool requested(const char *name) { return runtime::env_switch::on(name); }

bool prepare()
{
    if (!requested(ENV))
        return false;
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] ai overtake sides: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    checking = requested(CHECK_ENV);
    char value[16] = {};
    DWORD n = GetEnvironmentVariableA(TEST_CAP_ENV, value, sizeof value);
    if (!n)
        return true;
    unsigned cars = 0;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), cars);
    if (n >= sizeof value || r.ec != std::errc{} || r.ptr != value + n || cars < 1 || cars >= STOCK_SLOTS) {
        swofty::log("[cap] ai overtake sides: %s must be 1 to %u, so the plan is refused", TEST_CAP_ENV, STOCK_SLOTS - 1);
        return false;
    }
    held = cars;
    swofty::log("[cap] ai overtake sides: TEST ONLY: %s=%u takes ids from %u on through the hooks, where the stack holds "
                "%u; never set it outside a test",
                TEST_CAP_ENV, cars, cars, STOCK_SLOTS);
    return true;
}

constexpr cache_plan::Reset HOOKS[] = {
    {&SIDE_STORE, STORE_LENGTH, on_store}, {&SIDE_OVERRIDE, STORE_LENGTH, on_override}, {&SIDES_COPIED, COPIED_LENGTH, on_copied},
    {&RESET_JUMP, RESET_LENGTH, on_reset}, {&RESTORE_FILL, RESTORE_LENGTH, on_restore},
};

bool finish(uint64_t, uint64_t)
{
    const uint64_t base = swofty::api->module_base();
    store_resume = base + SIDE_STORE.rva + STORE_LENGTH;
    override_resume = base + SIDE_OVERRIDE.rva + STORE_LENGTH;
    if (!cache_plan::finish(plan, "ai overtake sides", HOOKS, {})) {
        swofty::log("[cap] ai overtake sides: its store, copy, reset and restore hooks did not install");
        return false;
    }
    swofty::log("[cap] ai overtake sides: ids %u to %u of every overtake test's side table go through a per-thread array "
                "and the grown tail%s",
                held, VEHICLES - 1, checking ? "; check on" : "");
    return true;
}

}

const Plan plan{
    .name = "ai overtake sides",
    .owner = Owner::heap("site_Ai_BehaviourTestOvertake_AllocSize", STOCK_SIZE, GROWN_END),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Ai_BehaviourTestOvertake_Allocated",
    .prepare = prepare,
    .owner_ready = owner_ready,
};

}
