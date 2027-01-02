#include <swofty/game.hpp>
#include <swofty/mixin.hpp>

#include "core/guards/guard.hpp"
#include "core/guards/session/driver_look_logic.hpp"
#include "core/guards/skips.hpp"

#include <cstdint>

// The function that builds the driver of the day screen at the end of a race looks up the entry's packed look with
// Wear_Get_DriverCustomisation_Thunk and reads the record's own look at +0xc540 without a check. An entry with no
// look, or one that names a look that is not loaded, gets null and the game faults (ACCESS_VIOLATION reading 0xc540
// at F1_25.exe+0x1cba2e8 on Steam build 26566308). The site is the instruction the call returns to, so no other
// caller of the lookup is changed, and the game's own lookup has already run. On null, core hands the screen the
// first of the game's preloaded looks that resolves.
//
// SWOFTY_DRIVER_LOOK_GUARD=0 turns it off.

namespace {

constexpr const char *MIXIN = "swofty_core.dll (driver of the day look guard)";
constexpr const char *LOOKUP = "Wear_Get_DriverCustomisation_Thunk";
constexpr const char *RETURN = "site_Wear_DriverOfDay_LookRecordReturn";

namespace guards = swofty_core::guards;
namespace dl = runtime::driver_look;

uintptr_t lookup_at = 0;
guards::LogFirst<1> missing;

void look_returned(SwoftyContext *c)
{
    if (c->rax)
        return;
    const auto lookup = reinterpret_cast<swofty::game::Wear_Get_DriverCustomisation_Thunk_t *>(lookup_at);
    void *const entrants = *reinterpret_cast<void *const *>(c->rsi + dl::ENTRANTS_AT);
    const uint32_t driver = *reinterpret_cast<const uint32_t *>(c->rbx + dl::ENTRY_DRIVER_AT);
    const uint32_t look = *reinterpret_cast<const uint32_t *>(c->rbx + dl::ENTRY_LOOK_AT);
    void *const record =
        dl::fallback([&](uint32_t packed) { return lookup(entrants, reinterpret_cast<const uint8_t *>(&packed)); },
                     [](const void *found) { return static_cast<const swofty::game::DriverCustomisationRecord *>(found)->look; });
    c->rax = reinterpret_cast<uint64_t>(record);
    if (!missing.note())
        return;
    swofty::log(
        "[session] driver look guard: driver %u of domain %u has look id %u of domain %u, which the game has no look for, "
        "so the driver of the day screen %s (further ones are not logged)",
        dl::stat_id(driver), dl::domain(driver), dl::stat_id(look), dl::domain(look),
        record ? "gets one of the game's own looks" : "gets none, as the game has no look of its own loaded");
}

guards::SiteGuard guard{
    guards::CoreSetId::driver_look,
    {
        .set = MIXIN,
        .name = "[session] driver look guard",
        .env = "SWOFTY_DRIVER_LOOK_GUARD",
        .keeps = {{LOOKUP, &lookup_at}},
        .needs = {LOOKUP, RETURN},
        .mixins = {{RETURN, SWOFTY_MIXIN_SITE, 100, (void *)&look_returned, nullptr}},
        .armed = "a driver of the day with no loaded look is shown with one of the game's own instead of crashing",
    }};

}
