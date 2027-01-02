#include "core/render/fence_trace_logic.hpp"

#include <cstdio>
#include <string>

namespace ft = render::fence_trace;

int fails;

void expect(bool ok, const char *what)
{
    std::printf("%s %s\n", ok ? "ok  :" : "FAIL:", what);
    fails += !ok;
}

bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }

void place(uintptr_t a, char *out, size_t cap) { std::snprintf(out, cap, "m+0x%llx", static_cast<unsigned long long>(a)); }

std::string report(const ft::Table &t, uintptr_t waiting, uint64_t done)
{
    static char out[1 << 18];
    size_t n = t.report(out, sizeof out, waiting, 40000, [&](uintptr_t) { return done; }, place);
    return std::string(out, n);
}

int main()
{
    expect(ft::wanted(nullptr, true, false), "frame generation on records");
    expect(!ft::wanted(nullptr, false, false), "frame generation off records nothing");
    expect(!ft::wanted(nullptr, true, true), "another hooker of the same entry points keeps it off");
    expect(!ft::wanted("0", true, false) && ft::wanted("1", false, true), "SWOFTY_FENCE_TRACE decides over both");

    void *stack[] = {(void *)1, (void *)2, (void *)3, (void *)4};
    ft::Callers c = ft::callers_from(2, stack, 4);
    expect(c.at[0] == 2 && c.at[1] == 3 && c.at[2] == 4 && !c.at[3], "callers start at the return address");
    expect(ft::callers_from(9, stack, 4).at[0] == 9 && !ft::callers_from(9, stack, 4).at[1], "or are it alone");

    static ft::Table proxied;
    int f = proxied.fence(0xc0, 1).slot;
    ft::Callers by{{0x10}};
    expect(proxied.needs_stack(f, 0xd1, true, by), "a pair's stack is asked for");
    expect(!proxied.needs_stack(f, 0xd1, true, by) && !by.at[1], "once");
    uint32_t held = proxied.serial(f);
    expect(proxied.stacked(f, held, 0xd1, true, {{0x10, 0x20}}), "a walked stack is taken");
    expect(!proxied.needs_stack(f, 0xd1, true, by) && by.at[1] == 0x20, "and kept for its later calls");
    ft::Callers other{{0x30}};
    expect(!proxied.needs_stack(f, 0xd1, true, other) && !other.at[1], "not for a call from another address");
    for (int i = 1; i < ft::Table::kStacks; i++)
        expect(proxied.needs_stack(f, 0xd1 + i, true, other), "another queue has its own");
    expect(!proxied.needs_stack(f, 0xe0, false, other), "and a fence keeps only so many");

    proxied.forget(0xc0);
    expect(!proxied.stacked(f, held, 0xd1, true, by), "not once the fence is released");
    expect(proxied.fence(0xc0, 2).slot == f && !proxied.stacked(f, held, 0xd1, true, by), "nor for a new fence in its slot");

    static ft::Table t;
    ft::Table::Fence a = t.fence(0xa0, 1000);
    expect(a.fresh && !t.fence(0xa0, 1000).fresh, "a fence is new once");
    int b = t.created(0xb0, 3, 55, {{0x700, 0x800}}, 2000);
    t.event(a.slot, 0x11, 7, 100, 10000);
    t.signal(a.slot, 0xd1, 0, 5, 9000, {{0x111}});
    t.signal(a.slot, 0xc1, 2, 6, 9500, {{0x222}});
    t.queue_waits(b, 0xc1, 2, 9, 9800, {{0x333}});

    std::string r = report(t, 0x11, 6);
    expect(has(r, "handle 0x11: fence 0xa0 value 7, completed 6 (not reached), set 30.0 s ago by thread 100"),
           "the main thread's wait is matched to its fence");
    expect(has(r, "its creation was not recorded"), "a fence first seen at a call");
    expect(has(r, "last signalled by compute queue 0xc1 with 6, 30.5 s ago, from m+0x222"), "with its last signaller");
    expect(has(r, "queue wait not met: compute queue 0xc1 waits for fence 0xb0 value 9, completed 6, 30.2 s ago, from m+0x333"),
           "an unmet queue wait and who made it");
    expect(has(r, "created with 3 by thread 55, 38.0 s ago, from m+0x700 <- m+0x800"), "who created the fence");
    expect(has(r, "no Signal of that fence recorded"), "a fence nobody signalled");
    expect(has(r, "direct queue 0xd1, last 1 of 1 call(s)") && has(r, "compute queue 0xc1, last 2 of 2 call(s)") &&
               r.find("Signal fence 0xa0 value 6") < r.find("Wait fence 0xb0 value 9, completed 6"),
           "each queue's calls in order");
    expect(has(report(t, 0x11, 9), "(reached)") && has(report(t, 0x11, 9), "no recorded queue wait is unmet"), "a reached value");
    expect(has(report(t, 0x22, 6), "no recorded SetEventOnCompletion names"), "an unknown handle");
    expect(has(report(t, 0, 6), "wait handle is not known"), "no handle");

    for (int i = 0; i < ft::Table::kHistory + 5; i++)
        t.signal(a.slot, 0xc1, 2, 100 + i, 11000 + i);
    r = report(t, 0, 6);
    expect(has(r, "compute queue 0xc1, last 24 of 31 call(s)") && !has(r, "Signal fence 0xa0 value 104,") &&
               has(r, "Signal fence 0xa0 value 105,"),
           "a history keeps the newest calls");
    expect(has(r, "queue wait not met: compute queue 0xc1 waits for fence 0xb0 value 9"),
           "a wait pushed out of its history is still on its fence");
    expect(has(r, "last signalled by compute queue 0xc1 with 128"), "a fence keeps its last signal");

    t.forget(0xa0);
    r = report(t, 0x11, 6);
    expect(!has(r, "fence 0xa0, completed") && has(r, "fence destroyed"), "a destroyed fence is no longer read");
    int again = t.created(0xb0, 0, 1, {}, 12000);
    r = report(t, 0, 6);
    expect(again >= 0 && has(r, "no recorded queue wait is unmet"), "a new fence at an old address starts empty");

    for (int i = 0; i < ft::Table::kFences + 4; i++)
        t.fence(0x1000 + i, 20000 + i);
    expect(t.fence(0x9999, 30000).slot >= 0 && t.fence(0x1000, 30001).fresh, "a full table drops the longest unused");

    char small[32];
    size_t n = t.report(small, sizeof small, 0, 0, [](uintptr_t) { return uint64_t(0); }, place);
    expect(n < sizeof small && !small[n], "a short buffer is not overrun");

    std::printf(fails ? "%d check(s) failed\n" : "all checks passed\n", fails);
    return fails ? 1 : 0;
}
