#include "core/capacity/plans_vehicle_caches.hpp"

#include "core/capacity/cache_plan.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mixin.hpp>

#include <windows.h>

#include <atomic>
#include <iterator>

namespace swofty_core::capacity::vehicle_caches {

namespace {

// Two systems keep the VehicleHelperSystem's cache template: a qword per vehicle id, filled on first use from the
// owner's participant list and read back after, 27 slots and then the next field. Id 27 reads the next field as a
// cached participant. Each keeps its stock layout and gets an extension for ids 27-63 at the end of the grown
// allocation; every lookup and fill the scan proved, or the 28-car field census saw, is an extension accessor
// (plans_vehicle_caches_sites.inc), and each reset that zeroes the 27 slots zeroes the extension too.
constexpr Build STEAM = Build::steam_1_0_145;
constexpr uint32_t STOCK_SLOTS = 27;

// NetworkSafetyCarTether: 0x210 bytes (align 8), participants at +0x48/+0x50, cache +0x60..+0x137, then a field its
// safety car update reads every frame. The registry key 0x146102b98 hands it to the misconduct, engineer and AI systems.
constexpr uint32_t TETHER_SIZE = 0x210;
constexpr uint32_t TETHER_CACHE = 0x60;
static_assert(TETHER_CACHE + STOCK_SLOTS * sizeof(uint64_t) == 0x138);
constexpr Extension TETHER_EXTENSIONS[] = {{.name = "per-vehicle cache", .base = TETHER_CACHE, .stride = 8, .cap = STOCK_SLOTS}};

// FormationLapLogicSystem: 0x270 bytes (align 0x10), participants at +0x118/+0x120, cache +0x130..+0x207, then a
// pointer whose +0x1a8 the formation lap reads.
constexpr uint32_t FORMATION_SIZE = 0x270;
constexpr uint32_t FORMATION_CACHE = 0x130;
static_assert(FORMATION_CACHE + STOCK_SLOTS * sizeof(uint64_t) == 0x208);
constexpr Extension FORMATION_EXTENSIONS[] = {
    {.name = "per-vehicle cache", .base = FORMATION_CACHE, .stride = 8, .cap = STOCK_SLOTS}};

#include "core/capacity/plans_vehicle_caches_sites.inc"
#include "core/capacity/ports_vehicle_caches.inc"

static_assert(cache_plan::sites_ok(TETHER_SITES));
static_assert(cache_plan::sites_ok(FORMATION_SITES));
static_assert(ports_ok(FORMATION_PORTS));

constexpr Accessor TETHER_ALLOC[] = {{"site_Game_SafetyCarTether_AllocSize", Field::imm, TETHER_SIZE}};
constexpr Accessor FORMATION_ALLOC[] = {{"site_Sess_FormationLapLogic_AllocSize", Field::imm, FORMATION_SIZE}};
constexpr auto TETHER_ACCESSORS = cache_plan::join(TETHER_ALLOC, TETHER_SITES);
constexpr auto FORMATION_ACCESSORS = cache_plan::join(FORMATION_ALLOC, FORMATION_SITES);

// The resets that zero the 27 slots. Three take the owner in RCX: the tether's protected reset (thunk 0x14360ee00), the
// formation lap's protected reset (thunk 0x1436198a0) and Sess_FormationLapLogic_Reset at its last slot store. Two read
// the owner from a global (thunks 0x14360d350 and 0x143615de0); a clear only touches the plan's latest owner.
constexpr runtime::Sig TETHER_RESET{
    "safety car tether reset", "E9 8B 5C C0 0C F3 7F E9 E7 FE CC 23 AB", 0x360ee00, runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr runtime::Sig TETHER_GLOBAL_RESET{
    "safety car tether global reset", "E9 FB 46 C0 0C 50 C4 03 20 5F 23 E9 8B", 0x360d350, runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr uint32_t TETHER_GLOBAL = 0x6100680;
constexpr runtime::Sig FORMATION_RESET{"formation lap reset",
                                       "48 C7 81 00 02 00 00 00 00 00 00 48 8B 99 A0 00 00 00 4C 8B B1 A8 00 00",
                                       0x361866f,
                                       runtime::Sig::addr,
                                       0,
                                       0,
                                       0,
                                       ".tls$"};
constexpr runtime::Sig FORMATION_THIS_RESET{
    "formation lap protected reset", "E9 CB 62 C2 0C 75 8B 0F 83 AB 20 85 01", 0x36198a0, runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr runtime::Sig FORMATION_GLOBAL_RESET{
    "formation lap global reset", "E9 AB 23 C2 0C 6D 7E 60 B4 03 0F 8A 13", 0x3615de0, runtime::Sig::addr, 0, 0, 0, ".tls$"};
constexpr uint32_t FORMATION_GLOBAL = 0x61008d0;

std::atomic<bool> tether_seen{false}, tether_global_seen{false};
std::atomic<bool> formation_seen{false}, formation_this_seen{false}, formation_global_seen{false};

uint64_t global(uint32_t rva) { return *reinterpret_cast<const uint64_t *>(swofty::api->module_base() + rva); }

void clear_tether(safetyhook::Context &c)
{
    cache_plan::clear(tether_plan, c.rcx, tether_seen, "safety car tether cache", "protected reset");
}

void clear_tether_global(safetyhook::Context &)
{
    cache_plan::clear(tether_plan, global(TETHER_GLOBAL), tether_global_seen, "safety car tether cache", "global reset");
}

void clear_formation(safetyhook::Context &c)
{
    cache_plan::clear(formation_plan, c.rcx, formation_seen, "formation lap cache", "reset");
}

void clear_formation_this(safetyhook::Context &c)
{
    cache_plan::clear(formation_plan, c.rcx, formation_this_seen, "formation lap cache", "protected reset");
}

void clear_formation_global(safetyhook::Context &)
{
    cache_plan::clear(formation_plan, global(FORMATION_GLOBAL), formation_global_seen, "formation lap cache", "global reset");
}

constexpr cache_plan::Reset TETHER_RESETS[] = {{&TETHER_RESET, 5, clear_tether}, {&TETHER_GLOBAL_RESET, 5, clear_tether_global}};
constexpr cache_plan::Reset FORMATION_RESETS[] = {{&FORMATION_RESET, 11, clear_formation},
                                                  {&FORMATION_THIS_RESET, 5, clear_formation_this},
                                                  {&FORMATION_GLOBAL_RESET, 5, clear_formation_global}};

bool switched(const char *name)
{
    char value[2] = {};
    return GetEnvironmentVariableA(name, value, sizeof value) == 1 && value[0] == '1' && runtime::running_build() == STEAM;
}

bool prepare_tether() { return switched("SWOFTY_CAP_TETHER_CACHE"); }

bool prepare_formation() { return switched("SWOFTY_CAP_FORMATION_CACHE"); }

bool finish_tether(uint64_t, uint64_t)
{
    if (!cache_plan::finish(tether_plan, "safety car tether cache", TETHER_RESETS, {}))
        return false;
    swofty::log("[cap] safety car tether cache: %zu ordinary cache sites and %zu reset sites", std::size(TETHER_SITES),
                std::size(TETHER_RESETS));
    return true;
}

bool finish_formation(uint64_t, uint64_t)
{
    if (!cache_plan::finish(formation_plan, "formation lap cache", FORMATION_RESETS, FORMATION_PORTS))
        return false;
    swofty::log("[cap] formation lap cache: %zu ordinary cache sites, %zu ported protected bodies and %zu reset sites",
                std::size(FORMATION_SITES), std::size(FORMATION_PORTS), std::size(FORMATION_RESETS));
    return true;
}

}

const Plan tether_plan{
    .name = "safety car tether cache",
    .owner = Owner::heap("site_Game_SafetyCarTether_AllocSize", TETHER_SIZE),
    .moves = {},
    .accessors = TETHER_ACCESSORS,
    .finish = finish_tether,
    .extensions = TETHER_EXTENSIONS,
    .ready = "site_Game_SafetyCarTether_Allocated",
    .prepare = prepare_tether,
};

const Plan formation_plan{
    .name = "formation lap cache",
    .owner = Owner::heap("site_Sess_FormationLapLogic_AllocSize", FORMATION_SIZE),
    .moves = {},
    .accessors = FORMATION_ACCESSORS,
    .finish = finish_formation,
    .extensions = FORMATION_EXTENSIONS,
    .ready = "site_Sess_FormationLapLogic_Allocated",
    .prepare = prepare_formation,
};

}
