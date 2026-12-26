#pragma once

#include <atomic>
#include <cstdint>
#include <cstdlib>

// Which requests for graphics memory the test plugin (swofty_refuse_spare.cpp) refuses.
namespace refuse_spare {

constexpr uint64_t SPARE_BYTES = 128ull << 20;
constexpr uint32_t MOST = 20;

// How many spare blocks SWOFTY_TEST_REFUSE_SPARE_BLOCKS asks to refuse: 1 to MOST. Anything else is 0, which is off.
inline uint32_t wanted(const char *text)
{
    if (!text || *text < '1' || *text > '9')
        return 0;
    char *end;
    const unsigned long n = std::strtoul(text, &end, 10);
    return *end || n > MOST ? 0 : uint32_t(n);
}

struct Request {
    // Whether the game's pool thread ordered it as a spare. A block a resource needs is never one.
    bool spare = false;
    uint64_t bytes = 0;
};

class Refusals {
public:
    explicit constexpr Refusals(uint32_t limit = 0) : limit_(limit) {}

    void limit(uint32_t n) { limit_.store(n); }
    uint32_t limit() const { return limit_.load(); }
    uint32_t count() const { return count_.load(); }

    // Pool threads call it at the same time, each under the lock of its own pool.
    bool refuse(const Request &r)
    {
        if (!r.spare || r.bytes != SPARE_BYTES)
            return false;
        uint32_t n = count_.load();
        while (n < limit_.load())
            if (count_.compare_exchange_weak(n, n + 1))
                return true;
        return false;
    }

private:
    std::atomic<uint32_t> limit_, count_{0};
};

}
