#include "core/capacity/plans_ai_lateral_gaps.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <array>
#include <atomic>
#include <charconv>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <utility>

// The AI's nearby-car gap contributor (lanes/COMMON.md item 11). Ai_Build_BehaviourSystem makes one per AI car
// (0x78 bytes, vtable 0x14563a840 on Steam 1.0.145, site_Ai_LateralNearbyGaps_AllocSize) and keeps a float[27] in it at
// +8, one slot per vehicle id. Its update (vtable slot 2, Ai_Unk_1406663d0, Steam 0x140666410) zeroes a float[27] on its
// stack at rsp+0xb0, and for each car in the AI car's nearby list stores max(the car's gap, slot id of the object's
// table) at rsp+0xb0+id*4 (0x14066793d), then copies the 27 stack floats back over the object's table at its one exit
// (0x140667c21), so a car that left the list starts again from 0. The store has no bound: ids 27 to 63 run from
// rsp+0x11c to rsp+0x1ac, over the update's saved xmm6 to xmm14, which the caller then gets back corrupted, and the read
// of the table runs past the 0x78-byte object.
//
// The plan grows the object by a pass buffer of VEHICLES - 1 floats right after its stock bytes (where the stack
// array's slots past the capacity go) and an extension of its table for ids 27 to VEHICLES - 1. A mid hook on the stack
// store takes the ids at or past the capacity: it recomputes the game's vmaxss from the extension slot, puts the
// result in xmm7 as the game would, stores it in the pass buffer and resumes after the store. A mid hook on the
// writeback (after the update loads the object into rcx) copies the pass buffer over the extension and zeroes the
// buffer for the next update, which is the game's zeroed stack array for those ids. The ready hook zeroes both in each
// new object. The game's own read of the table for an id past the capacity still runs before the hook and lands inside
// the grown object (its padding and pass buffer), a harmless read whose result the hook replaces. Every instance is made with a session's
// AI, after the plan applies; the ready hook's owner lines are the census of that.
//
// SWOFTY_CAP_AI_LATERAL_GAPS=1 turns it on (off by default while it is a prototype), on Steam 1.0.145 only.
// SWOFTY_CAP_AI_LATERAL_GAPS_CHECK=1 (diagnostics) also compares, for every id below the capacity, the hook's value
// (from the same slot arithmetic) with the game's vmaxss result in xmm7 at the store: `[cap] ai lateral gaps check`.
// SWOFTY_CAP_AI_LATERAL_GAPS_TEST_CAP=n (tests only, 1 to 26) lowers the table's capacity to n, so a stock field runs
// ids n and up through the extension, the pass buffer and both hooks. The game's writeback still copies its stack
// slots n to 26, which the hook left at 0, over the stock slots no reader uses any more.

namespace swofty_core::capacity::ai_lateral_gaps {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_AI_LATERAL_GAPS";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_AI_LATERAL_GAPS_CHECK";
constexpr const char *TEST_CAP_ENV = "SWOFTY_CAP_AI_LATERAL_GAPS_TEST_CAP";

constexpr uint32_t STOCK_SIZE = 0x78;
constexpr uint32_t GAPS = 8;
constexpr uint32_t STOCK_SLOTS = 27;
constexpr uint32_t PASS = STOCK_SIZE;
constexpr uint32_t PASS_SLOTS = VEHICLES - 1;
constexpr uint32_t PASS_END = PASS + PASS_SLOTS * sizeof(float);
static_assert(GAPS + STOCK_SLOTS * sizeof(float) + sizeof(float) == STOCK_SIZE);

constexpr cap::Build STEAM = cap::Build::steam_1_0_145;
constexpr runtime::Sig GAP_STORE{
    "lateral nearby gap store", "48 8B 4C 24 68 C5 FA 5F 7C 81 08 C5 FA 11 BC 84 B0 00 00 00", 0x66793d,
    runtime::Sig::addr, 0, 0xb, 0, ".tls$"};
constexpr runtime::Sig WRITEBACK{
    "lateral nearby gap writeback", "48 8B 4C 24 68 C5 F8 11 49 18 C5 F8 11 41 08 C5 F8 11 59 38 C5 F8 11 51 28",
    0x667c4a, runtime::Sig::addr, 0, 5, 0, ".tls$"};
constexpr size_t STORE_LENGTH = 9;
constexpr size_t WRITEBACK_LENGTH = 5;

constinit Extension EXTENSIONS[] = {{.name = "nearby gap", .base = GAPS, .stride = 4, .cap = STOCK_SLOTS}};

constexpr Accessor ACCESSORS[] = {{"site_Ai_LateralNearbyGaps_AllocSize", Field::imm, STOCK_SIZE}};

bool checking = false;
uint64_t resume = 0;
std::atomic<uint64_t> compared{0}, differed{0};
std::atomic<bool> past_capacity_seen{false}, unbounded_seen{false};

float *pass_of(uint64_t owner) { return reinterpret_cast<float *>(owner + PASS); }

void check(uint64_t id, float port, float game)
{
    uint64_t n = compared.fetch_add(1, std::memory_order_relaxed) + 1;
    if (std::memcmp(&port, &game, sizeof port)) {
        uint64_t d = differed.fetch_add(1, std::memory_order_relaxed) + 1;
        if (d <= 4)
            swofty::log("[cap] ai lateral gaps check: id %llu differs: game %g, hook %g", (unsigned long long)id,
                        double(game), double(port));
    }
    if (n == 1 || n == 1000 || n == 100000 || n == 10000000)
        swofty::log("[cap] ai lateral gaps check: %llu stores compared, %llu differ", (unsigned long long)n,
                    (unsigned long long)differed.load(std::memory_order_relaxed));
}

void on_store(safetyhook::Context &c)
{
    const uint64_t id = c.rax;
    const uint32_t held = EXTENSIONS[0].cap;
    if (id < held && !checking)
        return;
    const uint64_t owner = c.rcx;
    const auto *slot = id < VEHICLES ? static_cast<const float *>(ext::slot(plan, 0, owner, uint32_t(id))) : nullptr;
    const float gap = c.xmm0.f32[0];
    const float old = slot ? *slot : 0.0f;
    const float value = gap > old ? gap : old;
    if (id < held) {
        check(id, value, c.xmm7.f32[0]);
        return;
    }
    c.xmm7 = c.xmm0;
    c.xmm7.f32[0] = value;
    if (slot) {
        pass_of(owner)[id - held] = value;
        if (!past_capacity_seen.exchange(true))
            swofty::log("[cap] ai lateral gaps: id %llu stored past the table's %u slots (logged once)",
                        (unsigned long long)id, held);
    } else if (!unbounded_seen.exchange(true)) {
        swofty::log("[cap] ai lateral gaps: id %llu is past %u; its gap is left out of the pass (logged once)",
                    (unsigned long long)id, VEHICLES);
    }
    c.rip = resume;
}

void on_writeback(safetyhook::Context &c)
{
    const uint64_t owner = c.rcx;
    const uint32_t held = EXTENSIONS[0].cap;
    auto *to = static_cast<float *>(ext::slot(plan, 0, owner, held));
    if (!to)
        return;
    float *from = pass_of(owner);
    std::memcpy(to, from, (VEHICLES - held) * sizeof(float));
    std::memset(from, 0, (VEHICLES - held) * sizeof(float));
}

bool requested(const char *name)
{
    char value[2] = {};
    return GetEnvironmentVariableA(name, value, sizeof value) == 1 && value[0] == '1';
}

bool prepare()
{
    if (!requested(ENV))
        return false;
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] ai lateral gaps: Steam 1.0.145 only, so the plan is refused");
        return false;
    }
    checking = requested(CHECK_ENV);
    char value[16] = {};
    DWORD n = GetEnvironmentVariableA(TEST_CAP_ENV, value, sizeof value);
    if (!n)
        return true;
    unsigned held = 0;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), held);
    if (n >= sizeof value || r.ec != std::errc{} || r.ptr != value + n || held < 1 || held >= STOCK_SLOTS) {
        swofty::log("[cap] ai lateral gaps: %s must be 1 to %u, so the plan is refused", TEST_CAP_ENV, STOCK_SLOTS - 1);
        return false;
    }
    EXTENSIONS[0].cap = held;
    EXTENSIONS[0].note = "TEST ONLY, SWOFTY_CAP_AI_LATERAL_GAPS_TEST_CAP";
    swofty::log("[cap] ai lateral gaps: TEST ONLY: %s=%u puts ids from %u on in the extension, where the game holds %u; "
                "never set it outside a test",
                TEST_CAP_ENV, held, held, STOCK_SLOTS);
    return true;
}

bool finish(uint64_t, uint64_t)
{
    constexpr const runtime::Sig *sites[] = {&GAP_STORE, &WRITEBACK};
    constexpr safetyhook::MidHookFn callbacks[] = {on_store, on_writeback};
    constexpr size_t lengths[] = {STORE_LENGTH, WRITEBACK_LENGTH};
    const uint64_t base = swofty::api->module_base();
    std::array<safetyhook::MidHook, std::size(sites)> hooks;
    for (size_t i = 0; i < hooks.size(); ++i) {
        const runtime::Sig &site = *sites[i];
        const uintptr_t at = runtime::find(site, "ai lateral gaps", "cap");
        if (!at || at != base + site.rva)
            return false;
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), callbacks[i], safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != lengths[i] || !cap::claim_hook(plan, site.what, at, lengths[i])) {
            swofty::log("[cap] ai lateral gaps: the hook at %s (0x%llx) did not install over %zu bytes", site.what,
                        (unsigned long long)at, lengths[i]);
            return false;
        }
        hooks[i] = std::move(*hook);
    }
    resume = base + GAP_STORE.rva + STORE_LENGTH;
    for (auto &hook : hooks)
        if (!hook.enable())
            return false;
    static auto *installed = new decltype(hooks)(std::move(hooks));
    (void)installed;
    swofty::log("[cap] ai lateral gaps: ids %u to %u of every nearby gap table go through the extension and a pass "
                "buffer of %u floats%s",
                EXTENSIONS[0].cap, VEHICLES - 1, PASS_SLOTS, checking ? "; check on" : "");
    return true;
}

}

const Plan plan{
    .name = "ai lateral gaps",
    .owner = Owner::heap("site_Ai_LateralNearbyGaps_AllocSize", STOCK_SIZE, PASS_END),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = finish,
    .extensions = EXTENSIONS,
    .ready = "site_Ai_LateralNearbyGaps_Allocated",
    .prepare = prepare,
};

}
