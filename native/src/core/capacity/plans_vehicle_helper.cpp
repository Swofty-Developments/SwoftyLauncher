#include "core/capacity/plans_vehicle_helper.hpp"

#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>
#include <windows.h>

#include <array>
#include <atomic>
#include <iterator>
#include <utility>

namespace swofty_core::capacity::vehicle_helper {

namespace {

// The 27 stock pointers end at +0x178, where the original helper's service fields start.
// Keep all 0x7b8 stock bytes. IDs 27–63 occupy +0x7c8–+0x8ef in the grown allocation.
// Every ordinary cache lookup and fill of the Steam scan is an extension accessor (plans_vehicle_helper_sites.inc), and
// every protected body that indexes the cache runs as a port behind its thunk (ports_vehicle_helper.inc), the safety car
// logic graph's terminal damage handler among them: its 32-bit pending mask takes id & 31, and its update only tests
// the mask for zero, so the port changes nothing else. With the ports live the terminal damage guard posts the message
// for every vehicle (safety_car_ported).
constexpr uint32_t STOCK_SIZE = 0x7b8;
constexpr uint32_t CACHE_OFFSET = 0xa0;
constexpr uint32_t STOCK_SLOTS = 27;
constexpr Extension EXTENSIONS[] = {{.name = "per-vehicle cache", .base = CACHE_OFFSET, .stride = 8, .cap = STOCK_SLOTS}};
constexpr Build STEAM = Build::steam_1_0_145;

// CannotRegainPosition owns a trailing array at +0x40. Its reset in the protected game section uses the full
// vehicle ID as an index. On Steam 1.0.145, ID 28 cleared the next channel's vtable because +0x120 was outside
// this 0x118-byte object. Grow only the tail so the protected readers and both channels keep their layout.
constexpr uint32_t CHANNEL_SIZE = 0x118;
constexpr uint32_t CHANNEL_SLOTS = 0x40;
constexpr uint32_t CHANNEL_GROWN_SIZE = CHANNEL_SLOTS + VEHICLES * sizeof(uint64_t);
static_assert(CHANNEL_SIZE == CHANNEL_SLOTS + STOCK_SLOTS * sizeof(uint64_t));
constexpr Accessor CHANNEL_ACCESSORS[] = {{"site_Game_CannotRegainPosition_AllocSize", Field::imm, CHANNEL_SIZE}};

#include "core/capacity/plans_vehicle_helper_sites.inc"
#include "core/capacity/ports_vehicle_helper.inc"

constexpr bool sites_ok()
{
    for (const Accessor &a : CACHE_SITES)
        if (a.field != Field::ext_scaled || !is_image(a.fn) || !fn_table_ok(a.fn.at))
            return false;
    return true;
}
static_assert(sites_ok());
static_assert(ports_ok(CACHE_PORTS));

constexpr Accessor ALLOC_SIZE[] = {{"site_Game_VehicleHelper_AllocSize", Field::imm, STOCK_SIZE}};
constexpr auto ACCESSORS = [] {
    std::array<Accessor, std::size(ALLOC_SIZE) + std::size(CACHE_SITES)> all{};
    size_t n = 0;
    for (const Accessor &a : ALLOC_SIZE)
        all[n++] = a;
    for (const Accessor &a : CACHE_SITES)
        all[n++] = a;
    return all;
}();

// Both reset sites hold the helper in RCX. Use the ordinary jump into the protected primary reset at its entry.
// The timing reset writes the last stock pointer immediately before it starts calling other systems.
constexpr runtime::Sig PRIMARY_RESET{
    "vehicle helper primary reset", "E9 8B 1B 39 0C 43 04 AD E9 98 EE 92 02", 0x2f29ee0,
    runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr runtime::Sig TIMING_RESET{
    "vehicle helper timing reset", "C5 F8 11 B1 40 01 00 00 C5 F8 11 B1 60 01 00 00 48 C7 81 70 01 00 00 00 00 00 00",
    0x2f2be2f, runtime::Sig::addr, 0, 0x10, 0, ".tls$"};

std::atomic<bool> ported{false};
std::atomic<bool> primary_seen{false}, timing_seen{false};

void clear_cache(uint64_t owner, std::atomic<bool> &seen, const char *what)
{
    if (!owner || owner != ext::latest(plan) || !ext::clear(plan, 0, owner))
        return;
    if (!seen.exchange(true))
        swofty::log("[cap] vehicle helper: the %s cleared the cache extension of owner 0x%llx (logged once)", what,
                    (unsigned long long)owner);
}

void clear_primary(safetyhook::Context &context) { clear_cache(context.rcx, primary_seen, "primary reset"); }

void clear_timing(safetyhook::Context &context) { clear_cache(context.rcx, timing_seen, "timing reset"); }

bool prepare()
{
    char value[2] = {};
    return GetEnvironmentVariableA("SWOFTY_CAP_VEHICLE_HELPER", value, sizeof value) == 1 &&
           value[0] == '1' && runtime::running_build() == STEAM;
}

bool finish(uint64_t, uint64_t)
{
    constexpr const runtime::Sig *sites[] = {&PRIMARY_RESET, &TIMING_RESET};
    constexpr safetyhook::MidHookFn callbacks[] = {clear_primary, clear_timing};
    constexpr size_t lengths[] = {5, 11};
    std::array<safetyhook::MidHook, std::size(sites)> hooks;
    for (size_t i = 0; i < hooks.size(); ++i) {
        const runtime::Sig &site = *sites[i];
        const uintptr_t at = runtime::find(site, "vehicle helper", "cap");
        if (!at || at != swofty::api->module_base() + site.rva)
            return false;
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), callbacks[i], safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != lengths[i] || !claim_hook(plan, site.what, at, lengths[i]))
            return false;
        hooks[i] = std::move(*hook);
    }
    for (auto &hook : hooks)
        if (!hook.enable())
            return false; // The hooks' destructors disable any hook already enabled.
    if (!port::apply_ports(plan, 0, CACHE_PORTS))
        return false;
    static auto *installed = new decltype(hooks)(std::move(hooks));
    (void)installed;
    ported.store(true, std::memory_order_release);
    swofty::log("[cap] vehicle helper: %zu ordinary cache sites, %zu ported protected bodies and two reset sites",
                std::size(CACHE_SITES), std::size(CACHE_PORTS));
    return true;
}

}

bool safety_car_ported() { return ported.load(std::memory_order_acquire); }

const Plan channel_plan{
    .name = "vehicle helper channel",
    .owner = Owner::heap("site_Game_CannotRegainPosition_AllocSize", CHANNEL_SIZE, CHANNEL_GROWN_SIZE),
    .moves = {},
    .accessors = CHANNEL_ACCESSORS,
    .after = "vehicle system",
    .ready = "site_Game_CannotRegainPosition_Allocated",
    .prepare = prepare,
};

const Plan plan{
    .name = "vehicle helper prototype",
    .owner = Owner::heap("site_Game_VehicleHelper_AllocSize", STOCK_SIZE),
    .accessors = ACCESSORS,
    .finish = finish,
    .after = "vehicle helper channel",
    .extensions = EXTENSIONS,
    .ready = "site_Game_VehicleHelper_Allocated",
    .prepare = prepare,
};

}
