#include "core/capacity/plans_vehicle_helper.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>
#include <windows.h>

#include <array>
#include <iterator>
#include <utility>

namespace swofty_core::capacity::vehicle_helper {

namespace {

// The 27 stock pointers end at +0x178, where the original helper's service fields start.
// Keep all 0x7b8 stock bytes. IDs 27–63 occupy +0x7c8–+0x8ef in the grown allocation.
// Only the audited ordinary cache accesses below are covered. The protected safety-car
// subscriber still has its stock cache access and 32-bit mask. The terminal-damage plan's guard stays in place.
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

constexpr FnAt BUCKET_LOOKUP[] = {{Build::steam_1_0_145, 0x20, "4c 8b 94 f8 a0 00 00 00"}};
constexpr FnAt BUCKET_FILL[] = {{Build::steam_1_0_145, 0x526, "4c 89 94 f8 a0 00 00 00"}};
constexpr FnAt LIST_FILL[] = {{Build::steam_1_0_145, 0x2c0, "4e 89 8c c2 a0 00 00 00"}};
constexpr FnAt TUNING_FILL[] = {{Build::steam_1_0_145, 0xa0, "4e 89 8c c2 a0 00 00 00"}};
// DriverVariationInRaceSystem_Setup can ask for a named entry for any participant, including ID 27.
constexpr FnAt NAMED_ENTRY_LOOKUP[] = {{Build::steam_1_0_145, 0x3f, "48 8b 84 f9 a0 00 00 00"}};
constexpr FnAt NAMED_ENTRY_FILL[] = {{Build::steam_1_0_145, 0x129, "48 89 84 f9 a0 00 00 00"}};
static_assert(fn_table_ok(BUCKET_LOOKUP) && fn_table_ok(BUCKET_FILL) && fn_table_ok(LIST_FILL) && fn_table_ok(TUNING_FILL) &&
              fn_table_ok(NAMED_ENTRY_LOOKUP) && fn_table_ok(NAMED_ENTRY_FILL));

constexpr Accessor ACCESSORS[] = {
    {"site_Game_VehicleHelper_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "vehicle helper cache lookup", .field = Field::ext_scaled, .old_value = CACHE_OFFSET,
     .fn = {"Game_PerCarValueBucket_PostChangeMessage", BUCKET_LOOKUP}},
    {.site = "vehicle helper bucket cache fill", .field = Field::ext_scaled, .old_value = CACHE_OFFSET,
     .fn = {"Game_PerCarValueBucket_PostChangeMessage", BUCKET_FILL}},
    {.site = "vehicle helper list cache fill", .field = Field::ext_scaled, .old_value = CACHE_OFFSET,
     .fn = {"Sess_Setup_VehicleComponents", LIST_FILL}},
    {.site = "vehicle helper tuning cache fill", .field = Field::ext_scaled, .old_value = CACHE_OFFSET,
     .fn = {"Game_VehicleSystem_LoadTuning", TUNING_FILL}},
    {.site = "vehicle helper named-entry cache lookup", .field = Field::ext_scaled, .old_value = CACHE_OFFSET,
     .fn = {"Sess_RaceState_VehicleHasNamedEntry", NAMED_ENTRY_LOOKUP}},
    {.site = "vehicle helper named-entry cache fill", .field = Field::ext_scaled, .old_value = CACHE_OFFSET,
     .fn = {"Sess_RaceState_VehicleHasNamedEntry", NAMED_ENTRY_FILL}},
};

// Both reset sites hold the helper in RCX. Use the ordinary jump into the protected primary reset at its entry.
// The timing reset writes the last stock pointer immediately before it starts calling other systems.
constexpr runtime::Sig PRIMARY_RESET{
    "vehicle helper primary reset", "E9 8B 1B 39 0C 43 04 AD E9 98 EE 92 02", 0x2f29ee0,
    runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr runtime::Sig TIMING_RESET{
    "vehicle helper timing reset", "C5 F8 11 B1 40 01 00 00 C5 F8 11 B1 60 01 00 00 48 C7 81 70 01 00 00 00 00 00 00",
    0x2f2be2f, runtime::Sig::addr, 0, 0x10, 0, ".tls$"};

void clear_cache(safetyhook::Context &context)
{
    const uint64_t owner = context.rcx;
    if (owner && owner == ext::latest(plan))
        (void)ext::clear(plan, 0, owner);
}

bool prepare()
{
    char value[2] = {};
    return GetEnvironmentVariableA("SWOFTY_CAP_VEHICLE_HELPER", value, sizeof value) == 1 &&
           value[0] == '1' && runtime::running_build() == STEAM;
}

bool install_resets(uint64_t, uint64_t)
{
    constexpr const runtime::Sig *sites[] = {&PRIMARY_RESET, &TIMING_RESET};
    constexpr size_t lengths[] = {5, 11};
    std::array<safetyhook::MidHook, std::size(sites)> hooks;
    for (size_t i = 0; i < hooks.size(); ++i) {
        const runtime::Sig &site = *sites[i];
        const uintptr_t at = runtime::find(site, "vehicle helper", "cap");
        if (!at || at != swofty::api->module_base() + site.rva)
            return false;
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), clear_cache, safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != lengths[i] || !claim_hook(plan, site.what, at, lengths[i]))
            return false;
        hooks[i] = std::move(*hook);
    }
    for (auto &hook : hooks)
        if (!hook.enable())
            return false; // The hooks' destructors disable any hook already enabled.
    static auto *installed = new decltype(hooks)(std::move(hooks));
    (void)installed;
    swofty::log("[cap] vehicle helper: enabled ordinary cache prototype and two reset sites");
    return true;
}

}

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
    .finish = install_resets,
    .after = "vehicle helper channel",
    .extensions = EXTENSIONS,
    .ready = "site_Game_VehicleHelper_Allocated",
    .prepare = prepare,
};

}
