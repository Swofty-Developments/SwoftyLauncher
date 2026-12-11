#include "core/capacity/placement_requests.hpp"

#include <array>
#include <cassert>
#include <vector>

namespace placement = swofty_core::capacity::placement;

int main()
{
    std::array<std::uintptr_t, placement::REQUEST_COUNT> entries{};
    std::vector<std::uintptr_t> released;
    auto valid = [](std::uintptr_t record, std::size_t kind, std::size_t slot) {
        return slot == 59 && record == 100 + kind;
    };
    auto release = [&](std::uintptr_t record) { released.push_back(record); };

    assert(!placement::register_marker(entries, 0, 31, 80));
    assert(!placement::register_marker(entries, 0, 64, 80));
    assert(!placement::register_marker(entries, 9, 59, 80));
    assert(!placement::register_marker(entries, 0, 59, 0));
    assert(placement::register_marker(entries, 0, 59, 80));
    assert(!placement::register_marker(entries, 0, 59, 81));
    for (std::size_t variant = 1; variant <= 5; ++variant)
        assert(placement::register_marker(entries, variant, 59, 100 + variant));

    assert(!placement::deactivate_marker(entries, 0, 59, 81, valid, release));
    assert(!placement::deactivate_marker(entries, 0, 59, 80,
                                         [](auto, auto kind, auto) { return kind != 5; }, release));
    assert(released.empty());
    assert(*placement::high_slot(entries, 5, 59) == 105);
    assert(*placement::high_slot(entries, 0, 59) == 80);

    assert(placement::register_marker(entries, 6, 59, 90));
    assert(placement::deactivate_marker(entries, 6, 59, 90, valid, release));
    assert(released.empty());
    assert(placement::deactivate_marker(entries, 0, 59, 80, valid, release));
    assert((released == std::vector<std::uintptr_t>{101, 102, 103, 104, 105}));
    assert(!placement::deactivate_marker(entries, 0, 59, 80, valid, release));
    for (std::size_t variant = 0; variant <= 6; ++variant)
        assert(*placement::high_slot(entries, variant, 59) == 0);

    assert(placement::register_marker(entries, 0, 63, 200));
    assert(placement::register_marker(entries, 5, 63, 200));
    assert(!placement::deactivate_marker(entries, 0, 63, 200, [](auto, auto, auto) { return true; }, release));
    assert(released.size() == 5);
}
