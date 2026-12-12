#include "core/capacity/renderer_car_slots_logic.hpp"

#include <cassert>

namespace rs = swofty_core::capacity::renderer_car_slots;
namespace cap = swofty_core::capacity;

int main()
{
    for (size_t cars = 0; cars <= rs::STOCK_SLOTS; cars++)
        assert(rs::cars_for(cars) == cars);
    assert(rs::cars_for(28) == 28);
    assert(rs::cars_for(rs::LIMIT) == rs::LIMIT);
    assert(rs::cars_for(cap::VEHICLES) == rs::LIMIT);
    assert(rs::cars_for(255) == rs::LIMIT);
    assert(rs::LIMIT <= cap::VEHICLES);
    assert(rs::LIMIT <= rs::RECORD_SLOTS);

    for (size_t index = 0; index < rs::STOCK_SLOTS; index++)
        assert(!rs::extra(index));
    for (size_t index = rs::STOCK_SLOTS; index < rs::LIMIT; index++)
        assert(rs::extra(index));
    assert(!rs::extra(rs::LIMIT));
    assert(!rs::extra(cap::VEHICLES));

    static rs::Extras extras;
    const uint64_t renderer = 0x1000, other = 0x2000;
    assert(extras.get(renderer, rs::STOCK_SLOTS) == 0);
    extras.reset(renderer);
    for (size_t index = 0; index < cap::VEHICLES + 2; index++)
        extras.set(index, 0x100 + index);
    for (size_t index = 0; index < rs::STOCK_SLOTS; index++)
        assert(extras.get(renderer, index) == 0);
    for (size_t index = rs::STOCK_SLOTS; index < rs::LIMIT; index++) {
        assert(extras.get(renderer, index) == 0x100 + index);
        assert(extras.get(other, index) == 0);
        assert(extras.get(0, index) == 0);
    }
    assert(extras.get(renderer, rs::LIMIT) == 0);
    extras.reset(other);
    for (size_t index = rs::STOCK_SLOTS; index < rs::LIMIT; index++) {
        assert(extras.get(other, index) == 0);
        assert(extras.get(renderer, index) == 0);
    }
    return 0;
}
