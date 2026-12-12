#pragma once

#include "core/capacity/capacity.hpp"
#include "core/capacity/plans_pit.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

namespace swofty_core::capacity::pit {

// Lifetime of the appended system pairs. The caller must establish the grown owner extent at its allocator return
// and use the allocator recorded on the stock states after the native constructor.
// Game_PitLane_Ctor asks the pit lane's allocator (vtable +0x18) for 0x28 bytes aligned to 0x10, but the allocator does
// not keep the alignment: two calls in a row returned a 16-aligned state and then one 8 bytes past a 16-byte line (0x28
// bytes on). The states hold only scalar fields (the ctor's stores, default_car_state), so a state needs 8-byte alignment;
// a return below that is refused.
inline constexpr size_t STATE_SIZE = 0x28;
inline constexpr size_t STATE_ALIGNMENT = 0x10;
inline constexpr size_t STATE_MIN_ALIGNMENT = alignof(uint64_t);
inline constexpr size_t EXTRA_PAIRS = VEHICLES - STOCK_VEHICLES;
inline constexpr size_t SYSTEM_PAIRS_END = SYSTEM_SIZE + EXTRA_PAIRS * PAIR;
// The pit lane state count walks (Game_PitLane_UpdateLimitZones and Game_PitLaneSystem_VSlot31) step a pointer to the
// pair's car state, 8 bytes into each pair.
inline constexpr uint32_t SYSTEM_PAIR_WALK = 8;
inline constexpr Extension SYSTEM_PAIR_EXTENSION{
    .name = "pit system per-car pairs",
    .base = SYSTEM_PAIRS_OLD,
    .stride = PAIR,
    .cap = STOCK_VEHICLES,
    .step_at = SYSTEM_PAIR_WALK,
};

struct SystemPair {
    void *allocator = nullptr;
    void *state = nullptr;
};

static_assert(sizeof(SystemPair) == PAIR && offsetof(SystemPair, state) == 8);
static_assert(SYSTEM_PAIRS_OLD + STOCK_VEHICLES * PAIR == SYSTEM_GARAGE_OLD);
static_assert(SYSTEM_PAIRS_END == 0x570 && SYSTEM_SIZE % alignof(SystemPair) == 0);

// Why initialize_system_pairs or SystemPairLifetime::constructed made no states: the step that refused, the vehicle
// it was at and the pointer it saw there.
enum class PairFailure : uint8_t { none, not_ready, tail, occupied, allocation, overlap, unwritable };

struct PairFault {
    PairFailure what = PairFailure::none;
    uint32_t id = 0;
    const void *value = nullptr;
};

inline const char *failure_text(PairFailure f)
{
    switch (f) {
    case PairFailure::none:
        return "no failure";
    case PairFailure::not_ready:
        return "the system was not the one its allocation hook saw";
    case PairFailure::tail:
        return "the grown tail is not writable or the allocator is missing";
    case PairFailure::occupied:
        return "an extension pair was not empty";
    case PairFailure::allocation:
        return "the allocator returned no fresh 8-aligned state";
    case PairFailure::overlap:
        return "the allocator returned a state that overlaps another";
    case PairFailure::unwritable:
        return "a new state is not writable";
    }
    return "?";
}

inline bool pair_fail(PairFault *fault, PairFailure what, uint32_t id = 0, const void *value = nullptr)
{
    if (fault)
        *fault = {what, id, value};
    return false;
}

struct PairAllocator {
    void *instance = nullptr;
    void *(*allocate)(void *instance, size_t size, size_t alignment) = nullptr;
    void (*release)(void *instance, void *state) = nullptr;
    bool (*writable)(void *address, size_t size) = nullptr;
};

inline bool system_owner_extent(std::span<const std::byte> owner)
{
    const auto start = reinterpret_cast<uintptr_t>(owner.data());
    return start && start % alignof(SystemPair) == 0 && owner.size() >= SYSTEM_PAIRS_END &&
           start <= UINTPTR_MAX - owner.size();
}

inline bool system_tail(std::span<std::byte> owner, const PairAllocator &allocator)
{
    return system_owner_extent(owner) && allocator.instance && allocator.release && allocator.writable &&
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

inline void *stock_pair_allocator(std::span<const std::byte> owner)
{
    if (!system_owner_extent(owner))
        return nullptr;
    void *allocator = read_system_pair(owner, SYSTEM_PAIRS_OLD).allocator;
    if (!allocator)
        return nullptr;
    for (uint32_t id = 0; id < STOCK_VEHICLES; ++id) {
        const auto pair = read_system_pair(owner, SYSTEM_PAIRS_OLD + id * PAIR);
        if (pair.allocator != allocator || !pair.state)
            return nullptr;
    }
    return allocator;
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
    if (!address || address % STATE_MIN_ALIGNMENT != 0 || address > UINTPTR_MAX - STATE_SIZE ||
        start > UINTPTR_MAX - owner.size())
        return false;
    return address + STATE_SIZE <= start || address >= start + owner.size();
}

inline bool disjoint_return(std::span<const std::byte> owner, void *state)
{
    const auto start = reinterpret_cast<uintptr_t>(owner.data());
    const auto address = reinterpret_cast<uintptr_t>(state);
    if (!address || address > UINTPTR_MAX - STATE_SIZE || start > UINTPTR_MAX - owner.size())
        return false;
    return address + STATE_SIZE <= start || address >= start + owner.size();
}

inline size_t stock_states_aligned(std::span<const std::byte> owner, size_t alignment)
{
    size_t n = 0;
    for (size_t id = 0; id < STOCK_VEHICLES; ++id)
        n += reinterpret_cast<uintptr_t>(read_system_pair(owner, SYSTEM_PAIRS_OLD + id * PAIR).state) % alignment == 0;
    return n;
}

inline bool states_overlap(const void *first, const void *second)
{
    if (!first || !second)
        return false;
    const auto a = reinterpret_cast<uintptr_t>(first), b = reinterpret_cast<uintptr_t>(second);
    return (a < b ? b - a : a - b) < STATE_SIZE;
}

inline bool overlaps_state(std::span<void *const> states, const void *state)
{
    for (const void *other : states)
        if (states_overlap(other, state))
            return true;
    return false;
}

inline bool overlaps_stock_state(std::span<const std::byte> owner, const void *state)
{
    for (size_t id = 0; id < STOCK_VEHICLES; ++id) {
        const auto stock = read_system_pair(owner, SYSTEM_PAIRS_OLD + id * PAIR);
        if (states_overlap(stock.state, state))
            return true;
    }
    return false;
}

inline void release_new_states(const PairAllocator &allocator, std::span<void *const> states)
{
    for (auto i = states.rbegin(); i != states.rend(); ++i)
        allocator.release(allocator.instance, *i);
}

inline bool initialize_system_pairs(std::span<std::byte> owner, const PairAllocator &allocator, PairFault *fault = nullptr)
{
    if (!allocator.allocate || !system_tail(owner, allocator))
        return pair_fail(fault, PairFailure::tail, 0, allocator.instance);
    for (uint32_t id = STOCK_VEHICLES; id < VEHICLES; ++id) {
        SystemPair pair = read_system_pair(owner, system_pair_offset(id));
        if (pair.allocator || pair.state)
            return pair_fail(fault, PairFailure::occupied, id, pair.state ? pair.state : pair.allocator);
    }
    std::array<void *, EXTRA_PAIRS> allocated{};
    for (size_t i = 0; i < allocated.size(); ++i) {
        void *state = allocator.allocate(allocator.instance, STATE_SIZE, STATE_ALIGNMENT);
        const auto prior = std::span{allocated}.first(i);
        const auto id = uint32_t(STOCK_VEHICLES + i);
        if (!new_state_address(owner, state) || overlaps_stock_state(owner, state) || overlaps_state(prior, state)) {
            // A malformed return may belong to stock or duplicate a prior acquisition. Free only proven new states, and a
            // misaligned return only when it lies clear of the owner, the stock states and the states made before it.
            if (disjoint_return(owner, state) && !overlaps_stock_state(owner, state) && !overlaps_state(prior, state))
                allocator.release(allocator.instance, state);
            release_new_states(allocator, prior);
            return pair_fail(fault, new_state_address(owner, state) ? PairFailure::overlap : PairFailure::allocation, id, state);
        }
        allocated[i] = state;
        if (!allocator.writable(state, STATE_SIZE)) {
            release_new_states(allocator, std::span{allocated}.first(i + 1));
            return pair_fail(fault, PairFailure::unwritable, id, state);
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
            overlaps_stock_state(owner, pair.state) || !allocator.writable(pair.state, STATE_SIZE) ||
            overlaps_state(std::span{allocated}.first(count), pair.state))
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


// A future ordinary allocator-ready caller provides the proven extent and saves this proof until native release.
// Keep the lifetime slot alive across address reuse. Calls must run on the native owner's serialized lifecycle path.
class SystemPairLifetime;

struct SystemPairOwnerProof {
    const SystemPairLifetime *issuer = nullptr;
    const void *owner = nullptr;
    uint64_t generation = 0;

    bool operator==(const SystemPairOwnerProof &) const = default;
};

class SystemPairLifetime {
public:
    SystemPairLifetime() = default;
    SystemPairLifetime(const SystemPairLifetime &) = delete;
    SystemPairLifetime &operator=(const SystemPairLifetime &) = delete;

    SystemPairOwnerProof ready(std::span<std::byte> owner)
    {
        if (phase_ != Phase::empty || generation_ == UINT64_MAX || !system_owner_extent(owner))
            return {};
        owner_ = owner;
        ++generation_;
        phase_ = Phase::ready;
        return {this, owner.data(), generation_};
    }

    bool constructed(const SystemPairOwnerProof &proof, const void *native_result, const PairAllocator &allocator,
                     PairFault *fault = nullptr)
    {
        if (phase_ != Phase::ready || !matches(proof) || native_result != owner_.data())
            return pair_fail(fault, PairFailure::not_ready, 0, native_result);
        phase_ = Phase::changing;
        if (!initialize_system_pairs(owner_, allocator, fault)) {
            phase_ = Phase::ready;
            return false;
        }
        allocator_ = allocator;
        for (size_t i = 0; i < states_.size(); ++i)
            states_[i] = read_system_pair(owner_, SYSTEM_SIZE + i * PAIR).state;
        phase_ = Phase::live;
        return true;
    }

    void *state(const SystemPairOwnerProof &proof, uint32_t id) const
    {
        const size_t offset = system_pair_offset(id);
        if (phase_ != Phase::live || !matches(proof) || !offset || !system_tail(owner_, allocator_))
            return nullptr;
        const auto pair = read_system_pair(owner_, offset);
        if (pair.allocator != allocator_.instance || pair.state != states_[id - STOCK_VEHICLES] ||
            !allocator_.writable(pair.state, STATE_SIZE))
            return nullptr;
        return pair.state;
    }

    bool release(const SystemPairOwnerProof &proof)
    {
        if (!matches(proof) || (phase_ != Phase::ready && phase_ != Phase::live))
            return false;
        if (phase_ == Phase::live) {
            if (!system_tail(owner_, allocator_))
                return false;
            for (size_t i = 0; i < states_.size(); ++i) {
                const auto pair = read_system_pair(owner_, SYSTEM_SIZE + i * PAIR);
                if (pair.allocator != allocator_.instance || pair.state != states_[i])
                    return false;
            }
            phase_ = Phase::changing;
            if (!release_system_pairs(owner_, allocator_)) {
                phase_ = Phase::live;
                return false;
            }
            states_.fill(nullptr);
            allocator_ = {};
        }
        phase_ = Phase::empty;
        owner_ = {};
        return true;
    }

private:
    enum class Phase { empty, ready, changing, live };

    bool matches(const SystemPairOwnerProof &proof) const
    {
        return proof.owner && proof == SystemPairOwnerProof{this, owner_.data(), generation_};
    }

    std::span<std::byte> owner_;
    PairAllocator allocator_;
    std::array<void *, EXTRA_PAIRS> states_{};
    uint64_t generation_ = 0;
    Phase phase_ = Phase::empty;
};

}
