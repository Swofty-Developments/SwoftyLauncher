#pragma once
#include <atomic>
#include <cstdint>
#include <cstring>

namespace runtime::blank_element {

constexpr uint64_t EXIT_FROM_SITE = 0x28c;

constexpr uint8_t EXIT_BYTES[] = {0x48, 0x89, 0xf0, 0x48, 0x83, 0xc4, 0x48, 0x5b, 0x5d, 0x5f,
                                  0x5e, 0x41, 0x5c, 0x41, 0x5d, 0x41, 0x5e, 0x41, 0x5f, 0xc3};

inline bool is_exit(const void *bytes) { return std::memcmp(bytes, EXIT_BYTES, sizeof EXIT_BYTES) == 0; }

inline bool has_no_factory(uint64_t factory) { return factory == 0; }

inline bool has_no_element(uint64_t element) { return element == 0; }

struct Tally {
    std::atomic<uint64_t> skipped{0};

    bool first() { return skipped.fetch_add(1, std::memory_order_relaxed) == 0; }
};

}
