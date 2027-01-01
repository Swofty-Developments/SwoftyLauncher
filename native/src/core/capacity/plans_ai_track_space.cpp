#include "core/capacity/wide_plan.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_ai_track_space.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/loader/hook_install.hpp"

#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <charconv>
#include <cstdint>
#include <cstring>

// The AI's available track space test (lanes/COMMON.md item 11). Ai_Build_BehaviourSystem makes one
// BehaviourTestAvailableTrackSpace per AI car (0x200 bytes, site_Ai_BehaviourTestAvailableTrackSpace_AllocSize) and keeps
// four float[27] tables in it, one slot per vehicle id: +0x50 and +0xbc (the space to the left and right of that car),
// +0x128 and +0x194 (the same with the second flag). Ai_BehaviourTestAvailableTrackSpace_Evaluate resets all four to 1e38
// through vtable slot 5 (Ai_BehaviourTestAvailableTrackSpace_Reset), then stores one float per table for every car in its
// two nearby-car lists at test + table + id * 4, with no bound. Vehicle id 27 lands on the next table's slot 0 and the
// last table's +0x200 past the test, and ids up to 63 run 0x90 bytes past it: heap corruption in every AI car's test
// from 28 vehicles on.
//
// The plan grows the test by an extension per table for ids 27 to VEHICLES - 1 and moves every indexed access of the
// tables onto it (ext_scaled stubs): the eight stores in Evaluate, the two reads in
// Ai_BehaviourTestOvertake_ComputeCandidateCost and the six in Ai_BehaviourTestSpaceSeeking_Evaluate. The ready hook
// zeroes each new test's extensions, and the plan's finish hooks Reset's entry to set the extension slots to 1e38 as the
// game's fill does for the stock ones, so Evaluate starts each pass with every slot reset. The test's serializer and
// deserializer (vtable slots 6 and 7) copy exactly 27 floats per table; the slots past them are not in the stream, which
// costs nothing because Evaluate recomputes every table on each call. No instance exists before the plan applies: the
// tests are made with each session's AI, and the ready hook's owner lines are the census of that.
//
// SWOFTY_CAP_AI_TRACK_SPACE=1 turns it on (off by default while it is a prototype).
// SWOFTY_CAP_AI_TRACK_SPACE_TEST_CAP=n (tests only, 1 to 26) lowers the tables' capacity to n, so a stock field runs ids
// n and up through the extension, its stubs and the reset hook. Every reader and writer of the tables is a row or the
// reset hook, so the lowered cap changes nothing the game computes; only the stream above keeps the stock slots.

namespace swofty_core::capacity::ai_track_space {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *ENV = "SWOFTY_CAP_AI_TRACK_SPACE";
constexpr const char *TEST_CAP_ENV = "SWOFTY_CAP_AI_TRACK_SPACE_TEST_CAP";
constexpr const char *RESET = "site_Ai_BehaviourTestAvailableTrackSpace_ResetEntry";

constexpr uint32_t STOCK_SIZE = 0x200;
constexpr uint32_t STOCK_SLOTS = 27;
constexpr uint32_t LEFT = 0x50, RIGHT = 0xbc, LEFT_B = 0x128, RIGHT_B = 0x194;
constexpr uint32_t NO_LIMIT = 0x7e967699;
static_assert(LEFT + STOCK_SLOTS * 4 == RIGHT && RIGHT + STOCK_SLOTS * 4 == LEFT_B && LEFT_B + STOCK_SLOTS * 4 == RIGHT_B &&
              RIGHT_B + STOCK_SLOTS * 4 == STOCK_SIZE);

constinit Extension EXTENSIONS[] = {
    {.name = "left space", .base = LEFT, .stride = 4, .cap = STOCK_SLOTS},
    {.name = "right space", .base = RIGHT, .stride = 4, .cap = STOCK_SLOTS},
    {.name = "left space b", .base = LEFT_B, .stride = 4, .cap = STOCK_SLOTS},
    {.name = "right space b", .base = RIGHT_B, .stride = 4, .cap = STOCK_SLOTS},
};

using cap::Build;
constexpr cap::FnAt EV_88[] = {{Build::kb, 0x88, "c5 fa 11 44 af 50"}, {Build::steam_1_0_145, 0x88, "c5 fa 11 44 af 50"}};
constexpr cap::FnAt EV_A4[] = {{Build::kb, 0xa4, "c5 fa 11 84 af bc 00 00 00"},
                               {Build::steam_1_0_145, 0xa4, "c5 fa 11 84 af bc 00 00 00"}};
constexpr cap::FnAt EV_C3[] = {{Build::kb, 0xc3, "c5 fa 11 84 af 28 01 00 00"},
                               {Build::steam_1_0_145, 0xc3, "c5 fa 11 84 af 28 01 00 00"}};
constexpr cap::FnAt EV_E2[] = {{Build::kb, 0xe2, "c5 fa 11 84 af 94 01 00 00"},
                               {Build::steam_1_0_145, 0xe2, "c5 fa 11 84 af 94 01 00 00"}};
constexpr cap::FnAt EV_163[] = {{Build::kb, 0x163, "c4 a1 7a 11 44 af 50"},
                                {Build::steam_1_0_145, 0x163, "c4 a1 7a 11 44 af 50"}};
constexpr cap::FnAt EV_180[] = {{Build::kb, 0x180, "c4 a1 7a 11 84 af bc 00 00 00"},
                                {Build::steam_1_0_145, 0x180, "c4 a1 7a 11 84 af bc 00 00 00"}};
constexpr cap::FnAt EV_1A0[] = {{Build::kb, 0x1a0, "c4 a1 7a 11 84 af 28 01 00 00"},
                                {Build::steam_1_0_145, 0x1a0, "c4 a1 7a 11 84 af 28 01 00 00"}};
constexpr cap::FnAt EV_1C0[] = {{Build::kb, 0x1c0, "c4 a1 7a 11 84 af 94 01 00 00"},
                                {Build::steam_1_0_145, 0x1c0, "c4 a1 7a 11 84 af 94 01 00 00"}};
constexpr cap::FnAt CC_8B[] = {{Build::kb, 0x8b, "c5 fa 10 4c 91 50"}, {Build::steam_1_0_145, 0x8b, "c5 fa 10 4c 91 50"}};
constexpr cap::FnAt CC_98[] = {{Build::kb, 0x98, "c5 fa 10 84 81 bc 00 00 00"},
                               {Build::steam_1_0_145, 0x98, "c5 fa 10 84 81 bc 00 00 00"}};
constexpr cap::FnAt SS_2D3[] = {{Build::kb, 0x2d3, "c4 01 78 2e 9c bc bc 00 00 00"},
                                {Build::steam_1_0_145, 0x2d3, "c4 01 78 2e 9c bc bc 00 00 00"}};
constexpr cap::FnAt SS_3D2[] = {{Build::kb, 0x3d2, "c4 21 78 2e a4 b9 bc 00 00 00"},
                                {Build::steam_1_0_145, 0x3d2, "c4 21 78 2e a4 b9 bc 00 00 00"}};
constexpr cap::FnAt SS_460[] = {{Build::kb, 0x460, "c4 01 7a 10 9c 95 bc 00 00 00"},
                                {Build::steam_1_0_145, 0x460, "c4 01 7a 10 9c 95 bc 00 00 00"}};
constexpr cap::FnAt SS_4AD[] = {{Build::kb, 0x4ad, "c4 01 7a 10 ac bd bc 00 00 00"},
                                {Build::steam_1_0_145, 0x4ad, "c4 01 7a 10 ac bd bc 00 00 00"}};
constexpr cap::FnAt SS_4CF[] = {{Build::kb, 0x4cf, "c4 01 7a 10 64 95 50"},
                                {Build::steam_1_0_145, 0x4cf, "c4 01 7a 10 64 95 50"}};
constexpr cap::FnAt SS_51A[] = {{Build::kb, 0x51a, "c4 01 7a 10 74 95 50"},
                                {Build::steam_1_0_145, 0x51a, "c4 01 7a 10 74 95 50"}};
static_assert(cap::fn_table_ok(EV_88) && cap::fn_table_ok(EV_A4) && cap::fn_table_ok(EV_C3) && cap::fn_table_ok(EV_E2) &&
              cap::fn_table_ok(EV_163) && cap::fn_table_ok(EV_180) && cap::fn_table_ok(EV_1A0) && cap::fn_table_ok(EV_1C0) &&
              cap::fn_table_ok(CC_8B) && cap::fn_table_ok(CC_98) && cap::fn_table_ok(SS_2D3) && cap::fn_table_ok(SS_3D2) &&
              cap::fn_table_ok(SS_460) && cap::fn_table_ok(SS_4AD) && cap::fn_table_ok(SS_4CF) && cap::fn_table_ok(SS_51A));

constexpr Accessor ACCESSORS[] = {
    {"site_Ai_BehaviourTestAvailableTrackSpace_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0x88",
     .field = Field::ext_scaled,
     .old_value = LEFT,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_88}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0xa4",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_A4}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0xc3",
     .field = Field::ext_scaled,
     .old_value = LEFT_B,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_C3}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0xe2",
     .field = Field::ext_scaled,
     .old_value = RIGHT_B,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_E2}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0x163",
     .field = Field::ext_scaled,
     .old_value = LEFT,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_163}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0x180",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_180}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0x1a0",
     .field = Field::ext_scaled,
     .old_value = LEFT_B,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_1A0}},
    {.site = "Ai_BehaviourTestAvailableTrackSpace_Evaluate+0x1c0",
     .field = Field::ext_scaled,
     .old_value = RIGHT_B,
     .fn = {"Ai_BehaviourTestAvailableTrackSpace_Evaluate", EV_1C0}},
    {.site = "Ai_BehaviourTestOvertake_ComputeCandidateCost+0x8b",
     .field = Field::ext_scaled,
     .old_value = LEFT,
     .fn = {"Ai_BehaviourTestOvertake_ComputeCandidateCost", CC_8B}},
    {.site = "Ai_BehaviourTestOvertake_ComputeCandidateCost+0x98",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestOvertake_ComputeCandidateCost", CC_98}},
    {.site = "Ai_BehaviourTestSpaceSeeking_Evaluate+0x2d3",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestSpaceSeeking_Evaluate", SS_2D3}},
    {.site = "Ai_BehaviourTestSpaceSeeking_Evaluate+0x3d2",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestSpaceSeeking_Evaluate", SS_3D2}},
    {.site = "Ai_BehaviourTestSpaceSeeking_Evaluate+0x460",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestSpaceSeeking_Evaluate", SS_460}},
    {.site = "Ai_BehaviourTestSpaceSeeking_Evaluate+0x4ad",
     .field = Field::ext_scaled,
     .old_value = RIGHT,
     .fn = {"Ai_BehaviourTestSpaceSeeking_Evaluate", SS_4AD}},
    {.site = "Ai_BehaviourTestSpaceSeeking_Evaluate+0x4cf",
     .field = Field::ext_scaled,
     .old_value = LEFT,
     .fn = {"Ai_BehaviourTestSpaceSeeking_Evaluate", SS_4CF}},
    {.site = "Ai_BehaviourTestSpaceSeeking_Evaluate+0x51a",
     .field = Field::ext_scaled,
     .old_value = LEFT,
     .fn = {"Ai_BehaviourTestSpaceSeeking_Evaluate", SS_51A}},
};

safetyhook::MidHook *reset_hook = nullptr;

void on_reset(safetyhook::Context &c)
{
    const uint64_t test = c.rcx;
    if (!test || !cap::ext::latest(plan))
        return;
    for (size_t x = 0; x < std::size(EXTENSIONS); x++) {
        auto *slot = static_cast<uint32_t *>(cap::ext::slot(plan, x, test, EXTENSIONS[x].cap));
        if (!slot)
            return;
        for (uint32_t id = EXTENSIONS[x].cap; id < VEHICLES; id++)
            *slot++ = NO_LIMIT;
    }
}

bool prepare()
{
    if (!wide_plan::asked("ai track space", ENV))
        return false;
    char value[16] = {};
    DWORD n = GetEnvironmentVariableA(TEST_CAP_ENV, value, sizeof value);
    if (!n)
        return true;
    unsigned held = 0;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), held);
    if (n >= sizeof value || r.ec != std::errc{} || r.ptr != value + n || held < 1 || held >= STOCK_SLOTS) {
        swofty::log("[cap] ai track space: %s must be 1 to %u, so the plan is refused", TEST_CAP_ENV, STOCK_SLOTS - 1);
        return false;
    }
    for (Extension &x : EXTENSIONS) {
        x.cap = held;
        x.note = "TEST ONLY, SWOFTY_CAP_AI_TRACK_SPACE_TEST_CAP";
    }
    swofty::log("[cap] ai track space: TEST ONLY: %s=%u puts ids from %u on in the extension, where the game holds %u; "
                "never set it outside a test",
                TEST_CAP_ENV, held, held, STOCK_SLOTS);
    return true;
}

bool hook_reset(uint64_t, uint64_t)
{
    uint64_t at = swofty::api->resolve(RESET);
    if (!at) {
        swofty::log("[cap] ai track space: %s does not resolve", RESET);
        return false;
    }
    auto *h = new safetyhook::MidHook;
    ::runtime::loader::Installed r = ::runtime::loader::install(*h, uintptr_t(at), RESET, on_reset);
    if (!r) {
        swofty::log("[cap] ai track space: %s", r.why.c_str());
        delete h;
        return false;
    }
    if (!cap::claim_hook(plan, RESET, at, h->original_bytes().size())) {
        (void)h->disable();
        return false;
    }
    reset_hook = h;
    swofty::log("[cap] ai track space: %s resets the extension slots of ids %u to %u", RESET, EXTENSIONS[0].cap, VEHICLES - 1);
    return true;
}

}

const Plan plan{
    .name = "ai track space",
    .owner = Owner::heap("site_Ai_BehaviourTestAvailableTrackSpace_AllocSize", STOCK_SIZE),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = hook_reset,
    .extensions = EXTENSIONS,
    .ready = "site_Ai_BehaviourTestAvailableTrackSpace_Allocated",
    .prepare = prepare,
};

}
