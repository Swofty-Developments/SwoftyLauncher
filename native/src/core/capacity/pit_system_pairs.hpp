#pragma once

#include "core/capacity/capacity.hpp"
#include "core/capacity/plans_pit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace swofty_core::capacity::pit {

// Lifetime of the appended system pairs. This prototype has no registered plan or game hook. A future caller must
// obtain the grown owner extent from its allocator-ready site and validate the native allocator before passing it in.
inline constexpr size_t STATE_SIZE = 0x28;
inline constexpr size_t STATE_ALIGNMENT = 0x10;
inline constexpr size_t EXTRA_PAIRS = VEHICLES - STOCK_VEHICLES;
inline constexpr size_t SYSTEM_PAIRS_END = SYSTEM_SIZE + EXTRA_PAIRS * PAIR;

struct SystemPair {
    void *allocator = nullptr;
    void *state = nullptr;
};

static_assert(sizeof(SystemPair) == PAIR && offsetof(SystemPair, state) == 8);
static_assert(SYSTEM_PAIRS_OLD + STOCK_VEHICLES * PAIR == SYSTEM_GARAGE_OLD);
static_assert(SYSTEM_PAIRS_END == 0x570 && SYSTEM_SIZE % alignof(SystemPair) == 0);

struct PairAllocator {
    void *instance = nullptr;
    void *(*allocate)(void *instance, size_t size, size_t alignment) = nullptr;
    void (*release)(void *instance, void *state) = nullptr;
    bool (*writable)(void *address, size_t size) = nullptr;
};

inline bool system_tail(std::span<std::byte> owner, const PairAllocator &allocator)
{
    const auto start = reinterpret_cast<uintptr_t>(owner.data());
    return start && start % alignof(SystemPair) == 0 && owner.size() == SYSTEM_PAIRS_END &&
           start <= UINTPTR_MAX - owner.size() && allocator.instance && allocator.release && allocator.writable &&
           allocator.writable(owner.data() + SYSTEM_SIZE, EXTRA_PAIRS * PAIR);
}

inline size_t system_pair_offset(uint32_t id)
{
    return id >= STOCK_VEHICLES && id < VEHICLES ? SYSTEM_SIZE + (id - STOCK_VEHICLES) * PAIR : 0;
}

inline SystemPair read_system_pair(std::span<const std::byte> owner, size_t offset)
{
    SystemPair pair;
    std::memcpy(&pair, owner.data() + offset, sizeof pair);
    return pair;
}

inline void write_system_pair(std::span<std::byte> owner, size_t offset, const SystemPair &pair)
{
    std::memcpy(owner.data() + offset, &pair, sizeof pair);
}

inline void default_car_state(void *state)
{
    // Game_PitLane_Ctor 0x1434c72f0 (loop ending at +0x218). Copy the observed initializers, preserving the bytes
    // that the native constructor leaves unspecified.
    auto *bytes = static_cast<std::byte *>(state);
    constexpr uint64_t grip_status = 0x000000013f800000, timer = 0xbf80000000000000, end = 0;
    constexpr uint32_t flags = 0;
    constexpr uint16_t mode = 1;
    constexpr uint8_t active = 1;
    std::memcpy(bytes, &grip_status, sizeof grip_status);
    std::memcpy(bytes + 0x08, &active, sizeof active);
    std::memcpy(bytes + 0x0c, &flags, sizeof flags);
    std::memcpy(bytes + 0x10, &mode, sizeof mode);
    std::memcpy(bytes + 0x14, &timer, sizeof timer);
    std::memcpy(bytes + 0x20, &end, sizeof end);
}

inline bool new_state_address(std::span<const std::byte> owner, void *state)
{
    const auto start = reinterpret_cast<uintptr_t>(owner.data());
    const auto address = reinterpret_cast<uintptr_t>(state);
    if (!address || address % STATE_ALIGNMENT != 0 || address > UINTPTR_MAX - STATE_SIZE || start > UINTPTR_MAX - owner.size())
        return false;
    return address + STATE_SIZE <= start || address >= start + owner.size();
}

inline bool overlaps_state(std::span<void *const> states, void *state)
{
    const auto start = reinterpret_cast<uintptr_t>(state);
    for (void *other : states) {
        const auto other_start = reinterpret_cast<uintptr_t>(other);
        if (start < other_start + STATE_SIZE && other_start < start + STATE_SIZE)
            return true;
    }
    return false;
}

inline void release_new_states(const PairAllocator &allocator, std::span<void *const> states)
{
    for (auto i = states.rbegin(); i != states.rend(); ++i)
        allocator.release(allocator.instance, *i);
}

inline bool initialize_system_pairs(std::span<std::byte> owner, const PairAllocator &allocator)
{
    if (!allocator.allocate || !system_tail(owner, allocator))
        return false;
    for (uint32_t id = STOCK_VEHICLES; id < VEHICLES; ++id) {
        SystemPair pair = read_system_pair(owner, system_pair_offset(id));
        if (pair.allocator || pair.state)
            return false;
    }
    std::array<void *, EXTRA_PAIRS> allocated{};
    for (size_t i = 0; i < allocated.size(); ++i) {
        void *state = allocator.allocate(allocator.instance, STATE_SIZE, STATE_ALIGNMENT);
        const auto prior = std::span{allocated}.first(i);
        if (!new_state_address(owner, state) || overlaps_state(prior, state)) {
            // A malformed return might point inside another object. Roll back only the known acquisitions.
            release_new_states(allocator, prior);
            return false;
        }
        allocated[i] = state;
        if (!allocator.writable(state, STATE_SIZE)) {
            release_new_states(allocator, std::span{allocated}.first(i + 1));
            return false;
        }
    }
    for (size_t i = 0; i < allocated.size(); ++i) {
        default_car_state(allocated[i]);
        write_system_pair(owner, SYSTEM_SIZE + i * PAIR, {allocator.instance, allocated[i]});
    }
    return true;
}

inline bool release_system_pairs(std::span<std::byte> owner, const PairAllocator &allocator)
{
    if (!system_tail(owner, allocator))
        return false;
    std::array<void *, EXTRA_PAIRS> allocated{};
    size_t count = 0;
    for (uint32_t id = STOCK_VEHICLES; id < VEHICLES; ++id) {
        SystemPair pair = read_system_pair(owner, system_pair_offset(id));
        if (!pair.allocator && !pair.state)
            continue;
        if (pair.allocator != allocator.instance || !new_state_address(owner, pair.state) ||
            !allocator.writable(pair.state, STATE_SIZE) || overlaps_state(std::span{allocated}.first(count), pair.state))
            return false;
        allocated[count++] = pair.state;
    }
    if (count == 0)
        return true;
    if (count != allocated.size())
        return false;

    // Match Game_PitLaneSystem_Release 0x1434e6ad0, highest ID first. Consume ownership before calling the allocator.
    for (uint32_t id = VEHICLES; id-- > STOCK_VEHICLES;) {
        write_system_pair(owner, system_pair_offset(id), {});
        allocator.release(allocator.instance, allocated[id - STOCK_VEHICLES]);
    }
    return true;
}

}
