// Host-native unit test for the small allocation pool reading (native/src/core/diagnostics/small_pool_logic.hpp): the values
// two player logs hold, the layout checks, the reads that fail, and the log line.
// Built and run by native/test/run_tests.sh small_pool.

#include "core/diagnostics/small_pool_logic.hpp"

#include <cstdio>
#include <cstring>

namespace sp = runtime::small_pool;

static int g_fail;

#define CHECK(c)                                                                                                                 \
    do {                                                                                                                         \
        if (!(c)) {                                                                                                              \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                                                              \
            g_fail++;                                                                                                            \
        }                                                                                                                        \
    } while (0)

namespace {

alignas(8) uint8_t pool[0x100];
uint64_t fail_at;

bool read(uint64_t at, void *out, size_t n)
{
    if (at == fail_at)
        return false;
    std::memcpy(out, reinterpret_cast<const void *>(uintptr_t(at)), n);
    return true;
}

uint64_t address() { return uint64_t(reinterpret_cast<uintptr_t>(pool)); }

sp::Reading reading(uint64_t base, uint64_t capacity, uint64_t committed)
{
    std::memcpy(pool + 0xc8, &base, 8);
    std::memcpy(pool + 0xd0, &capacity, 8);
    std::memcpy(pool + 0xd8, &committed, 8);
    return sp::capture(read, address());
}

}

int main()
{
    char text[192];

    sp::Reading full = reading(0x6800000, 0x40000000, 0x40000000);
    CHECK(full.verdict == sp::Verdict::ok);
    sp::line(full, "the first exhaustion", text, sizeof text);
    CHECK(!std::strcmp(text, "GLOBAL_SMALL_ALLOCS pool: 1024 of 1024 MiB committed at the first exhaustion"));

    sp::Reading fresh = reading(0x7000000, 0x40000000, 0x23a00000);
    CHECK(fresh.verdict == sp::Verdict::ok);
    sp::line(fresh, "StateLoadSession", text, sizeof text);
    CHECK(!std::strcmp(text, "GLOBAL_SMALL_ALLOCS pool: 570 of 1024 MiB committed at StateLoadSession"));

    sp::Reading other = reading(0xc2c80000c2c80000, 0x4000000040000000, 0x4000000040000000);
    CHECK(other.verdict == sp::Verdict::shape);
    sp::line(other, "x", text, sizeof text);
    CHECK(std::strstr(text, "do not look like the pool"));

    CHECK(reading(0, 0x40000000, 0).verdict == sp::Verdict::shape);
    CHECK(reading(0x7000000, 0, 0).verdict == sp::Verdict::shape);
    CHECK(reading(0x7000000, 0x40000000, 0x40000001).verdict == sp::Verdict::shape);

    fail_at = address() + 0xd8;
    CHECK(reading(0x7000000, 0x40000000, 0x23a00000).verdict == sp::Verdict::unread);
    fail_at = 0;
    CHECK(sp::capture(read, 0).verdict == sp::Verdict::unread);

    if (g_fail)
        return 1;
    std::printf("small_pool: ok\n");
    return 0;
}
