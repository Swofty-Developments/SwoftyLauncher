#pragma once

#include <cstdint>

// Which command list slot the overlay's renderer records a frame in (renderer.cpp). A slot is free once the fence has
// passed its last list. As many are in use as the GPU holds frames in flight: a GPU bound game with four swapchain
// buffers holds more than three, and a frame without a free slot shows no overlay at all, which reads as flicker. So
// the renderer starts with SLOTS_AT_START and adds one whenever none is free, up to MAX_SLOTS.

namespace hud::overlay {

constexpr unsigned SLOTS_AT_START = 3, MAX_SLOTS = 8;

// The first free slot of `count` from `next` on; `count` for a new slot; -1 when the frame has to be skipped.
// `done_at` is each slot's last fence value and `completed` the fence's, which reads the highest value once the device
// is removed.
inline int pick_slot(const uint64_t *done_at, unsigned count, unsigned next, uint64_t completed)
{
    for (unsigned n = 0; n < count; n++) {
        const unsigned k = (next + n) % count;
        if (done_at[k] <= completed)
            return int(k);
    }
    return count < MAX_SLOTS ? int(count) : -1;
}

}
