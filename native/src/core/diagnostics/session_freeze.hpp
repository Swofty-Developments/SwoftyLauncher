#pragma once

#include <atomic>
#include <cstdint>

// The beats behind the session freeze report (session_freeze_logic.hpp). The game's threads only store the time and
// add to a counter here; load_stall.cpp's thread reads them once a second and writes the report.

namespace runtime::session_freeze {

struct Beats {
    std::atomic<uint64_t> frame_at{0}, frames{0};
    std::atomic<uint64_t> step_at{0}, steps{0};
    std::atomic<uint32_t> inside{0};
    std::atomic<bool> hold{false};
};

extern Beats beats;

// Once a frame, on the thread that took the frame claim (events.cpp).
void frame();

// Around the game's physics update (phys_nonfinite_guard.cpp).
void step_enter();
void step_leave();

}
