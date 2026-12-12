#include "core/guards/engine/param_studio_slots_logic.hpp"

#include <cassert>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace ps = runtime::param_studio_slots;
namespace cap = swofty_core::capacity;

int main()
{
    assert(ps::SLOTS == cap::VEHICLES);
    assert(ps::FIRST_SLOT + ps::slot_offset(ps::GAME_SLOTS - 1) + ps::SLOT_SIZE + ps::SHIFT == ps::GAME_SIZE);
    assert(ps::FIRST_SLOT + ps::slot_offset(ps::GAME_SLOTS) == ps::GAME_SIZE);
    assert(ps::FIRST_SLOT + ps::slot_offset(ps::SLOTS - 1) + ps::SLOT_SIZE == ps::GROWN_SIZE);
    for (uint32_t id = 0; id < ps::GAME_SLOTS; id++) {
        assert(ps::slot_offset(id) == id * ps::SLOT_SIZE);
        assert(ps::index_offset(id) == id * ps::SLOT_SIZE);
        assert(ps::has_slot(id, false) && ps::has_slot(id, true));
    }
    for (uint32_t id = ps::GAME_SLOTS; id < ps::SLOTS; id++) {
        assert(ps::index_offset(id) == id * ps::SLOT_SIZE + ps::SHIFT);
        assert(!ps::has_slot(id, false) && ps::has_slot(id, true));
        assert(ps::FIRST_SLOT + ps::slot_offset(id) >= ps::GAME_SIZE);
    }
    assert(ps::index_offset(ps::SLOTS) == ps::SLOTS * ps::SLOT_SIZE);
    assert(ps::index_offset(0xff) == 0xff * ps::SLOT_SIZE);
    assert(!ps::has_slot(ps::SLOTS, true));
    assert(ps::slots_for(false) == 32 && ps::slots_for(true) == ps::SLOTS);
    assert(ps::id_bound(false) == 0x1f && ps::id_bound(true) == ps::ID_BOUND);

    for (bool grown : {false, true}) {
        uint64_t rbx = ps::WALK_FIRST;
        uint32_t visited = 0;
        for (;;) {
            assert(rbx - ps::WALK_FIRST == ps::slot_offset(visited));
            visited++;
            const ps::WalkStep step = ps::walk_step(rbx + ps::SLOT_SIZE, grown);
            if (step.done)
                break;
            rbx = step.rbx;
        }
        assert(visited == ps::slots_for(grown));

        uint64_t r14 = ps::FIRST_SLOT, r15 = ps::SHRED_FLAG;
        uint32_t flushed = 0;
        for (;;) {
            assert(r14 - ps::FIRST_SLOT == ps::slot_offset(flushed));
            assert(r15 == ps::SHRED_FLAG + flushed * ps::SHRED_STRIDE);
            flushed++;
            r15 += ps::SHRED_STRIDE;
            const ps::FlushStep step = ps::flush_step(r15, grown);
            r14 += ps::SLOT_SIZE + step.r14_add;
            if (step.done)
                break;
        }
        assert(flushed == ps::slots_for(grown));
    }

    const uint64_t system = 0x100000;
    for (uint64_t position = 0; position <= ps::SLOTS; position++) {
        const uint64_t at = ps::position_pointer(system, position);
        const uint64_t step = position ? at - ps::position_pointer(system, position - 1) : 0;
        assert(at == system + ps::POSITION_FIELD + ps::slot_offset(uint32_t(position)));
        if (position)
            assert(step == ps::SLOT_SIZE + (position == ps::GAME_SLOTS ? ps::SHIFT : 0));
    }

    uint64_t other[2] = {0x6f746865, 0}, lights[2] = {ps::LIGHTS_NAME[0], ps::LIGHTS_NAME[1]};
    uint64_t flames[2] = {ps::FLAMES_NAME[0], ps::FLAMES_NAME[1]}, flames_late[2] = {ps::FLAMES_NAME[0], ps::FLAMES_NAME[1]};
    uint64_t near_lights[2] = {ps::LIGHTS_NAME[0], 1};
    std::vector<uint64_t> entries = {uint64_t(other), uint64_t(near_lights), uint64_t(lights), uint64_t(flames),
                                     uint64_t(flames_late)};
    const uint64_t *begin = entries.data(), *end = entries.data() + entries.size();
    assert(ps::find_named(begin, end, ps::LIGHTS_NAME) == uint64_t(lights));
    assert(ps::find_named(begin, end, ps::FLAMES_NAME) == uint64_t(flames));
    assert(ps::find_named(begin, begin + 2, ps::LIGHTS_NAME) == 0);
    assert(ps::find_named(begin, begin, ps::FLAMES_NAME) == 0);
    assert(!std::memcmp(ps::LIGHTS_NAME, "Lights\0\0\0\0\0\0\0\0\0\0", 16));
    assert(!std::memcmp(ps::FLAMES_NAME, "pfxflames\0\0\0\0\0\0\0", 16));

    for (uint64_t n = 0; n < 20; n++)
        assert(ps::flames_kept(n) == (n < ps::FLAME_LIMIT ? n : ps::FLAME_LIMIT));
    assert(ps::shred_entries(0x1000, 0x1000) == 0);
    assert(ps::shred_entries(0x1000, 0x1000 + 3 * ps::SHRED_STRIDE) == 3);

    char name[ps::NAME_SIZE];
    ps::copy_name("flame_exhaust", name);
    assert(!std::strcmp(name, "flame_exhaust"));
    char longer[100];
    std::memset(longer, 'a', sizeof longer - 1);
    longer[sizeof longer - 1] = 0;
    ps::copy_name(longer, name);
    assert(std::strlen(name) == ps::NAME_SIZE - 1);
    ps::copy_name("", name);
    assert(name[0] == 0);

    static ps::Grown<4> systems;
    assert(!systems.has(0) && !systems.has(system));
    systems.add(system);
    assert(systems.has(system) && !systems.has(system + 1) && !systems.has(0));
    for (uint64_t i = 1; i <= 4; i++)
        systems.add(system + i * 0x10000);
    assert(!systems.has(system));
    for (uint64_t i = 1; i <= 4; i++)
        assert(systems.has(system + i * 0x10000));
    return 0;
}
