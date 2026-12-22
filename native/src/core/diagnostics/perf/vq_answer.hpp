#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include "core/runtime/pages.hpp"

#include <cstddef>
#include <cstdint>

// A cheap VirtualQuery answer for one kind of caller. VirtualQuery counts a region's pages up to its end to give
// RegionSize, which costs milliseconds in the game's large heap regions. The caller below is a "can these bytes be
// read" helper built into an addon (smarter_ai_strategies.dll 1.3.3, +0x124e7): after the call it reads State, Protect,
// BaseAddress and RegionSize and nothing else, keeps the region, and passes the bytes when they end inside it. Its
// longest read is 4487 bytes. It is recognised by its own code after the call, so no other caller is answered.
//
// The answer comes from QueryWorkingSetEx over at most WINDOW_PAGES pages. State and Protect are true for every page of
// the answer at the time of the call, and RegionSize is at most the true one. AllocationBase, AllocationProtect and Type
// are left zero. Anything else (a page not in the working set, unreadable, a guard page, or fewer than MIN_PAGES alike
// pages from the address) is not answered, and the caller gets VirtualQuery's own answer.
namespace perf::vq::answer {

constexpr size_t PAGE = 0x1000;
constexpr size_t WINDOW_PAGES = 16;
constexpr size_t MIN_PAGES = 3;
constexpr size_t LONGEST_READ = 4487;
static_assert((MIN_PAGES - 1) * PAGE >= LONGEST_READ);

constexpr uint8_t CALLER[] = {0x48, 0x89, 0xc1, 0x31, 0xc0, 0x48, 0x85, 0xc9, 0x74, 0x15, 0x81, 0x7d, 0xf8, 0x00, 0x10, 0x00,
                              0x00, 0x75, 0x0c, 0x8b, 0x45, 0xfc, 0xa9, 0x01, 0x01, 0x00, 0x00, 0x74, 0x0b, 0x31, 0xc0, 0x48,
                              0x83, 0xc4, 0x58, 0x5b, 0x5f, 0x5e, 0x5d, 0xc3, 0x0f, 0xb6, 0xc0, 0x8d, 0x48, 0xfe, 0x83, 0xf9,
                              0x3e, 0x77, 0x33, 0x48, 0xba, 0x45, 0x00, 0x00, 0x40, 0x00, 0x00, 0x00, 0x40, 0x48, 0x0f, 0xa3,
                              0xca, 0x73, 0x23, 0x48, 0x8b, 0x45, 0xd8, 0x48, 0x89, 0x06, 0x48, 0x03, 0x45, 0xf0, 0x48, 0x89,
                              0x46, 0x08, 0x8b, 0x0d, 0x81, 0x2c, 0x13, 0x00, 0x89, 0x4e, 0x10, 0x48, 0x01, 0xdf, 0x48, 0x39,
                              0xc7, 0x0f, 0x96, 0xc0, 0xeb, 0xb9, 0x3d, 0x80, 0x00, 0x00, 0x00, 0x75, 0xb0, 0xeb, 0xd4};
constexpr size_t CALLER_ANY_AT = 0x54, CALLER_ANY = 4;

inline bool reads_region_only(const uint8_t *after_call)
{
    for (size_t i = 0; i < sizeof CALLER; i++)
        if (i - CALLER_ANY_AT >= CALLER_ANY && after_call[i] != CALLER[i])
            return false;
    return true;
}

struct Entry {
    void *address;
    uintptr_t flags;
};

using QueryWorkingSetExFn = BOOL(WINAPI *)(HANDLE, void *, DWORD);

inline bool from_working_set(QueryWorkingSetExFn query, const void *address, MEMORY_BASIC_INFORMATION *out)
{
    uintptr_t base = reinterpret_cast<uintptr_t>(address) & ~uintptr_t(PAGE - 1);
    if (base < 0x10000 || base > 0x7fffffff0000ull - WINDOW_PAGES * PAGE)
        return false;
    Entry pages[WINDOW_PAGES];
    for (size_t i = 0; i < WINDOW_PAGES; i++)
        pages[i] = {reinterpret_cast<void *>(base + i * PAGE), 0};
    if (!query || !query(GetCurrentProcess(), pages, sizeof pages))
        return false;
    DWORD protect = DWORD((pages[0].flags >> 4) & 0x7ff);
    if (!runtime::pages::readable_protection(protect))
        return false;
    size_t alike = 0;
    while (alike < WINDOW_PAGES && (pages[alike].flags & 1) && DWORD((pages[alike].flags >> 4) & 0x7ff) == protect)
        alike++;
    if (alike < MIN_PAGES)
        return false;
    *out = {};
    out->BaseAddress = reinterpret_cast<void *>(base);
    out->RegionSize = alike * PAGE;
    out->State = MEM_COMMIT;
    out->Protect = protect;
    return true;
}

}
