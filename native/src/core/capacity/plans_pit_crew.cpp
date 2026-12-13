#include "core/capacity/plans_pit_crew.hpp"

#include "core/capacity/port.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"

#include <windows.h>

// The pit crew scene plan (plans_pit_crew.hpp). The 36 ext_scaled rows come from re/db/relocations/pit_crew.tsv through
// relocations.py emit, with the instruction's offset and bytes on each known build: the cache's loads and stores in
// Game_PitStops_SetupCrew, Sess_PitStopUpdateJob_Update, Game_PitStops_CacheCarDiscLocators,
// Game_PitStops_UpdateCrewEquipmentTransforms and Car_Tyres_UpdateTyreVisibilityFromState (a callback SetupCrew makes,
// which holds its PitStopInstance at +0x30). Three protected bodies also read and fill the cache at +0x458: two ported
// in finish when SWOFTY_CAP_PIT_CREW_PORTS=1 (ports_pit_crew.inc), and 0x147c8aa60 (thunk 0x1403b6bc0), whose +0x458
// pair joins vehicle_helper's port of that thunk when SWOFTY_CAP_PIT_CREW_PORTS=1. The ready site zeroes the extension
// of each new PitStopInstance, as the inline construction zeroes the stock slots, so a slot reads "not looked up yet".
//
// SWOFTY_CAP_PIT_CREW=0 turns the plan off; SWOFTY_CAP_PIT_CREW_PORTS=1 turns the protected ports on (off by default).

namespace swofty_core::capacity::pit {

namespace cap = swofty_core::capacity;
static_assert(runtime::env_switch::reaches_game(CREW_PORTS_ENV));

#include "core/capacity/plans_pit_crew.inc"

namespace {

using cap::Build;
using cap::FnAt;
using port::Port;

#include "core/capacity/ports_pit_crew.inc"

bool finish_crew(uint64_t, uint64_t)
{
    if (!crew_ports_enabled())
        return true;
    const Build running = runtime::running_build();
    if (running == Build::steam_1_0_145)
        return port::apply_ports(crew_plan, 0, CREW_PORTS_STEAM);
    if (running == Build::kb)
        return port::apply_ports(crew_plan, 0, CREW_PORTS_KB);
    return true;
}

}

bool crew_ports_enabled()
{
    char value[2] = {};
    return GetEnvironmentVariableA(CREW_PORTS_ENV, value, sizeof value) == 1 && value[0] == '1';
}

constexpr cap::Extension CREW_EXTENSIONS[] = {
    {.name = "car cache", .base = CREW_CACHE, .stride = 8, .cap = CREW_CACHE_SLOTS},
};

constexpr cap::Plan crew_plan{.name = "pit crew",
                              .env = "SWOFTY_CAP_PIT_CREW",
                              .owner = cap::Owner::heap("site_Game_PitStopInstance_AllocSize", CREW_SIZE),
                              .accessors = CREW_ACCESSORS,
                              .finish = finish_crew,
                              .extensions = CREW_EXTENSIONS,
                              .ready = "site_Game_PitStopInstance_Allocated"};

}
