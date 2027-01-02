#include <swofty/mixin.hpp>

#include "core/guards/guard.hpp"
#include "core/guards/session/strategy_stints_logic.hpp"
#include "core/guards/skips.hpp"

#include <cstdint>

// The voice panel's strategy question (Voice_Build_CommandList) shows a row for each strategy and copies the stints
// left in it into a stack array of five without a check. A sixth entry overwrites the count behind the array, and the
// next copy writes far outside the stack frame (ACCESS_VIOLATION at F1_25.exe+0x2f7fff2 on Steam build 26566308, as
// the question about changing strategy came up). The function has two copy loops, one for each stint list of a
// strategy. At the top of both, core holds the stints still to copy at five, so a row shows the next five and the
// number of stops beside it stays the strategy's own.
//
// SWOFTY_STRATEGY_STINTS_GUARD=0 turns it off.

namespace {

constexpr const char *MIXIN = "swofty_core.dll (strategy row stint guard)";
constexpr const char *COPY = "site_Voice_StrategyStints_CopyNext";
constexpr const char *COPY_PLANNED = "site_Voice_StrategyStints_CopyNextPlanned";

namespace guards = swofty_core::guards;

guards::LogFirst<1> cut;

void stints_left(SwoftyContext *c)
{
    const uint64_t held = runtime::strategy_stints::capped(c->r12);
    if (held == c->r12)
        return;
    const uint32_t stints = static_cast<uint32_t>(c->r12);
    c->r12 = held;
    if (cut.note())
        swofty::log("[voice] strategy row guard: a strategy has %u stints left to show and its row on the voice panel "
                    "holds %u, so the later ones are left off (further cuts are not logged)",
                    stints, runtime::strategy_stints::ROW_STINTS);
}

guards::SiteGuard guard{
    guards::CoreSetId::strategy_stints,
    {
        .set = MIXIN,
        .name = "[voice] strategy row guard",
        .env = "SWOFTY_STRATEGY_STINTS_GUARD",
        .needs = {COPY, COPY_PLANNED},
        .mixins = {{COPY, SWOFTY_MIXIN_SITE, 100, (void *)&stints_left, nullptr},
                   {COPY_PLANNED, SWOFTY_MIXIN_SITE, 100, (void *)&stints_left, nullptr}},
        .armed = "a strategy with more than five stints left shows five on the voice panel instead of crashing",
    }};

}
