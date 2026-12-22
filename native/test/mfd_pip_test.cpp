#include "core/guards/frontend/mfd_pip_guard_logic.hpp"

#include <cstdio>

namespace pip = runtime::mfd_pip;

static int failures;

#define CHECK(c, what)                                                                                                           \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL: %s\n", what);                                                                                     \
            failures++;                                                                                                          \
        }                                                                                                                        \
    } while (0)

int main()
{
    constexpr uintptr_t begin = 0x13a45380, end = begin + 6 * pip::HOLDER_BYTES;
    for (size_t page = 0; page < 6; page++)
        CHECK(!pip::past_pips(begin + page * pip::HOLDER_BYTES, end), "the game's six pages keep their pips");
    CHECK(pip::past_pips(begin + 6 * pip::HOLDER_BYTES, end), "the seventh page is past the pips");
    CHECK(pip::page_of(begin + 6 * pip::HOLDER_BYTES, end, 6) == 6, "the seventh page is page 6");
    CHECK(pip::page_of(begin + 7 * pip::HOLDER_BYTES, end, 6) == 7, "the eighth page is page 7");
    return failures ? 1 : 0;
}
