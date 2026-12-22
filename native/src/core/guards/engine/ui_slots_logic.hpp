#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace runtime::ui_slots {

constexpr uint32_t LAST_INDEX = 0xffff;
constexpr uintptr_t HOOK_AT = 3, EXIT_AT = 0x2d;
constexpr uintptr_t NODE_CHILDREN = 0x178, NODE_SLOT = 0x1a8;
constexpr uintptr_t LIST_BEGIN = 0x8, LIST_END = 0x10, SLOT_CHILD_COUNT = 9;

struct Tally {
    static constexpr uint64_t FIRST = 3, EVERY = 600;
    std::atomic<uint64_t> stopped{0};

    bool hit(uint64_t &n)
    {
        n = stopped.fetch_add(1, std::memory_order_relaxed) + 1;
        return n <= FIRST || n % EVERY == 0;
    }
};

inline bool fits(uint32_t index) { return index <= LAST_INDEX; }

inline size_t unslot(uintptr_t node)
{
    *reinterpret_cast<uintptr_t *>(node + NODE_SLOT) = 0;
    size_t nodes = 1;
    uintptr_t list = *reinterpret_cast<const uintptr_t *>(node + NODE_CHILDREN);
    if (!list)
        return nodes;
    auto child = *reinterpret_cast<const uintptr_t *const *>(list + LIST_BEGIN);
    auto end = *reinterpret_cast<const uintptr_t *const *>(list + LIST_END);
    for (; child != end; ++child)
        nodes += unslot(*child);
    return nodes;
}

inline size_t drop(const uintptr_t *child, const uintptr_t *end, uint8_t *slot, uint32_t kept)
{
    slot[SLOT_CHILD_COUNT] = static_cast<uint8_t>(kept);
    size_t nodes = 0;
    for (; child != end; ++child)
        nodes += unslot(*child);
    return nodes;
}

}
