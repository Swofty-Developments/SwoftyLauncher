#include "core/guards/session/replay_list_logic.hpp"

#include <cstdio>
#include <vector>

namespace rl = runtime::replay_list;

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

static std::vector<uint8_t> code_of(const char *pattern)
{
    std::vector<uint8_t> code;
    for (size_t i = 0; i < rl::length(pattern); i++)
        code.push_back(pattern[3 * i] == '?' ? 0xa5 : uint8_t(rl::hex(pattern[3 * i]) << 4 | rl::hex(pattern[3 * i + 1])));
    code.resize(rl::LONGEST, 0xcc);
    return code;
}

int main()
{
    for (int i = 0; i < rl::SHAPE_COUNT; i++) {
        CHECK(rl::length(rl::SHAPES[i].read) <= rl::LONGEST, "a shape's bytes fit what is read of a function");
        std::vector<uint8_t> code = code_of(rl::SHAPES[i].read);
        CHECK(rl::shape_of(code.data(), code.size()) == i, "each read is known by its own bytes only");
        code[rl::length(rl::SHAPES[i].read) - 1] ^= 1;
        CHECK(rl::shape_of(code.data(), code.size()) == -1, "one other byte is another function");
        CHECK(rl::shape_of(code_of(rl::SHAPES[i].read).data(), rl::length(rl::SHAPES[i].read) - 1) == -1,
              "a function cut short is not known");
    }

    CHECK(rl::items(0, 0) == 0 && rl::items(0, 0x40) == 0 && rl::items(0x1000, 0x1000) == 0 && rl::items(0x1000, 0xff8) == 0,
          "a list never made, empty or out of order has no items");
    CHECK(rl::items(0x1000, 0x1018) == 3, "items are the list's pointers");
    CHECK(rl::overruns(20, 3, 0) && rl::overruns(20, 3, 2), "more records than items are not applied");
    CHECK(!rl::overruns(20, 3, 3) && !rl::overruns(20, 3, 22) && !rl::overruns(8, 0, 0), "records the list holds are applied");
    CHECK(rl::overruns(20, ~uint64_t(0), 22), "a damaged count is not applied");
    CHECK(!rl::overruns(0, 3, 0) && !rl::overruns(7, 3, 0), "a state without a count is left to the game");

    rl::Known known;
    CHECK(known.find(0x145701000) == rl::Known::UNSEEN, "a class is unseen at first");
    known.add(0x145701000, 0);
    known.add(0x145703000, -1);
    known.add(0x145703000, -1);
    CHECK(known.find(0x145701000) == 0 && known.find(0x145703000) == -1, "a class is remembered with its shape or as none");
    CHECK(known.find(0x145705000) == rl::Known::UNSEEN, "a class in the same place is told apart");
    for (uintptr_t i = 0; i < 600; i++)
        known.add(0x145800000 + i * 16, 1);
    CHECK(known.find(0x145701000) == 0 && known.find(0x145900000) == rl::Known::UNSEEN, "a full table forgets nothing and ends");

    CHECK(rl::line("VehicleResetToPitLineSystem", 3, 0) ==
              "[replay] VehicleResetToPitLineSystem: the replay holds 3 record(s) and this session has 0 item(s) for them; the "
              "state is not applied and it keeps its current one",
          "the line names the recordable and both counts");
    CHECK(rl::line("", 3, 0).find("[replay] ?: ") == 0, "an unnamed recordable reads as ?");
    return failures ? 1 : 0;
}
