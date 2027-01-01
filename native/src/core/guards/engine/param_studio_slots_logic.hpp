#pragma once

#include "core/capacity/capacity.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

// The parameter studio slot plan's arithmetic (param_studio_slots_guard.cpp), with no game or Windows calls so the
// host test runs it.
//
// The ParameterStudioSystem keeps one 0x290-byte vehicle slot per car id at +0xa0, 32 of them, then a 0x10-byte tail
// (+0x52a0..+0x52b0) that .data1 code reads and writes in place. The plan grows the allocation by the slots of ids 32
// to VEHICLES - 1 and puts them after the tail, so the slot of an id past 31 sits 0x10 bytes after where the game's
// stride would put it. Every .xtls instruction that turns an id into a slot offset (id * 0x290) takes slot_offset()
// instead, and the two walks over the 32 slots continue over the added ones.
namespace runtime::param_studio_slots {

constexpr uint32_t GAME_SLOTS = 32;
constexpr uint32_t SLOTS = swofty_core::capacity::VEHICLES;
constexpr uint32_t SLOT_SIZE = 0x290;
constexpr uint32_t FIRST_SLOT = 0xa0;
constexpr uint32_t GAME_SIZE = 0x52b0;
constexpr uint32_t BLOCK = GAME_SIZE;
constexpr uint32_t GROWN_SIZE = GAME_SIZE + (SLOTS - GAME_SLOTS) * SLOT_SIZE;
constexpr uint32_t SHIFT = BLOCK - (FIRST_SLOT + GAME_SLOTS * SLOT_SIZE);
static_assert(SHIFT == 0x10, "the added slots start right after the 0x10-byte tail");
static_assert(SLOTS > GAME_SLOTS && SLOTS <= 0x100, "car ids are bytes");

// The offset the game adds to the system and a field's displacement for this id's slot (its id * 0x290 on a stock
// system). An id past the grown slots, or past 31 on a system that was not grown, has no slot.
constexpr bool has_slot(uint32_t id, bool grown) { return id < (grown ? SLOTS : GAME_SLOTS); }
constexpr bool runs(uint32_t id, uint64_t position) { return id < GAME_SLOTS && position < GAME_SLOTS; }
constexpr uint64_t slot_offset(uint32_t id) { return uint64_t(id) * SLOT_SIZE + (id >= GAME_SLOTS ? SHIFT : 0); }

// The ID bound of the brake lights' slot writes (`cmp id, 0x1f; ja skip`) once raised.
constexpr uint8_t ID_BOUND = uint8_t(SLOTS - 1);

constexpr uint32_t slots_for(bool grown) { return grown ? SLOTS : GAME_SLOTS; }
constexpr uint8_t id_bound(bool grown) { return uint8_t(slots_for(grown) - 1); }

// The offset an `imul r, id, 0x290` site takes: slot_offset for an id with a grown slot, the game's product past them.
constexpr uint64_t index_offset(uint64_t id) { return id < SLOTS ? slot_offset(uint32_t(id)) : id * SLOT_SIZE; }

// Set once the Steam slot plan attached (param_studio_slots_attach.inc): every system made from then on is grown, the
// slot guard and the slot clamp stand down, and the renderer's per-car effects follow SLOTS.
inline std::atomic<bool> plan_attached{false};

// QueueRenderRecords' walk over the slots: rbx is the slot's +0x285 flag offset, from 0x325 by 0x290, compared with
// 0x5525 after the step. On a grown system the walk goes on from the first added slot (0x10 further) to its end.
constexpr uint64_t WALK_FIRST = FIRST_SLOT + 0x285;
constexpr uint64_t WALK_GAME_END = WALK_FIRST + GAME_SLOTS * SLOT_SIZE;
constexpr uint64_t WALK_BLOCK_FIRST = WALK_GAME_END + SHIFT;
constexpr uint64_t WALK_END = WALK_FIRST + slot_offset(SLOTS - 1) + SLOT_SIZE;

struct WalkStep {
    bool done = false;
    uint64_t rbx = 0;
};

constexpr WalkStep walk_step(uint64_t rbx, bool grown)
{
    if (!grown)
        return {rbx == WALK_GAME_END, rbx};
    if (rbx == WALK_GAME_END)
        return {false, WALK_BLOCK_FIRST};
    return {rbx == WALK_END, rbx};
}

// FlushTyreShredFlags' walk: r14 the slot, r15 = 0x37c + index * 0x380 into the shred vector, compared with 0x737c
// after the step. On a grown system r14 moves to the first added slot when the index reaches 32, and the walk ends
// at the index SLOTS.
constexpr uint64_t SHRED_STRIDE = 0x380, SHRED_FLAG = 0x37c;
constexpr uint64_t FLUSH_GAME_END = SHRED_FLAG + GAME_SLOTS * SHRED_STRIDE;
constexpr uint64_t FLUSH_END = SHRED_FLAG + SLOTS * SHRED_STRIDE;

struct FlushStep {
    bool done = false;
    uint64_t r14_add = 0;
};

constexpr FlushStep flush_step(uint64_t r15, bool grown)
{
    if (!grown)
        return {r15 == FLUSH_GAME_END, 0};
    if (r15 == FLUSH_GAME_END)
        return {false, SHIFT};
    return {r15 == FLUSH_END, 0};
}

// QueueRenderRecords reads a matrix from the slot of the car's table position (r14 = system + 0x250 + position *
// 0x290, stepped by 0x290 per car); the table keeps position == id, so a position past 31 takes the same shift.
constexpr uint64_t POSITION_FIELD = 0x250;
constexpr uint64_t position_pointer(uint64_t system, uint64_t position)
{
    return system + POSITION_FIELD + slot_offset(uint32_t(position));
}

// A slot's fields that the game's slot assignment and release write (both .data1 code that walks the first 32 slots by
// table position): the car, its lights component, the first node of its "Lights" entry, up to 8 "pfxflames" entries
// and their count, 16 bytes the release fills with ones, and the flag that the slot holds a car.
constexpr uint64_t SLOT_CAR = 0x0, SLOT_LIGHTS = 0x8, SLOT_LIGHTS_NODE = 0x10, SLOT_FLAMES = 0x28, SLOT_FLAME_COUNT = 0x270,
                   SLOT_RELEASED = 0x274, SLOT_LIVE = 0x285;
constexpr uint32_t FLAME_LIMIT = 8;
constexpr size_t RELEASED_SIZE = 0x10, CLEARED_SIZE = 0x18;

// A car's effects component lists named entries (pointers at +0x80..+0x88), each named by its first 16 bytes and
// holding a vector of nodes at +0x18..+0x20. The assignment takes the first entry of each name.
constexpr uint64_t LIGHTS_NAME[2] = {0x73746867694cull, 0};
constexpr uint64_t FLAMES_NAME[2] = {0x656d616c66786670ull, 0x73};
constexpr uint64_t ENTRY_NODES = 0x18, ENTRY_NODES_END = 0x20;

inline uint64_t find_named(const uint64_t *begin, const uint64_t *end, const uint64_t (&name)[2])
{
    for (const uint64_t *at = begin; at != end; ++at) {
        const auto *entry = reinterpret_cast<const uint64_t *>(*at);
        if (entry[0] == name[0] && entry[1] == name[1])
            return *at;
    }
    return 0;
}

constexpr uint32_t flames_kept(uint64_t entries) { return entries < FLAME_LIMIT ? uint32_t(entries) : FLAME_LIMIT; }

// A flame entry registers with the system's world under its name (at +0xc0, at most 63 characters), in this record.
constexpr uint64_t FLAME_NAME = 0xc0;
constexpr size_t NAME_SIZE = 0x40;

struct FlameRecord {
    uint64_t entry;
    uint64_t name_vtable;
    uint64_t capacity;
    char *name;
    char buffer[NAME_SIZE];
    uint8_t end;
};
static_assert(offsetof(FlameRecord, capacity) == 0x10 && offsetof(FlameRecord, buffer) == 0x20 &&
              offsetof(FlameRecord, end) == 0x60);

inline void copy_name(const char *from, char (&to)[NAME_SIZE])
{
    size_t n = 0;
    for (; n < NAME_SIZE - 1 && from[n]; n++)
        to[n] = from[n];
    to[n] = 0;
}

// The release unregisters a slot's flame entries in this record, and queues the slot's tyre shred flush when the
// shred vector (0x380-byte entries by slot position) flags it.
struct FlameRelease {
    uint64_t entry;
    uint8_t flag;
};
static_assert(sizeof(FlameRelease) == 0x10);

constexpr uint64_t shred_entries(uint64_t begin, uint64_t end) { return (end - begin) / SHRED_STRIDE; }

// The systems made at the grown size, recorded where the ctor returns. Only systems reach the slot sites, and while
// the plan is armed every system is made grown, so an address the list still holds after its system was freed can
// only come back as another grown system. The list forgets the oldest when it fills.
template <unsigned N = 8> class Grown {
public:
    void add(uint64_t system)
    {
        unsigned at = next_.fetch_add(1, std::memory_order_relaxed) % N;
        systems_[at].store(system, std::memory_order_release);
    }

    bool has(uint64_t system) const
    {
        if (!system)
            return false;
        for (const auto &s : systems_)
            if (s.load(std::memory_order_acquire) == system)
                return true;
        return false;
    }

private:
    std::atomic<uint64_t> systems_[N] = {};
    std::atomic<unsigned> next_{0};
};

}
