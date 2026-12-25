#include "core/boxes/era/coop_pick.hpp"
#include "core/guards/guard.hpp"
#include "core/runtime/runtime.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>
#include <mutex>
#include <string>

// Co-op list guard (re/bindings/session/site_Sess_GarageSlots_*.json).
//
// The save of a Co-op career names its entrant list by a number of the PC that saved it. On the other PC that number can
// be empty, and the session loads without a list. Sess_Assign_GarageSlotsByClass reads the list unchecked for the garage
// assignments 0 (the list's previous season standings) and 3 (its fixed garages): ACCESS_VIOLATION reading 0x48 at
// F1_25.exe+0x24ab144.
//
// boxes/picker/sessions.cpp takes the setup mode's only list as the load begins when the career's numbers fit this PC,
// and leaves here why a load has none. At the two reads the guard closes the game with that reason when the list is still
// missing. It waits until then because a list the room sends can arrive after the load began. The instruction behind the
// site would fault in every case the guard stops, so it ends no session that could go on.
//
// Only for a Co-op career. In any other mode, and with a list, the game's code runs unchanged.
//
// SWOFTY_COOP_LIST_GUARD=0 turns it off, with the choice of the only list.

namespace {

namespace guards = swofty_core::guards;

constexpr const char *MIXIN = "swofty_core.dll (co-op list guard)";
constexpr const char *ENV = "SWOFTY_COOP_LIST_GUARD";
constexpr const char *STANDINGS = "site_Sess_GarageSlots_ListStandings";
constexpr const char *ASSIGNMENTS = "site_Sess_GarageSlots_ListAssignments";
constexpr uintptr_t SELECTED_LIST = 0xe18;

struct Held {
    std::mutex lock;
    std::string why;
};

Held &held()
{
    static Held h;
    return h;
}

void list_read(SwoftyContext *c)
{
    uintptr_t list = 0;
    if (!swofty::mem::read(static_cast<uintptr_t>(c->r15) + SELECTED_LIST, list))
        return;
    std::string why;
    {
        std::lock_guard<std::mutex> g(held().lock);
        why = held().why;
    }
    if (runtime::era::coop_stops(list, why))
        runtime::era_stop_session_load(why);
}

guards::SiteGuard guard{guards::CoreSetId::coop_list,
                        {
                            .set = MIXIN,
                            .name = "[era] co-op list guard",
                            .env = ENV,
                            .needs = {STANDINGS, ASSIGNMENTS},
                            .mixins = {{STANDINGS, SWOFTY_MIXIN_SITE, 100, (void *)&list_read, nullptr},
                                       {ASSIGNMENTS, SWOFTY_MIXIN_SITE, 100, (void *)&list_read, nullptr}},
                            .armed = "a Co-op career whose entrant list is not on this PC stops with the reason instead of "
                                     "faulting in the garage step",
                        }};

}

namespace runtime {

bool coop_list_on()
{
    char value[16];
    return !guards::env_off(ENV, value);
}

void coop_list_expect(const std::string &why)
{
    std::lock_guard<std::mutex> g(held().lock);
    held().why = why;
}

}
