#pragma once

#include "core/capacity/capacity.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace swofty_core::capacity::placement {

// The extended rows retain the native 0x100-byte pitch. The stock rows and the stock grid message stay in place.
// The Steam placement preflight verifies the matching sites and layout before a loader can publish this tail.
inline constexpr std::string_view STEAM_SHA = "46009bd31f49d93a92d73cbd0b66131d2b37964a92da7293168d3c3a872d9389";
inline constexpr std::string_view FIXTURE_WORLD = "gt3_capacity";
inline constexpr std::string_view FIXTURE_LIST = "swy_gt3";
inline constexpr std::string_view FIXTURE_TRACK = "bahrain";
inline constexpr std::size_t FIXTURE_ENTRANTS = 60;
inline constexpr std::size_t STOCK_SLOTS = 32;
inline constexpr std::size_t KINDS = 9;
inline constexpr std::size_t HIGH_SLOTS = VEHICLES - STOCK_SLOTS;
inline constexpr std::size_t GRID_MARKER = 0;
inline constexpr std::size_t LAST_DERIVED_GRID_REQUEST = 5;
inline constexpr std::size_t REQUESTS_OFFSET = 0xb20;
inline constexpr std::size_t REQUEST_COUNT = KINDS * HIGH_SLOTS;
inline constexpr std::size_t EXPANDED_SIZE = REQUESTS_OFFSET + REQUEST_COUNT * sizeof(std::uintptr_t);

static_assert(HIGH_SLOTS * sizeof(std::uintptr_t) == 0x100 && EXPANDED_SIZE == 0x1420);

using Requests = std::span<std::uintptr_t, REQUEST_COUNT>;

inline constexpr std::uintptr_t *high_slot(Requests entries, std::size_t kind, std::size_t slot)
{
    if (kind >= KINDS || slot < STOCK_SLOTS || slot >= VEHICLES)
        return nullptr;
    return &entries[kind * HIGH_SLOTS + (slot - STOCK_SLOTS)];
}

// Only the active marker owns its derived requests. Reject a second live marker for the same high slot.
inline constexpr bool register_marker(Requests entries, std::size_t kind, std::size_t slot, std::uintptr_t marker)
{
    auto *owned = high_slot(entries, kind, slot);
    if (!marker || !owned || (*owned && *owned != marker))
        return false;
    *owned = marker;
    return true;
}

// Run only from the engine's placement component deactivator. Validate each derived record's slot, kind, request
// vtable and allocator before freeing any of them. The supplied release invokes its native non-deleting destructor
// and placement allocator free. Non-grid requests are world-owned marker references, so only clear their slot.
template <class Validate, class Release>
bool deactivate_marker(Requests entries, std::size_t kind, std::size_t slot, std::uintptr_t marker, Validate validate,
                       Release release)
{
    auto *owned = high_slot(entries, kind, slot);
    if (!marker || !owned || *owned != marker)
        return false;

    if (kind != GRID_MARKER) {
        *owned = 0;
        return true;
    }

    std::array<std::uintptr_t, LAST_DERIVED_GRID_REQUEST> derived{};
    for (std::size_t variant = 1; variant <= LAST_DERIVED_GRID_REQUEST; ++variant) {
        auto record = *high_slot(entries, variant, slot);
        if (record) {
            if (record == marker || !validate(record, variant, slot))
                return false;
            for (std::size_t prior = 0; prior < variant - 1; ++prior)
                if (derived[prior] == record)
                    return false;
        }
        derived[variant - 1] = record;
    }

    // Unpublish first so a nested callback cannot find or free the same records twice.
    *owned = 0;
    for (std::size_t variant = 1; variant <= LAST_DERIVED_GRID_REQUEST; ++variant)
        *high_slot(entries, variant, slot) = 0;
    for (auto record : derived)
        if (record)
            release(record);
    return true;
}

// Steam 1.0.145 placement objects expose the borrowed marker id and kind at the same offsets as derived requests.
// The register routine allocates each derived kind through owner + 0x10, vtable + 0x18. Native deactivation of
// kinds 1–4 calls request vtable slot 0 with flags=0, then the paired allocator vtable + 0x38 release.
struct FixtureScope {
    std::string_view mode;
    std::string_view entrant_list;
    std::string_view track;
    std::size_t entrants = 0;
    bool opted_in = false;
    bool formation_disabled = false;
    bool sites_verified = false;
};

// The initial 60-car fixture is an offline, single-player Bahrain GP. Unknown or partial session facts refuse it.
inline constexpr bool capacity_world(std::string_view world)
{
    return world == FIXTURE_WORLD;
}

inline constexpr bool capacity_archive_ready(std::string_view track, std::span<const std::string> installed_tracks)
{
    if (track != FIXTURE_TRACK)
        return false;
    for (const auto &installed : installed_tracks)
        if (installed == track)
            return true;
    return false;
}

inline constexpr bool fixture_scope(const FixtureScope &scope)
{
    return scope.opted_in && scope.sites_verified && scope.formation_disabled && scope.mode == "grand_prix" &&
           scope.entrant_list == FIXTURE_LIST && scope.track == FIXTURE_TRACK && scope.entrants == FIXTURE_ENTRANTS;
}

// Capture admission before publishing high markers. The world can still unload when the menu has already changed
// modes. Keeping the proof on the world generation restricts cleanup to the object that originally acquired it.
class FixtureSession {
public:
    static constexpr FixtureSession admit(const FixtureScope &scope, std::uintptr_t owner, std::uint64_t generation)
    {
        return fixture_scope(scope) && owner && generation ? FixtureSession(owner, generation) : FixtureSession(0, 0);
    }

    constexpr bool owns(std::uintptr_t owner, std::uint64_t generation) const
    {
        return owner_ && owner == owner_ && generation == generation_;
    }

private:
    constexpr FixtureSession(std::uintptr_t owner, std::uint64_t generation) : owner_(owner), generation_(generation) {}

    std::uintptr_t owner_;
    std::uint64_t generation_;
};

struct SteamTeardown {
    std::uintptr_t owner;
    std::uintptr_t request_vtable;
    std::uint64_t generation;
    FixtureSession session;
};

template <class Read, class GameCode, class Dispatch>
bool deactivate_steam_marker(Requests entries, SteamTeardown steam, std::size_t kind, std::size_t slot, std::uintptr_t marker,
                             Read read, GameCode game_code, Dispatch dispatch)
{
    if (!steam.session.owns(steam.owner, steam.generation) || !steam.request_vtable || !marker || !high_slot(entries, kind, slot))
        return false;

    auto matches = [&](std::uintptr_t object, std::size_t want_kind, std::size_t want_slot) {
        std::uintptr_t vtable = 0;
        std::uint32_t object_slot = 0;
        std::uint8_t object_kind = 0;
        return read(object, vtable) && vtable == steam.request_vtable && read(object + 0x18, object_slot) &&
               read(object + 0x1c, object_kind) && object_slot == want_slot && object_kind == want_kind;
    };
    if (!matches(marker, kind, slot))
        return false;

    std::uintptr_t allocator = 0, allocator_vtable = 0, destroy = 0, free = 0;
    if (kind == GRID_MARKER && (!read(steam.owner + 0x10, allocator) || !allocator || !read(allocator, allocator_vtable) ||
                                !allocator_vtable || !read(steam.request_vtable, destroy) || !destroy || !game_code(destroy) ||
                                !read(allocator_vtable + 0x38, free) || !free || !game_code(free)))
        return false;

    return deactivate_marker(entries, kind, slot, marker, matches,
                             [&](std::uintptr_t record) { dispatch(destroy, free, allocator, record); });
}

}
