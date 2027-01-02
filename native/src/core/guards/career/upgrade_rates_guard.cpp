#include "core/guards/career/upgrade_rates_logic.hpp"
#include "core/guards/guard.hpp"
#include "core/runtime/loader/hook_install.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>
#include <string>

// Upgrade part rates guard (re/bindings/game/site_Game_EngineMgmt_ApplyUpgradeScaledPartRates_RateStore.json).
//
// Game_EngineMgmt_ApplyUpgradeScaledPartRates runs as a career loads. For every car's parts record it writes the two
// wear rates into each of the seven parts at +0x3c/+0x40, without checking the part: a record with no part in a slot
// is an ACCESS_VIOLATION writing 0x3c (F1_25.exe+0x11d4798 on Steam build 26566308, loading a modded 2006 career).
//
// A null part resumes past both stores, at the loop's step to the next slot. Nothing else is written: the part stays
// null and the save is not touched. Each car and slot is logged once.
//
// SWOFTY_UPGRADE_RATES_GUARD=0 turns it off.

namespace {

namespace guards = swofty_core::guards;
namespace mem = swofty::mem;
namespace ur = runtime::upgrade_rates;

const runtime::Sig S_RATE_STORE{"site_Game_EngineMgmt_ApplyUpgradeScaledPartRates_RateStore",
                                "48 8B 07 C5 FA 11 40 3C C5 FA 11 48 40",
                                0x11d4158,
                                runtime::Sig::addr,
                                0,
                                3,
                                0};

uintptr_t resume_at = 0;
ur::Seen seen;
safetyhook::MidHook h_store;

std::string data_group()
{
    char group[128] = {};
    const SwoftyCareerContent *t = runtime::career_content_table();
    return t && t->data_group && t->data_group(nullptr, group, sizeof group) == SWOFTY_ASSET_OK ? group : "";
}

void rate_store(safetyhook::Context &c)
{
    if (!ur::skips(c.rax))
        return;
    c.rip = resume_at;
    uint32_t driver = 0, team = 0;
    mem::read(static_cast<uintptr_t>(c.r12), driver);
    mem::read(static_cast<uintptr_t>(c.r12 + 4), team);
    const uint32_t slot = static_cast<uint32_t>(c.r14);
    if (seen.first(driver, slot))
        swofty::log("[career] %s", ur::skipped(driver, team, slot, data_group()).c_str());
}

void setup()
{
    char v[16] = {};
    if (guards::env_off("SWOFTY_UPGRADE_RATES_GUARD", v)) {
        swofty::log("[career] upgrade part rates guard off (SWOFTY_UPGRADE_RATES_GUARD=%s)", v);
        return;
    }
    uintptr_t at = runtime::find(S_RATE_STORE, "career", "career");
    if (!at)
        return;
    resume_at = at + ur::RESUME;
    runtime::loader::Installed r = runtime::loader::install(h_store, at, S_RATE_STORE.what, rate_store);
    if (!r) {
        swofty::log("[career] upgrade part rates guard: the hook failed: %s", r.error.c_str());
        return;
    }
    swofty::log("[career] upgrade part rates guard armed: a car with no part in a slot keeps that part's wear rates unset "
                "instead of faulting");
}

}

SWOFTY_HOOK_GUARD(upgrade_part_rates, "upgrade part rates guard", setup)
