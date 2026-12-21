#include "core/guards/guard.hpp"
#include "core/guards/memory.hpp"
#include "core/guards/session/race_strategy_plan_logic.hpp"
#include "core/guards/skips.hpp"
#include "core/runtime/loader/hook_install.hpp"
#include "core/runtime/pages.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>
#include <cstring>

// Race strategy plan guard (F1_25.exe+0x368b680 on EA App 1.0.145, +0x369b440 on Steam 26566308; the function's
// binding is re/bindings/session/Sess_RaceStrategy_ActivateSelectedPlan.json, the three sites below are found by byte
// scan).
//
// Sess_RaceStrategy_ActivateSelectedPlan picks the car's selected plan from the 2x2x2 table of plan objects at
// strategy +0x128 (ints at +0x178, +0x17c and +0x180 index it, strides 0x20, 0x10 and 0x8; each plan is {allocator,
// stints begin, stints end, capacity}; its caller sets +0x178 to 0 or 1 and the other two to 0) and copies its stints
// (0x38 bytes each) into the working vector at +0xd0. A plan with no stints leaves a first activation with a null working
// vector. The function handles that for +0x230, but then writes stint 0's set age (mov dword [rax+0x14],0) and, after the
// tyre wear block, its wear (vmovss [rax+0x30],xmm0) through the null pointer: ACCESS_VIOLATION writing 0x14 at
// F1_25.exe+0x368b94e on EA, about 70 ms after a race session's StateSession enters. It was seen with 21 and 22 car
// grids (21 participants against 20 session vehicles, a My Team career, a 22 car SWOFTY 2013 room).
//
// At the load of the working vector, when the selected plan has no stints and the working vector is null:
//   - when the car's vehicle does not resolve (the car index at +0xc4 is not below the count of the session's vehicle
//     vector, begin and end at +0x28 and +0x30 of [[strategy+0x10]+0xd8], the vector Sess_Setup_VehicleComponents walks,
//     or its entry holds no component; the tail after the stint stores indexes that vector unchecked) the guard returns from the function as the game would, with
//     the callee-saved registers restored from its frame, so nothing reads that vehicle;
//   - otherwise it selects the first of the two plans the game selects between (+0x178 = 0 or 1, the other ints 0) that
//     has stints and points r13 at it; with none it leaves the plan empty and the two stint 0 stores are skipped, each
//     where it is (the age store continues at the next instruction, the wear store likewise), so the wear block's own
//     stores, +0x220 included, still run.
// Every other activation runs the game's code unchanged. The first ten are logged.
//
// SWOFTY_RACE_STRATEGY_PLAN_GUARD=0 turns it off.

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
const runtime::Sig S_AGE{"site_Sess_RaceStrategy_ActivateSelectedPlan_FirstStintAgeStore",
                         "C7 40 14 00 00 00 00 0F B6 86 C4 00 00 00 48 8B 4E 10 48 8B 89 D8 00 00 00 48 8B 49 28 48 8B "
                         "04 C1",
                         0x369917e,
                         runtime::Sig::addr,
                         0,
                         0,
                         0};
const runtime::Sig S_WEAR{"site_Sess_RaceStrategy_ActivateSelectedPlan_FirstStintWearStore",
                          "C5 FA 11 40 30 48 89 F1 48 89 FA 48 83 C4 28 5B 5D 5F 5E 41 5C 41 5D 41 5E 41 5F E9",
                          0x369928c,
                          runtime::Sig::addr,
                          0,
                          0,
                          0};

alignas(16) uint64_t empty_plan[4] = {};
uintptr_t age_at = 0, wear_at = 0;
guards::LogFirst<rsp::LOG_FIRST> notes{"substitutions"};
safetyhook::MidHook h_plan, h_age, h_wear;

bool read(uint64_t address, void *out, size_t n, void *ctx) { return guards::read_if_readable(address, out, n, ctx); }

bool write(uint64_t address, const void *in, size_t n, void *)
{
    if (!::runtime::pages::writable_in_region(static_cast<uintptr_t>(address), n))
        return false;
    std::memcpy(reinterpret_cast<void *>(address), in, n);
    return true;
}

rsp::Regs regs_of(const safetyhook::Context &c)
{
    return {c.rax, c.rbx, c.rbp, c.rdi, c.rsi, c.rsp, c.r12, c.r13, c.r14, c.r15, c.rip};
}

void store_regs(safetyhook::Context &c, const rsp::Regs &r)
{
    c.rax = r.rax;
    c.rbx = r.rbx;
    c.rbp = r.rbp;
    c.rdi = r.rdi;
    c.rsi = r.rsi;
    c.rsp = r.rsp;
    c.r12 = r.r12;
    c.r13 = r.r13;
    c.r14 = r.r14;
    c.r15 = r.r15;
    c.rip = r.rip;
}

const char *what_of(rsp::Action a)
{
    switch (a) {
    case rsp::Action::substituted:
        return "its first plan with stints is activated instead";
    case rsp::Action::unwound:
        return "its vehicle is not in the session, so the function returns without activating a plan";
    default:
        return "left empty, its stint stores are skipped";
    }
}

void plan_loaded(safetyhook::Context &c)
{
    rsp::Regs r = regs_of(c);
    rsp::Outcome o = rsp::on_plan_loaded(r, empty_plan, read, write, nullptr);
    if (o.action == rsp::Action::none)
        return;
    store_regs(c, r);
    auto line = notes.note();
    if (!line)
        return;
    swofty::log("[session] race strategy plan: car %u has no stints in its selected plan %d (%d of the %d selectable "
                "plans have stints); %s%s",
                unsigned(o.car), o.selected, o.with, rsp::SELECTABLE, what_of(o.action), line.tail);
}

void age_store(safetyhook::Context &c)
{
    rsp::Regs r = regs_of(c);
    if (rsp::on_stint_store(r, age_at, rsp::STINT_AGE_STORE_LEN))
        c.rip = r.rip;
}

void wear_store(safetyhook::Context &c)
{
    rsp::Regs r = regs_of(c);
    if (rsp::on_stint_store(r, wear_at, rsp::STINT_WEAR_STORE_LEN))
        c.rip = r.rip;
}

bool find_sites(uintptr_t &plan)
{
    plan = runtime::find(S_PLAN, "race strategy plan guard", "session");
    age_at = runtime::find(S_AGE, "race strategy plan guard", "session");
    wear_at = runtime::find(S_WEAR, "race strategy plan guard", "session");
    if (plan && age_at && wear_at)
        return true;
    swofty::log("[session] race strategy plan guard off: needs %s%s%s%s%s, which this build does not resolve",
                plan ? "" : S_PLAN.what, !plan && !(age_at && wear_at) ? ", " : "", age_at ? "" : S_AGE.what,
                !age_at && !wear_at ? ", " : "", wear_at ? "" : S_WEAR.what);
    return false;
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
    uintptr_t plan = 0;
    if (!find_sites(plan))
        return;
    if (arm(h_plan, plan, S_PLAN.what, plan_loaded) && arm(h_age, age_at, S_AGE.what, age_store) &&
        arm(h_wear, wear_at, S_WEAR.what, wear_store)) {
        swofty::log("[session] race strategy plan guard armed: a car whose selected race strategy plan has no stints "
                    "takes its first plan with stints, or none, instead of faulting");
        return;
    }
    h_plan = {};
    h_age = {};
    h_wear = {};
    swofty::log("[session] race strategy plan guard off: a hook failed, the ones placed are removed");
}

}

SWOFTY_HOOK_GUARD(race_strategy_plan, "race strategy plan guard", setup)
