#include "core/guards/guard.hpp"
#include "core/guards/memory.hpp"
#include "core/guards/session/race_strategy_plan_logic.hpp"
#include "core/guards/skips.hpp"
#include "core/runtime/loader/hook_install.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>
#include <cstring>

// Race strategy plan guard (re/bindings/session/Sess_RaceStrategy_ActivateSelectedPlan.json; F1_25.exe+0x368b680 on
// EA App 1.0.145, +0x369b440 on Steam 26566308).
//
// Sess_RaceStrategy_ActivateSelectedPlan picks the car's selected plan from the 2x2x2 table of plan objects at
// strategy +0x128 (ints at +0x178, +0x17c and +0x180 index it, strides 0x20, 0x10 and 0x8; each plan is {allocator,
// stints begin, stints end, capacity}) and copies its stints (0x38 bytes each) into the working vector at +0xd0. A plan
// with no stints leaves a first activation with a null working vector. The function handles that for +0x230 but then
// writes stint 0's set age (mov dword [rax+0x14],0) and, a few instructions later, its wear (vmovss [rax+0x30],xmm0)
// through the null pointer: ACCESS_VIOLATION writing 0x14 at F1_25.exe+0x368b94e on EA, about 70 ms after a race
// session's StateSession enters. It was seen with 21 and 22 car grids (21 participants against 20 session vehicles, a
// My Team career, a 22 car SWOFTY 2013 room).
//
// At the load of the working vector, when the selected plan has no stints and the working vector is null, the guard
// selects the first plan of the car that has stints, the way the game does it (the three index ints and the plan
// pointer). When none has, the plan stays empty and, at the first write, the guard sends the function to the tail that
// follows the stint 0 stores (the tail call into the tyre set selection, which already takes an empty stint list), so
// no stint is written. Every other activation runs the game's code unchanged. The first ten are logged.
//
// The sites are found by byte scan. SWOFTY_RACE_STRATEGY_PLAN_GUARD=0 turns it off.

namespace {

namespace guards = swofty_core::guards;
namespace rsp = runtime::race_strategy_plan;

const runtime::Sig S_PLAN{"site_Sess_RaceStrategy_ActivateSelectedPlan_PlanLoaded",
                          "48 8D BE C8 00 00 00 48 8B 86 D0 00 00 00 48 89 86 D8 00 00 00 49 8B 6D 08 49 3B 6D 10 0F 84",
                          0x3698ef8,
                          runtime::Sig::addr,
                          0,
                          0,
                          0};
const runtime::Sig S_WRITE{"site_Sess_RaceStrategy_ActivateSelectedPlan_FirstStintWrite",
                           "C7 40 14 00 00 00 00 0F B6 86 C4 00 00 00 48 8B 4E 10 48 8B 89 D8 00 00 00 48 8B 49 28 48 8B "
                           "04 C1",
                           0x369917e,
                           runtime::Sig::addr,
                           0,
                           0,
                           0};

alignas(16) uint64_t empty_plan[4] = {};
uintptr_t skip_to = 0;
guards::LogFirst<rsp::LOG_FIRST> notes{"substitutions"};
safetyhook::MidHook h_plan, h_write;

bool read(uint64_t address, void *out, size_t n) { return guards::read_if_readable(address, out, n, nullptr); }

bool read_plans(uint64_t strategy, rsp::Plans &plans)
{
    for (int i = 0; i < rsp::PLAN_COUNT; i++) {
        uint64_t plan = 0;
        if (!read(strategy + rsp::PLAN_TABLE + i * 8, &plan, sizeof plan))
            return false;
        if (!plan)
            continue;
        if (!read(plan + rsp::PLAN_STINTS_BEGIN, &plans.begin[i], sizeof(uint64_t)) ||
            !read(plan + rsp::PLAN_STINTS_END, &plans.end[i], sizeof(uint64_t)))
            return false;
    }
    return true;
}

void plan_loaded(safetyhook::Context &c)
{
    uint64_t working = 0, begin = 0, end = 0;
    if (!read(c.rsi + rsp::WORKING_BEGIN, &working, sizeof working))
        return;
    if (c.r13 && (!read(c.r13 + rsp::PLAN_STINTS_BEGIN, &begin, sizeof begin) ||
                  !read(c.r13 + rsp::PLAN_STINTS_END, &end, sizeof end)))
        return;
    if (!rsp::writes_null(working, begin, end))
        return;

    rsp::Selection chosen;
    uint8_t car = 0;
    read(c.rsi + rsp::SELECTED, &chosen, sizeof chosen);
    read(c.rsi + rsp::CAR_INDEX, &car, sizeof car);

    rsp::Plans plans;
    int with = 0, slot = -1;
    if (read_plans(c.rsi, plans)) {
        with = rsp::count_with_stints(plans);
        slot = rsp::first_with_stints(plans);
    }
    if (slot >= 0) {
        rsp::Selection to = rsp::selection_of(slot);
        std::memcpy(reinterpret_cast<void *>(c.rsi + rsp::SELECTED), &to, sizeof to);
        uint64_t plan = 0;
        read(c.rsi + rsp::PLAN_TABLE + slot * 8, &plan, sizeof plan);
        c.r13 = plan;
    } else if (!c.r13) {
        c.r13 = reinterpret_cast<uintptr_t>(empty_plan);
    }

    auto line = notes.note();
    if (!line)
        return;
    swofty::log("[session] race strategy plan: car %u has no stints in its selected plan %d of %d (%d have stints); %s%s",
                unsigned(car), rsp::valid(chosen) ? rsp::slot_of(chosen) : -1, rsp::PLAN_COUNT, with,
                slot >= 0 ? "its first plan with stints is activated instead" : "left empty, its stint stores are skipped",
                line.tail);
}

void first_write(safetyhook::Context &c)
{
    if (rsp::skip_write(c.rax))
        c.rip = skip_to;
}

uintptr_t find_sites(uintptr_t &plan, uintptr_t &write)
{
    plan = runtime::find(S_PLAN, "race strategy plan guard", "session");
    write = runtime::find(S_WRITE, "race strategy plan guard", "session");
    if (!plan || !write) {
        swofty::log("[session] race strategy plan guard off: needs %s%s%s, which this build does not resolve",
                    plan ? "" : S_PLAN.what, !plan && !write ? " and " : "", write ? "" : S_WRITE.what);
        return 0;
    }
    uintptr_t to = write + rsp::SKIP_FROM_WRITE;
    if (!rsp::skip_target_matches(reinterpret_cast<const uint8_t *>(to), sizeof rsp::SKIP_TARGET)) {
        swofty::log("[session] race strategy plan guard off: %s is not followed by the tail's setup", S_WRITE.what);
        return 0;
    }
    return to;
}

bool arm(safetyhook::MidHook &slot, uintptr_t at, const char *what, safetyhook::MidHookFn fn)
{
    runtime::loader::Installed r = runtime::loader::install(slot, at, what, fn);
    if (!r)
        swofty::log("[session] race strategy plan guard: %s: the hook failed: %s", what, r.error.c_str());
    return bool(r);
}

void setup()
{
    char v[16] = {};
    if (guards::env_off("SWOFTY_RACE_STRATEGY_PLAN_GUARD", v)) {
        swofty::log("[session] race strategy plan guard off (SWOFTY_RACE_STRATEGY_PLAN_GUARD=%s)", v);
        return;
    }
    uintptr_t plan = 0, write = 0;
    skip_to = find_sites(plan, write);
    if (!skip_to)
        return;
    if (arm(h_plan, plan, S_PLAN.what, plan_loaded) && arm(h_write, write, S_WRITE.what, first_write))
        swofty::log("[session] race strategy plan guard armed: a car whose selected race strategy plan has no stints "
                    "takes its first plan with stints, or none, instead of faulting");
}

}

SWOFTY_HOOK_GUARD(race_strategy_plan, "race strategy plan guard", setup)
