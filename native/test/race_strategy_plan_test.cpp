#include "core/guards/session/race_strategy_plan_logic.hpp"

#include <cstdio>

static int failures;

#define CHECK(cond, msg)                                                                                                         \
    do {                                                                                                                         \
        if (cond) {                                                                                                              \
            printf("ok  : %s\n", msg);                                                                                           \
        } else {                                                                                                                 \
            printf("FAIL: %s\n", msg);                                                                                           \
            failures++;                                                                                                          \
        }                                                                                                                        \
    } while (0)

int main()
{
    namespace rsp = runtime::race_strategy_plan;

    rsp::Plans plans;
    CHECK(rsp::first_with_stints(plans) == -1, "no plan with stints finds none");
    CHECK(rsp::count_with_stints(plans) == 0, "no plan with stints counts none");

    plans.begin[5] = 0x1000;
    plans.end[5] = 0x1038;
    CHECK(rsp::first_with_stints(plans) == 5, "the only plan with stints is found");
    plans.begin[3] = 0x2000;
    plans.end[3] = 0x2070;
    CHECK(rsp::first_with_stints(plans) == 3, "the first plan with stints wins");
    CHECK(rsp::count_with_stints(plans) == 2, "every plan with stints is counted");
    CHECK(!rsp::has_stints(plans, 4), "a plan whose begin and end match has none");

    for (int slot = 0; slot < rsp::PLAN_COUNT; slot++) {
        rsp::Selection s = rsp::selection_of(slot);
        CHECK(rsp::valid(s) && rsp::slot_of(s) == slot, "a slot round-trips through the three index ints");
    }
    rsp::Selection s5 = rsp::selection_of(5);
    CHECK(s5.a == 1 && s5.b == 0 && s5.c == 1, "slot 5 is a 1, b 0, c 1 (offsets 0x20 + 0x8 from the table)");
    CHECK(rsp::slot_of({1, 0, 1}) * 8 == 0x28, "the slot's table offset matches the game's shl 5, 4 and 3");
    CHECK(!rsp::valid({2, 0, 0}) && !rsp::valid({0, -1, 0}), "an index outside 0 to 1 is not a slot");

    CHECK(rsp::writes_null(0, 0, 0), "a null working vector and an empty plan fault");
    CHECK(rsp::writes_null(0, 0x1000, 0x1000), "an empty plan with allocated stints pointers faults");
    CHECK(!rsp::writes_null(0x5000, 0x1000, 0x1000), "a working vector the game already holds does not fault");
    CHECK(!rsp::writes_null(0, 0x1000, 0x1038), "a plan with stints fills the working vector");
    CHECK(rsp::skip_write(0) && !rsp::skip_write(0x5000), "the first write is skipped only through a null vector");

    uint8_t code[8] = {0x48, 0x89, 0xf1, 0x48, 0x89, 0xfa, 0x48, 0x83};
    CHECK(rsp::skip_target_matches(code, sizeof code), "the tail's setup is recognised");
    code[4] = 0;
    CHECK(!rsp::skip_target_matches(code, sizeof code), "other code is not");
    CHECK(!rsp::skip_target_matches(code, 3), "a cut off tail is not");

    printf("%s\n", failures ? "FAILED" : "all passed");
    return failures ? 1 : 0;
}
