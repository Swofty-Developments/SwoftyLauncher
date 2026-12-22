#pragma once

#include <array>
#include <atomic>
#include <cstdint>

// Frame generation presents from its own thread. When exclusive fullscreen changes, DXGI's Present sends messages to
// the game window and returns once the window's thread has handled them. The game waits for the GPU on that same thread
// without handling messages, and the GPU can be waiting for the Present, so neither ends. While a Present on another
// thread is stuck, the window thread's wait handles the messages sent to it.
namespace render::window_wait {

constexpr uint32_t SIGNALLED = 0, MESSAGE = 1, TIMED_OUT = 258, FAILED = 0xffffffff, FOREVER = 0xffffffff;
constexpr uint32_t SLICE_MS = 250;
constexpr uint64_t STUCK_MS = 1000;

// The threads inside Present and when each went in. A thread with no free slot is not followed.
class Presents {
public:
    int enter(uint32_t thread, uint64_t now)
    {
        for (int i = 0; i < int(slots.size()); i++) {
            uint32_t free = 0;
            if (slots[i].thread.compare_exchange_strong(free, thread)) {
                slots[i].since.store(now);
                return i;
            }
        }
        return -1;
    }

    void leave(int slot)
    {
        if (slot < 0)
            return;
        slots[slot].since.store(0);
        slots[slot].thread.store(0);
    }

    bool stuck(uint32_t self, uint64_t now) const
    {
        for (const Slot &s : slots) {
            uint32_t thread = s.thread.load();
            uint64_t since = s.since.load();
            if (thread && thread != self && since && now >= since + STUCK_MS)
                return true;
        }
        return false;
    }

private:
    struct Slot {
        std::atomic<uint32_t> thread{0};
        std::atomic<uint64_t> since{0};
    };
    std::array<Slot, 4> slots{};
};

// A wait without a time limit on the window's thread. `os` waits for the object, waits for it or a sent message,
// handles sent messages, and says whether another thread's Present is stuck.
template <class Os> uint32_t wait(Os &os)
{
    for (;;) {
        uint32_t r = os.wait(SLICE_MS);
        if (r != TIMED_OUT)
            return r;
        while (os.present_stuck()) {
            r = os.wait_or_message(SLICE_MS);
            if (r == MESSAGE)
                os.handle_sent();
            else if (r == FAILED)
                return os.wait(FOREVER);
            else if (r != TIMED_OUT)
                return r;
        }
    }
}

}
