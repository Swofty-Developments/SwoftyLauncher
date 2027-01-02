// Host-native unit test for the core's driver of the day look guard
// (native/src/core/guards/session/driver_look_logic.hpp). Built and run by native/test/run_tests.sh driver_look.

#include "core/guards/session/driver_look_logic.hpp"

#include <cstdio>
#include <map>

namespace dl = runtime::driver_look;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

struct Record {
    uint32_t look;
};

static const Record *pick(const std::map<uint32_t, Record> &loaded)
{
    return dl::fallback(
        [&](uint32_t packed) -> const Record * {
            const auto found = loaded.find(packed);
            return found == loaded.end() ? nullptr : &found->second;
        },
        [](const Record *record) { return record->look; });
}

int main()
{
    expect(dl::stat_id(0x3fff0000) == dl::NO_ID && dl::domain(0x3fff0000) == 0, "the packed 'none' look is split");
    expect(dl::stat_id(0x01450002) == 325 && dl::domain(0x01450002) == 2, "a packed look is split");

    std::map<uint32_t, Record> loaded;
    expect(!pick(loaded), "nothing loaded gives no fallback");

    loaded[0x00030001] = {0x00030001};
    expect(!pick(loaded), "a look of another domain is not taken");

    loaded[0x00070000] = {0x00070000};
    loaded[0x00090000] = {0x00090000};
    expect(pick(loaded) == &loaded[0x00070000], "the first loaded preloaded look is taken");

    loaded[0x00020000] = {0x3fff0000};
    expect(pick(loaded) == &loaded[0x00070000], "a record whose own look is 'none' is passed over");

    loaded[0x00010000] = {0x01000000};
    expect(pick(loaded) == &loaded[0x00070000], "a record whose own look does not resolve is passed over");
    return failed ? 1 : 0;
}
