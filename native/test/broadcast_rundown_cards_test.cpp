#include "core/capacity/broadcast_rundown_cards_logic.hpp"

#include <cassert>
#include <cstdio>

namespace rc = swofty_core::capacity::broadcast_rundown_cards;
namespace cap = swofty_core::capacity;

int main()
{
    for (size_t cars = 0; cars <= rc::STOCK_CARDS; cars++)
        assert(rc::cards_for(cars) == rc::STOCK_CARDS);
    assert(rc::cards_for(27) == 28);
    assert(rc::cards_for(28) == 28);
    assert(rc::cards_for(59) == 60);
    assert(rc::cards_for(60) == 60);
    assert(rc::cards_for(cap::VEHICLES - 1) == cap::VEHICLES);
    assert(rc::cards_for(cap::VEHICLES) == cap::VEHICLES);
    assert(rc::cards_for(cap::VEHICLES + 7) == cap::VEHICLES);
    for (size_t cars = 1; cars <= cap::VEHICLES; cars++) {
        const size_t rows = rc::cards_for(cars) + 1;
        assert(cars < rows);
        assert(rc::last_pole_row(cars) < rows);
    }
    for (size_t card = 0; card < cap::VEHICLES; card++)
        assert(size_t(std::snprintf(nullptr, 0, "driver_%zu", card)) < rc::NAME_BUFFER);
    return 0;
}
