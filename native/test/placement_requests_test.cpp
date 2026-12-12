#include "core/capacity/placement_requests.hpp"

#include <array>
#include <cassert>
#include <type_traits>
#include <unordered_map>
#include <vector>

namespace placement = swofty_core::capacity::placement;

static void steam_calls_are_checked_before_cleanup()
{
    std::array<std::uintptr_t, placement::REQUEST_COUNT> entries{};
    std::unordered_map<std::uintptr_t, std::uintptr_t> memory{
        {0x1010, 0x2000}, {0x2000, 0x3000}, {0x3038, 0x8500}, {0x4000, 0x8100}, {0x5000, 0x4000},
        {0x5018, 59},     {0x501c, 0},      {0x6000, 0x4000}, {0x6018, 59},     {0x601c, 5},
    };
    std::vector<std::array<std::uintptr_t, 4>> calls;
    auto read = [&](std::uintptr_t address, auto &out) {
        auto it = memory.find(address);
        if (it == memory.end())
            return false;
        out = static_cast<std::remove_reference_t<decltype(out)>>(it->second);
        return true;
    };
    auto game_code = [](auto address) { return address == 0x8100 || address == 0x8500; };
    auto dispatch = [&](auto destroy, auto free, auto allocator, auto record) {
        calls.push_back({destroy, free, allocator, record});
    };

    placement::FixtureScope scope{
        .mode = "grand_prix",
        .entrants = 60,
        .opted_in = true,
        .formation_disabled = true,
        .sites_verified = true,
    };
    // These facts come from the local normal-menu Grand Prix entry. Unknown facts and online modes refuse.
    assert(placement::fixture_scope(scope));
    assert(placement::capacity_world("gt3_capacity"));
    assert(!placement::capacity_world("gt3_garage"));
    assert(!placement::capacity_world({}));
    const std::array<std::string, 1> bahrain_world{"bahrain"};
    assert(placement::capacity_archive_ready("bahrain", bahrain_world));
    assert(!placement::capacity_archive_ready("bahrain", {}));
    assert(!placement::capacity_archive_ready("suzuka", bahrain_world));
    assert(!placement::capacity_archive_ready({}, bahrain_world));
    auto refused_scope = scope;
    refused_scope.mode = "online_career";
    assert(!placement::fixture_scope(refused_scope));
    refused_scope.mode = "split_screen";
    assert(!placement::fixture_scope(refused_scope));
    refused_scope = scope;
    refused_scope.entrants = 32;
    assert(!placement::fixture_scope(refused_scope));
    refused_scope.entrants = 33;
    assert(placement::fixture_scope(refused_scope));
    refused_scope.entrants = 64;
    assert(placement::fixture_scope(refused_scope));
    refused_scope.entrants = 65;
    assert(!placement::fixture_scope(refused_scope));
    refused_scope = scope;
    refused_scope.formation_disabled = false;
    assert(!placement::fixture_scope(refused_scope));
    refused_scope = scope;
    refused_scope.sites_verified = false;
    assert(!placement::fixture_scope(refused_scope));

    auto admitted = placement::FixtureSession::admit(scope, 0x1000, 1);
    auto refused = placement::FixtureSession::admit(refused_scope, 0x1000, 1);
    assert(admitted.owns(0x1000, 1));
    assert(!admitted.owns(0x1000, 2));
    assert(!admitted.owns(0x7000, 1));
    assert(!refused.owns(0x1000, 1));

    assert(placement::register_marker(entries, 0, 59, 0x5000));
    assert(placement::register_marker(entries, 5, 59, 0x6000));
    assert(!placement::deactivate_steam_marker(entries, {0x1000, 0x4000, 1, refused}, 0, 59, 0x5000, read, game_code, dispatch));
    memory[0x3038] = 0x9999;
    assert(!placement::deactivate_steam_marker(entries, {0x1000, 0x4000, 1, admitted}, 0, 59, 0x5000, read, game_code, dispatch));
    assert(calls.empty());
    assert(*placement::high_slot(entries, 5, 59) == 0x6000);
    memory[0x3038] = 0x8500;
    scope.mode = {};
    assert(!placement::fixture_scope(scope));
    assert(!placement::deactivate_steam_marker(entries, {0x1000, 0x4000, 2, admitted}, 0, 59, 0x5000, read, game_code, dispatch));
    assert(placement::deactivate_steam_marker(entries, {0x1000, 0x4000, 1, admitted}, 0, 59, 0x5000, read, game_code, dispatch));
    assert(calls.size() == 1);
    assert((calls[0] == std::array<std::uintptr_t, 4>{0x8100, 0x8500, 0x2000, 0x6000}));
}

int main()
{
    steam_calls_are_checked_before_cleanup();
    std::array<std::uintptr_t, placement::REQUEST_COUNT> entries{};
    std::vector<std::uintptr_t> released;
    auto valid = [](std::uintptr_t record, std::size_t kind, std::size_t slot) { return slot == 59 && record == 100 + kind; };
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
    assert(!placement::deactivate_marker(entries, 0, 59, 80, [](auto, auto kind, auto) { return kind != 5; }, release));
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
