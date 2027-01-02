#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace runtime::upgrade_rates {

constexpr uintptr_t RESUME = 0xa;
constexpr size_t LOG_LIMIT = 32;

inline bool skips(uint64_t part) { return part == 0; }

struct Seen {
    std::atomic<uint64_t> ids[LOG_LIMIT]{};

    bool first(uint32_t driver, uint32_t slot)
    {
        const uint64_t id = (static_cast<uint64_t>(driver) << 32) | (static_cast<uint64_t>(slot) + 1);
        for (auto &cell : ids) {
            uint64_t held = 0;
            if (cell.compare_exchange_strong(held, id))
                return true;
            if (held == id)
                return false;
        }
        return false;
    }
};

inline std::string skipped(uint32_t driver, uint32_t team, uint32_t slot, const std::string &data_group)
{
    char out[256];
    snprintf(out, sizeof out,
             "upgrade part rates: the car of driver %08x (team %08x) has no part in slot %u (data group %s); its wear "
             "rates are left unset",
             driver, team, slot, data_group.empty() ? "unknown" : data_group.c_str());
    return out;
}

}
