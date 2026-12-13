#pragma once

#include "core/capacity/port_logic.hpp"
#include "core/capacity/relocate_logic.hpp"
#include "core/runtime/build.hpp"

#include <safetyhook.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <span>

// The shared finish of a lazily filled per-vehicle pointer cache (qword[27] filled from the owner's participant list),
// grown by an extension past slot 27: the VehicleHelperSystem, the NetworkSafetyCarTether and the
// FormationLapLogicSystem. Each reset that zeroes the 27 stock slots gets a mid hook that zeroes the extension too, and
// each protected body that indexes the cache runs as a port.
namespace swofty_core::capacity::cache_plan {

struct Reset {
    const runtime::Sig *sig = nullptr;
    size_t length = 0;
    safetyhook::MidHookFn callback = nullptr;
};

// A plan's accessors: its allocation size rows, then its generated cache sites.
template <size_t A, size_t B> constexpr std::array<Accessor, A + B> join(const Accessor (&a)[A], const Accessor (&b)[B])
{
    std::array<Accessor, A + B> all{};
    size_t n = 0;
    for (const Accessor &x : a)
        all[n++] = x;
    for (const Accessor &x : b)
        all[n++] = x;
    return all;
}

// Every generated row is an image-relative extension accessor with a valid build table.
template <size_t N> constexpr bool sites_ok(const Accessor (&rows)[N])
{
    for (const Accessor &a : rows)
        if (a.field != Field::ext_scaled || !is_image(a.fn) || !fn_table_ok(a.fn.at))
            return false;
    return true;
}

// Zeroes extension 0 of owner when it is the plan's latest owner, logging the first time for `what`.
void clear(const Plan &p, uint64_t owner, std::atomic<bool> &seen, const char *who, const char *what);

// Creates every reset hook disabled and claims its bytes, enables them all, then applies the ports. Any failure leaves
// nothing enabled and returns false, so the plan is undone.
bool finish(const Plan &p, const char *who, std::span<const Reset> resets, std::span<const port::Port> ports,
            std::span<const port::ForeignExtension> foreign = {});

}
