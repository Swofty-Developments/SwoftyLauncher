#include "core/capacity/virtual_entrant_pit_logic.hpp"

#include "core/capacity/pit_system_pairs.hpp"

#include <cassert>
#include <cstddef>

namespace ve = swofty_core::capacity::virtual_entrant_pit;
namespace pit = swofty_core::capacity::pit;
namespace cap = swofty_core::capacity;

int main()
{
    for (uint32_t id = 0; id < ve::STOCK_ENTRANTS; id++) {
        assert(!ve::extended(id));
        assert(ve::state_slot(id) == 0);
    }
    for (uint32_t id = ve::STOCK_ENTRANTS; id < cap::VEHICLES; id++) {
        assert(ve::extended(id));
        assert(ve::state_slot(id) == pit::system_pair_offset(id) + offsetof(pit::SystemPair, state));
        assert(ve::state_slot(id) >= pit::SYSTEM_SIZE);
        assert(ve::state_slot(id) + sizeof(void *) <= pit::SYSTEM_PAIRS_END);
    }
    assert(!ve::extended(cap::VEHICLES));
    assert(ve::state_slot(cap::VEHICLES) == 0);
    assert(!ve::extended(0xff));
    assert(ve::STOCK_ENTRANTS == 27);
    return 0;
}
