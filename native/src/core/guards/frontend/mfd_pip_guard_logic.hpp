#pragma once
#include <cstddef>
#include <cstdint>

namespace runtime::mfd_pip {

// The HUD's page pips: a vector of 64-byte holders at view model +0x2f8 (begin) and +0x300 (end), six in the game.
constexpr uintptr_t PIPS_END = 0x300;
constexpr size_t HOLDER_BYTES = 0x40;

// Whether a holder address the game worked out from the open page's index lies past the pips it has.
inline bool past_pips(uintptr_t holder, uintptr_t end) { return holder >= end; }

inline size_t page_of(uintptr_t holder, uintptr_t end, size_t pips) { return (holder - end) / HOLDER_BYTES + pips; }

}
