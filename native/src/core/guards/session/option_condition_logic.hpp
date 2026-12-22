#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace runtime::option_condition {

inline constexpr uintptr_t ENTRY_STRIDE = 0x48;
inline constexpr uintptr_t OPTION_ENTRIES = 0x148, OPTION_ENTRIES_END = 0x150;
inline constexpr uintptr_t STACK_KIND = 0x58, STACK_OPTION = 0x40;
inline constexpr uintptr_t STORE_OPTIONS = 0x288, STORE_OPTIONS_END = 0x290, STORE_STRIDE = 0x10, STORE_OPTION = 0x8;
inline constexpr size_t MAX_OPTIONS = 4096, MAX_NAME = 64, MAX_LOGGED = 16, MAX_LIFTED = 64;

// The game's variant holds a bit mask (0) or a range (1); any other index throws bad_variant_access.
inline bool known_kind(uint8_t kind) { return kind <= 1; }

// -1 when the entry is not in the option's list as it is now.
inline int index_of(uintptr_t entry, uintptr_t begin, uintptr_t end)
{
    if (!begin || entry < begin || entry >= end || (entry - begin) % ENTRY_STRIDE)
        return -1;
    return int((entry - begin) / ENTRY_STRIDE);
}

inline std::string index_text(int index)
{
    return index < 0 ? std::string("not in the option's list any more (the list moved while it was walked)")
                     : std::to_string(index);
}

struct Lifted {
    std::array<std::atomic<uintptr_t>, MAX_LIFTED> options{};
    std::atomic<bool> full{};

    void mark(uintptr_t option)
    {
        if (!option)
            return;
        for (auto &slot : options) {
            uintptr_t empty = 0;
            if (slot.compare_exchange_strong(empty, option) || empty == option)
                return;
        }
        full = true;
    }

    const char *has(uintptr_t option) const
    {
        for (const auto &slot : options)
            if (option && slot.load() == option)
                return "yes";
        return full.load() ? "unknown" : "no";
    }
};

struct ReplayRead {
    std::atomic<bool> watched{};
    std::atomic<int> reading{};
    std::atomic<int64_t> read_ms{};

    std::string text(int64_t now) const
    {
        if (!watched.load())
            return "not watched on this build";
        if (reading.load() > 0)
            return "being read now";
        const int64_t at = read_ms.load();
        return at ? "last read " + std::to_string((now - at) / 1000) + " s ago" : "none read since the game started";
    }
};

struct Seen {
    std::array<std::pair<uintptr_t, uintptr_t>, MAX_LOGGED> at{};
    size_t n = 0;

    bool fresh(uintptr_t option, uintptr_t entry)
    {
        for (size_t i = 0; i < n; i++)
            if (at[i].first == option && at[i].second == entry)
                return false;
        if (n == MAX_LOGGED)
            return false;
        at[n++] = {option, entry};
        return true;
    }
};

inline Lifted lifted;
inline ReplayRead replay;

}
