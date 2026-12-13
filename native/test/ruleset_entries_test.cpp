#include "core/capacity/ruleset_entries_logic.hpp"

#include <cassert>
#include <cstring>
#include <memory>

namespace re = swofty_core::capacity::ruleset_entries;

int main()
{
    assert(!re::redirects(0));
    assert(!re::redirects(25 * 3));
    assert(re::redirects(26 * 3));
    assert(re::redirects(63 * 3));
    assert(!re::redirects(64 * 3));
    assert(!re::redirects(26 * 3 + 1));
    assert(!re::redirects(255 * 3));

    auto store = std::make_unique<re::Store<3>>();
    alignas(16) static uint8_t ruleset[0x400];
    const auto owner = reinterpret_cast<uintptr_t>(ruleset);
    re::Extension &x = store->make(owner, 0x1457dc840, 1);
    assert(x.entries[0].flags == 1 && x.entries[re::EXTRA - 1].flags == 1);
    assert(x.entries[5].value == (x.entries[5].key & 1));

    for (uint32_t id = re::STOCK; id < swofty_core::capacity::VEHICLES; id++) {
        const uint64_t index = uint64_t(id) * re::STEP;
        const auto &e = x.entries[id - re::STOCK];
        assert(re::moved_address(owner, index, 8, x) == reinterpret_cast<uintptr_t>(&e.value));
        assert(re::moved_address(owner, index, 0x10, x) == reinterpret_cast<uintptr_t>(&e.key));
        assert(re::moved_address(owner, index, 0x18, x) == reinterpret_cast<uintptr_t>(&e.flags));
        assert(re::moved_address(owner, index, 0, x) + 8 == reinterpret_cast<uintptr_t>(&e.value));
    }
    // The stock entry 25 and the core's entry 26 sit one stride apart in their own arrays.
    assert(owner + 25 * re::STEP * re::SCALE + 0x18 == owner + re::FIRST + 25 * re::STRIDE + re::FLAGS);

    assert(store->find(owner, 0x1457dc840) == &x);
    assert(!store->find(owner, 0x1457e6f70));
    x.entries[3].flags |= 2;
    x.entries[3].key = 1;
    x.entries[3].value = 0;
    x.reset();
    assert(x.entries[3].flags == 1 && x.entries[3].value == 1);
    re::Extension &again = store->make(owner, 0x1457e6f70, 3);
    assert(&again == &x && again.entries[3].flags == 3 && again.vtable == 0x1457e6f70);

    store->forget(owner);
    assert(!store->find(owner, 0x1457e6f70));

    re::Extension &a = store->make(0x1000, 1, 3);
    re::Extension &b = store->make(0x2000, 1, 3);
    re::Extension &c = store->make(0x3000, 1, 3);
    assert(store->find(0x1000, 1) == &a);
    re::Extension &d = store->make(0x4000, 1, 3);
    assert(&d == &b && !store->find(0x2000, 1));
    assert(store->find(0x1000, 1) == &a && store->find(0x3000, 1) == &c && store->find(0x4000, 1) == &d);
    assert(!store->find(0, 0));
    return 0;
}
