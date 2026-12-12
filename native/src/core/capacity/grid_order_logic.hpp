#pragma once

#include "core/capacity/capacity.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

// The grid system's order block ([system + 0x2d0], the system under registry key 0x146065080 on Steam 1.0.145): a u32
// per car, 26 of them, with the count at +0x68, in a 0x70-byte heap block. Each writer fills a stack copy of it with no
// bound and copies count * 4 bytes into the new block. The core keeps the stock view (26 entries, count at most 26) for
// the readers it has not ported, and grows the block with the full count and the entries past 26 after it.
namespace swofty_core::capacity::grid_order {

inline constexpr size_t STOCK_SLOTS = 26;
inline constexpr size_t COUNT = 0x68;
inline constexpr size_t STOCK_SIZE = 0x70;
inline constexpr size_t TOTAL = 0x70;
inline constexpr size_t EXT = 0x78;
inline constexpr size_t EXT_SLOTS = VEHICLES - STOCK_SLOTS;
inline constexpr size_t SIZE = EXT + EXT_SLOTS * sizeof(uint32_t);
static_assert(STOCK_SLOTS * sizeof(uint32_t) == COUNT && SIZE % 0x10 == 0);

constexpr uint64_t clamp_total(uint64_t total) { return total < VEHICLES ? total : VEHICLES; }

// After the writer's copy of min(total, VEHICLES) * 4 bytes: the stock count, the full count and the entries past 26.
inline void finish_block(uint8_t *block, uint64_t total, const uint32_t *past_stock)
{
    total = clamp_total(total);
    const uint64_t stock = total < STOCK_SLOTS ? total : STOCK_SLOTS;
    std::memcpy(block + COUNT, &stock, sizeof stock);
    std::memcpy(block + TOTAL, &total, sizeof total);
    if (total > STOCK_SLOTS)
        std::memcpy(block + EXT, past_stock, (total - STOCK_SLOTS) * sizeof(uint32_t));
}

}
