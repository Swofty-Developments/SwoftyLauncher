#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>

namespace runtime::ffb_reset {

constexpr int LOG_FIRST = 4;

// What Windows answers for a wheel that is not there to take the reset: ERROR_BAD_COMMAND, ERROR_OPERATION_ABORTED and
// ERROR_NO_SUCH_DEVICE as an HRESULT.
constexpr std::array<uint32_t, 3> WHEEL_GONE = {0x80070016u, 0x800703E3u, 0x800701B1u};

constexpr bool wheel_gone(uint32_t result)
{
    for (uint32_t code : WHEEL_GONE)
        if (code == result)
            return true;
    return false;
}

// How long the next try waits after the first, the second, the third and every later failed try, from the end of the
// failed one. The first is the game's own pause.
constexpr std::array<uint32_t, 4> PAUSES_MS = {501, 2000, 5000, 10000};

constexpr uint32_t pause_after(uint32_t failed)
{
    size_t at = failed ? failed - 1 : 0;
    return PAUSES_MS[at < PAUSES_MS.size() ? at : PAUSES_MS.size() - 1];
}

// The failed resets in a row of each effect set and the wheel it drives. Another wheel in the same effect set starts
// from the beginning.
class Retries {
public:
    bool waiting(const void *effects, const void *wheel, uint64_t now) const
    {
        std::lock_guard<std::mutex> hold(lock_);
        for (const Entry &e : entries_)
            if (e.is(effects, wheel))
                return now < e.next_try;
        return false;
    }

    // Notes a failed reset and returns how many there are in a row.
    uint32_t failed(const void *effects, const void *wheel, uint64_t now)
    {
        std::lock_guard<std::mutex> hold(lock_);
        Entry *entry = nullptr;
        for (Entry &e : entries_)
            if (e.failed && e.effects == effects)
                entry = &e;
        if (!entry) {
            entry = &entries_[0];
            for (Entry &e : entries_)
                if (e.next_try < entry->next_try)
                    entry = &e;
        }
        if (!entry->is(effects, wheel))
            *entry = Entry{effects, wheel, 0, 0};
        entry->failed++;
        entry->next_try = now + pause_after(entry->failed);
        return entry->failed;
    }

    // Forgets the failed resets of an effect set and returns how many there were in a row.
    uint32_t done(const void *effects, const void *wheel)
    {
        std::lock_guard<std::mutex> hold(lock_);
        for (Entry &e : entries_) {
            if (!e.failed || e.effects != effects)
                continue;
            uint32_t failed = e.wheel == wheel ? e.failed : 0;
            e = Entry{};
            return failed;
        }
        return 0;
    }

private:
    struct Entry {
        const void *effects = nullptr;
        const void *wheel = nullptr;
        uint32_t failed = 0;
        uint64_t next_try = 0;

        bool is(const void *of, const void *with) const { return failed && effects == of && wheel == with; }
    };

    mutable std::mutex lock_;
    std::array<Entry, 4> entries_{};
};

}
