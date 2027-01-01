#pragma once

#include "core/capacity/relocate_logic.hpp"
#include "core/runtime/build.hpp"

#include <safetyhook.hpp>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

// What the plans that widen 32-bit vehicle masks to 64 bits share (plans_ai_masks.cpp, plans_ai_yellow.cpp,
// plans_ai_neighbours.cpp, plans_ai_obstruction.cpp, plans_ai_divebomb.cpp, plans_ai_nearby_cars.cpp,
// plans_ai_safe_to_pull.cpp, plans_illegal_overtake.cpp): the shape of their rows, their switch, the mid hooks that zero
// or fill a new or reset owner's upper halves, and the line that logs it once.

namespace swofty_core::capacity::wide_plan {

// Every row widens one instruction of a 32-bit mask (old value 32) or moves a frame local while it widens it (its old
// and new offsets from rsp), found by its image RVA on each build it names.
template <size_t N> constexpr bool rows_ok(const Accessor (&rows)[N])
{
    for (const Accessor &a : rows) {
        const bool mask = a.field == Field::wide && a.old_value == 32 && a.value == DERIVE;
        const bool local = a.field == Field::wide_slot && a.value != DERIVE && a.value != a.old_value;
        if (!(mask || local) || !is_image(a.fn) || !fn_table_ok(a.fn.at))
            return false;
    }
    return true;
}

// The switch `env` is on (env_switch::read: set to "1", or unset while an installed addon's field turns it on);
// otherwise logs that `plan` is refused for it.
bool asked(const char *plan, const char *env);

// The game is Steam 1.0.145; otherwise logs that `plan` is refused.
bool on_steam(const char *plan);

// asked(p.name, p.env) and on_steam(p.name).
bool steam_only(const Plan &p);

// A disabled mid hook at the signature, which must resolve to its RVA on this build, overwrite exactly `length` bytes
// and claim them for the plan (claim_hook). Empty after a log line when any of that fails.
std::optional<safetyhook::MidHook> mid(const Plan &p, const runtime::Sig &sig, size_t length, safetyhook::MidHookFn fn);

// Enables the hooks and keeps them for the life of the process; false when one does not enable.
bool keep(std::span<safetyhook::MidHook> hooks);

// Sets the dword at each offset of `owner` (the upper halves its constructor or reset leaves at 32 or stale) to
// `value` and, the first time, logs that it did for the plan's `what`. Nothing when `owner` is 0.
void fill_upper(const Plan &p, uint64_t owner, std::span<const uint32_t> at, uint32_t value, std::atomic<bool> &seen,
                const char *what);

// fill_upper with 0.
void zero_upper(const Plan &p, uint64_t owner, std::span<const uint32_t> at, std::atomic<bool> &seen, const char *what);

}
