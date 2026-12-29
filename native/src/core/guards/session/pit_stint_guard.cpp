#include <swofty/mixin.hpp>

#include "core/guards/guard.hpp"
#include "core/guards/session/pit_stint_logic.hpp"
#include "core/guards/skips.hpp"

#include <cstdint>

// The strategy screen's handler for a change on a stint row (Hud_PitEditorVm_OnStintMessage) reads the row's
// current_tyre compound index into r13d, preset to -1, and when it differs from the stint's compound takes that
// compound's tyre list from the strategy object and reads it without a check. A row without current_tyre leaves -1,
// which reads the pointer before the lists, 0 in the report (ACCESS_VIOLATION reading 0x8, pit box under a red flag).
// The handler of the pit lap rows next to it skips -1; this one does not. At -1 core continues where the handler goes
// when the compound is unchanged: the stint is left alone and the screen recalculates and returns.
//
// SWOFTY_PIT_STRATEGY_GUARD=0 turns it off.

namespace {

constexpr const char *MIXIN = "swofty_core.dll (pit strategy stint guard)";
constexpr const char *SITE = "site_Hud_PitEditorVm_StintTyreIndex";
constexpr const char *UNCHANGED = "site_Hud_PitEditorVm_StintUnchanged";

namespace guards = swofty_core::guards;

uintptr_t unchanged = 0;
guards::LogFirst<1> skipped;

void stint_tyre(SwoftyContext *c)
{
    if (!runtime::pit_stint::no_compound(c->r13))
        return;
    c->rip = unchanged;
    if (!skipped.note())
        return;
    namespace ps = runtime::pit_stint;
    const auto *vm = reinterpret_cast<const uint8_t *>(c->rsi);
    swofty::log("[session] pit strategy guard: stint row %d of %d on the strategy screen has compound %d, so its stint is "
                "left unchanged (further skips are not logged)",
                int(static_cast<int32_t>(c->r14)),
                ps::stint_count(*reinterpret_cast<const uint64_t *>(vm + ps::STINTS_AT),
                                *reinterpret_cast<const uint64_t *>(vm + ps::STINTS_END_AT)),
                int(static_cast<int32_t>(c->r13)));
}

guards::SiteGuard guard{guards::CoreSetId::pit_stint,
                        {
                            .set = MIXIN,
                            .name = "[session] pit strategy guard",
                            .env = "SWOFTY_PIT_STRATEGY_GUARD",
                            .keeps = {{UNCHANGED, &unchanged}},
                            .needs = {SITE, UNCHANGED},
                            .mixins = {{SITE, SWOFTY_MIXIN_SITE, 100, (void *)&stint_tyre, nullptr}},
                            .armed = "a strategy stint row without a tyre compound is left unchanged instead of faulting",
                        }};

}
