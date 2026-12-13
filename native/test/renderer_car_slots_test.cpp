#include "core/capacity/renderer_car_slots_logic.hpp"

#include <cassert>
#include <initializer_list>

namespace rs = swofty_core::capacity::renderer_car_slots;
namespace cap = swofty_core::capacity;
namespace ps = runtime::param_studio_slots;

int main()
{
    for (size_t record_slots : {size_t(ps::GAME_SLOTS), size_t(ps::SLOTS)}) {
        const size_t limit = rs::limit_for(record_slots);
        assert(limit == record_slots);
        assert(limit <= cap::VEHICLES);
        for (size_t cars = 0; cars <= rs::STOCK_SLOTS; cars++)
            assert(rs::cars_for(cars, record_slots) == cars);
        assert(rs::cars_for(28, record_slots) == 28);
        assert(rs::cars_for(limit, record_slots) == limit);
        assert(rs::cars_for(limit + 1, record_slots) == limit);
        assert(rs::cars_for(255, record_slots) == limit);
    }
    assert(rs::cars_for(33, ps::GAME_SLOTS) == 32);
    assert(rs::cars_for(33, ps::SLOTS) == 33);
    assert(rs::cars_for(cap::VEHICLES, ps::SLOTS) == cap::VEHICLES);
    assert(rs::limit_for(0x100) == cap::VEHICLES);

    for (size_t index = 0; index < rs::STOCK_SLOTS; index++)
        assert(!rs::extra(index));
    for (size_t index = rs::STOCK_SLOTS; index < cap::VEHICLES; index++)
        assert(rs::extra(index));
    assert(!rs::extra(cap::VEHICLES));

    static rs::Extras extras;
    const uint64_t renderer = 0x1000, other = 0x2000;
    assert(extras.get(renderer, rs::STOCK_SLOTS, 0x5000 + rs::STOCK_SLOTS) == 0);
    extras.reset(renderer);
    for (size_t index = 0; index < cap::VEHICLES + 2; index++)
        extras.set(index, 0x5000 + index, 0x100 + index);
    for (size_t index = 0; index < rs::STOCK_SLOTS; index++)
        assert(extras.get(renderer, index, 0x5000 + index) == 0);
    for (size_t index = rs::STOCK_SLOTS; index < cap::VEHICLES; index++) {
        assert(extras.get(renderer, index, 0x5000 + index) == 0x100 + index);
        assert(extras.get(renderer, index, 0x6000 + index) == 0);
        assert(extras.get(renderer, index, 0) == 0);
        assert(extras.get(other, index, 0x5000 + index) == 0);
        assert(extras.get(0, index, 0x5000 + index) == 0);
    }
    assert(extras.get(renderer, cap::VEHICLES, 0x5000 + cap::VEHICLES) == 0);
    extras.clear(other);
    assert(extras.get(renderer, rs::STOCK_SLOTS, 0x5000 + rs::STOCK_SLOTS) == 0x100 + rs::STOCK_SLOTS);
    extras.clear(renderer);
    for (size_t index = rs::STOCK_SLOTS; index < cap::VEHICLES; index++)
        assert(extras.get(renderer, index, 0x5000 + index) == 0);
    extras.reset(other);
    for (size_t index = rs::STOCK_SLOTS; index < cap::VEHICLES; index++) {
        assert(extras.get(other, index, 0x5000 + index) == 0);
        assert(extras.get(renderer, index, 0x5000 + index) == 0);
    }
    return 0;
}
