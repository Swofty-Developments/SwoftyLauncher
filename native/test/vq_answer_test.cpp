#include "core/diagnostics/perf/vq_answer.hpp"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

namespace va = perf::vq::answer;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

static va::QueryWorkingSetExFn query;

struct Region {
    uint8_t *at;
    size_t size;

    explicit Region(size_t pages) : size(pages * va::PAGE)
    {
        at = static_cast<uint8_t *>(VirtualAlloc(nullptr, size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        if (at)
            std::memset(at, 1, size);
    }
    ~Region() { VirtualFree(at, 0, MEM_RELEASE); }

    bool protect(size_t page, size_t pages, DWORD to)
    {
        DWORD old = 0;
        return VirtualProtect(at + page * va::PAGE, pages * va::PAGE, to, &old);
    }
};

static bool ask(const uint8_t *p, MEMORY_BASIC_INFORMATION &m) { return va::from_working_set(query, p, &m); }

static bool within_truth(const uint8_t *p, const MEMORY_BASIC_INFORMATION &m)
{
    MEMORY_BASIC_INFORMATION real{};
    if (VirtualQuery(p, &real, sizeof real) != sizeof real)
        return false;
    return m.BaseAddress == real.BaseAddress && m.State == real.State && m.Protect == real.Protect &&
           m.RegionSize <= real.RegionSize;
}

static void caller_is_recognised()
{
    std::vector<uint8_t> code(va::CALLER, va::CALLER + sizeof va::CALLER);
    expect(va::reads_region_only(code.data()), "the addon's helper is recognised by its code");
    code[va::CALLER_ANY_AT + 1] ^= 0x5a;
    expect(va::reads_region_only(code.data()), "where the helper keeps its counter may differ");
    code[va::CALLER_ANY_AT + va::CALLER_ANY] ^= 1;
    expect(!va::reads_region_only(code.data()), "other code after the call is not answered");
}

static void plain_region()
{
    Region r(64);
    MEMORY_BASIC_INFORMATION m{};
    expect(ask(r.at + 5 * va::PAGE + 0x123, m) && within_truth(r.at + 5 * va::PAGE + 0x123, m) &&
               m.BaseAddress == r.at + 5 * va::PAGE && m.RegionSize == va::WINDOW_PAGES * va::PAGE,
           "a resident region answers the window from the address's page");
}

static void freed_between_two_calls()
{
    MEMORY_BASIC_INFORMATION m{};
    uint8_t *at = nullptr;
    {
        Region r(32);
        at = r.at;
        expect(ask(at, m), "answered while the region is there");
    }
    expect(!ask(at, m), "not answered once the region is released");
    Region d(32);
    expect(ask(d.at, m), "answered before the decommit");
    VirtualFree(d.at, d.size, MEM_DECOMMIT);
    expect(!ask(d.at, m), "not answered once the pages are decommitted");
}

static void protection_changed()
{
    Region r(32);
    MEMORY_BASIC_INFORMATION m{};
    expect(ask(r.at, m) && m.Protect == PAGE_READWRITE, "read-write before the change");
    r.protect(0, 32, PAGE_READONLY);
    expect(ask(r.at, m) ? m.Protect == PAGE_READONLY && within_truth(r.at, m) : true,
           "a change to read-only is never answered as read-write");
    r.protect(0, 32, PAGE_NOACCESS);
    expect(!ask(r.at, m), "no access is not answered");
    r.protect(0, 32, PAGE_READWRITE | PAGE_GUARD);
    expect(!ask(r.at, m), "a guard page is not answered");
    MEMORY_BASIC_INFORMATION real{};
    VirtualQuery(r.at, &real, sizeof real);
    expect(real.Protect & PAGE_GUARD, "asking leaves the guard page armed");
}

static void region_edges()
{
    Region r(32);
    MEMORY_BASIC_INFORMATION m{};
    r.protect(20, 1, PAGE_READWRITE | PAGE_GUARD);
    expect(ask(r.at + 17 * va::PAGE, m) && m.RegionSize == 3 * va::PAGE, "the answer stops before a guard page");
    expect(!ask(r.at + 18 * va::PAGE, m) && !ask(r.at + 19 * va::PAGE + 0xfff, m),
           "fewer than three alike pages are left to VirtualQuery");
    r.protect(20, 12, PAGE_NOACCESS);
    expect(ask(r.at + 10 * va::PAGE, m) && m.RegionSize == 10 * va::PAGE && within_truth(r.at + 10 * va::PAGE, m),
           "the answer stops at the region's edge");
}

static void several_threads()
{
    Region stable(64), changing(64);
    std::atomic<bool> stop{false};
    std::atomic<int> wrong{0};
    stable.protect(32, 32, PAGE_NOACCESS);
    std::thread flip([&] {
        while (!stop) {
            changing.protect(0, 64, PAGE_READONLY);
            changing.protect(0, 64, PAGE_READWRITE);
        }
    });
    std::vector<std::thread> readers;
    for (int t = 0; t < 4; t++)
        readers.emplace_back([&] {
            for (int i = 0; i < 4000; i++) {
                size_t page = size_t(i) % 64;
                MEMORY_BASIC_INFORMATION m{};
                if (ask(stable.at + page * va::PAGE, m) &&
                    static_cast<uint8_t *>(m.BaseAddress) + m.RegionSize > stable.at + 32 * va::PAGE)
                    wrong++;
                if (ask(changing.at + page * va::PAGE, m) && m.Protect != PAGE_READONLY && m.Protect != PAGE_READWRITE)
                    wrong++;
            }
        });
    for (auto &t : readers)
        t.join();
    stop = true;
    flip.join();
    expect(!wrong, "four threads never get an answer past a stable edge");
}

int main()
{
    query = reinterpret_cast<va::QueryWorkingSetExFn>(
        reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32QueryWorkingSetEx")));
    caller_is_recognised();
    plain_region();
    freed_between_two_calls();
    protection_changed();
    region_edges();
    several_threads();
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
