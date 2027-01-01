#pragma once

#include "core/capacity/relocate_logic.hpp"

#include <cstdint>
#include <span>
#include <string_view>

namespace swofty_core::capacity {

// Every relocation plan the core applies, in order (plans.cpp).
std::span<const Plan *const> plans();

// True once the plan was applied in this process.
bool applied(const Plan &p);

// Disarm new high registrations. The existing admitted world keeps its cleanup authorization.
void placement_close_registration();
// Whether the grid past the stock 32 slots is switched on (SWOFTY_CAP_GT3_PLACEMENT=1).
bool placement_requested();
// True when `placement` is the live placement owner allocated at the grown 64-slot layout.
bool placement_grown(uintptr_t placement);
// Opens high registrations for the session about to load, or says why it may not.
const char *placement_admit(std::string_view mode, std::string_view list, std::string_view track, size_t entrants,
                            bool formation_disabled);

// A function-scoped site on the running build (fn_site_logic.hpp): its function's address plus the build's offset, once
// the bytes there are the instruction the site names; else the error.
FnResolved running_fn_site(const FnSite &f);

// For a plan's finish, once it put a hook at `at` whose jump covers `length` bytes: records them with the bytes every
// applied plan patched or hooked. False, logged, when any of them is another plan's, one of this plan's accessors or
// another hook of its finish; the finish then takes its hook out and returns false, which undoes the plan.
bool claim_hook(const Plan &p, const char *site, uint64_t at, uint64_t length);

// True inside the plan's finish.
bool in_finish(const Plan &p);

// For a plan's finish: the gap of extension x (an id's slot past the capacity is the stock slot's address plus it) and
// the counter its stubs bump for an id at or past VEHICLES. False outside the plan's finish.
bool finishing_extension(const Plan &p, size_t x, int64_t &gap, uint64_t *&stray);

// For a plan that has already applied (or is currently in its finish): extension x's gap and stray counter.
bool applied_extension(const Plan &p, size_t x, int64_t &gap, uint64_t *&stray);

// For a plan's finish: true while the plan's finish runs, with its layout.
bool finishing_layout(const Plan &p, Layout &layout);

// Committed read-write memory within rip-relative reach of the whole image, 0 when there is none.
uint64_t near_image(uint64_t size);

// The game image's base.
uint64_t game_image();

// A `jmp rel32` at `at` to point at `to` instead.
struct Retarget {
    const char *site = nullptr;
    uint64_t at = 0;
    uint64_t to = 0;
};

// For a plan's finish: claims each jump's five bytes (claim_hook), then rewrites every rel32 with the other threads
// held. All or none: false, logged, when a jump is not a jmp rel32 that reaches its target, its bytes are claimed, or a
// write fails (the jumps written before it are put back).
bool retarget_jumps(const Plan &p, std::span<const Retarget> jumps);

// Where the owner byte at old_offset lives: its new offset when the plan was applied and moved it, else old_offset.
uint32_t offset_of(const Plan &p, uint32_t old_offset);

// An image owner's core block (0 for a heap owner or a plan that was not applied).
uint64_t block_of(const Plan &p);

// The extension tables of a heap owner at `owner` (lanes/COMMON.md item 11). x is the extension's index in
// p.extensions.
namespace ext {

// Slot id's address: in the stock table below the capacity, in the extension up to VEHICLES - 1 once the plan was
// applied, else null.
void *slot(const Plan &p, size_t x, uint64_t owner, uint32_t id);

// The owner the plan's ready hook last zeroed: the latest one allocated at the grown size, or 0 before the first (or
// when the plan was not applied). An owner the plan has not seen may be one allocated at the stock size, so a caller
// with a single owner checks it before touching its extensions.
uint64_t latest(const Plan &p);
// The table's total: the u64 in the extension's header once the plan was applied, else the game's count (0 for a table
// without a count).
uint64_t total(const Plan &p, size_t x, uint64_t owner);

// Sets the total in the header: the full count, stock slots included (the game's own count stays min(total, cap)).
// False when the plan was not applied or the table has no count.
bool set_total(const Plan &p, size_t x, uint64_t owner, uint64_t n);

// Zeroes the extension slots (ids cap to VEHICLES - 1), for a writer that starts the table over. False when the plan
// was not applied.
bool clear(const Plan &p, size_t x, uint64_t owner);

}

}
