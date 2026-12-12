// Host-native unit test for the core's reach sampler (native/src/core/diagnostics/reach_sample_logic.hpp).
// Built and run by native/test/run_tests.sh reach_sample.

#include "core/diagnostics/reach_sample_logic.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace rs = runtime::reach_sample;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

int main()
{
    {
        std::vector<rs::Entry> slots(16);
        rs::Table t{slots.data(), 15, 0, 0};
        const uint32_t stack[] = {0x5f11f0, 0, 0x621be0, 0x5f11f0, 0x6169f0};
        rs::record(t, stack, 5, true);
        const rs::Entry *top = t.find(0x5f11f0), *mid = t.find(0x621be0), *low = t.find(0x6169f0);
        expect(t.used == 3, "a sample adds each game function once");
        expect(top && top->incl == 1 && top->top == 1 && top->self == 1,
               "the first frame running game code counts as incl, top and self, and once though it recurs");
        expect(mid && mid->incl == 1 && mid->top == 0 && mid->self == 0, "a caller counts as incl only");
        expect(low && low->incl == 1, "the outermost game frame counts too");
        const uint32_t in_system[] = {0, 0x621be0};
        rs::record(t, in_system, 2, false);
        mid = t.find(0x621be0);
        expect(mid && mid->incl == 2 && mid->top == 1 && mid->self == 0,
               "under a system frame the first game frame is top but not self");
        rs::record(t, in_system, 0, false);
        expect(t.used == 3, "an empty sample adds nothing");
    }
    {
        std::vector<rs::Entry> slots(8);
        rs::Table t{slots.data(), 7, 0, 0};
        for (uint32_t k = 1; k <= 8; k++)
            t.add(k * 0x10);
        expect(t.used == 6 && t.dropped == 2, "a table stays at most 3/4 full and counts the keys it drops");
        expect(t.add(0x10) && t.dropped == 2, "a key already kept is found in a full table");
        expect(!t.add(0) && !t.find(0), "key 0 marks an empty slot and is never kept");
        expect(t.find(0x30) && !t.find(0x70), "find tells kept keys from dropped ones");
    }
    {
        rs::Busy b[] = {{1, 5}, {2, 900000}, {3, 0}, {4, 300000}, {5, 250000}};
        size_t n = rs::choose(b, 5, 2, 200000);
        expect(n == 2 && b[0].tid == 2 && b[1].tid == 4, "choose keeps the busiest threads, at most max");
        rs::Busy c[] = {{1, 5}, {2, 900000}, {3, 0}, {4, 300000}, {5, 250000}};
        n = rs::choose(c, 5, 8, 200000);
        expect(n == 3 && c[2].tid == 5, "a thread below the floor is not chosen");
        n = rs::choose(c, 0, 8, 0);
        expect(n == 0, "no threads, none chosen");
    }
    {
        expect(rs::setting("25", 10, 1, 1000) == 25, "a whole number in range is taken");
        expect(rs::setting("0", 10, 1, 1000) == 10 && rs::setting("2000", 10, 1, 1000) == 10, "out of range keeps the default");
        expect(rs::setting("5ms", 10, 1, 1000) == 10 && rs::setting("", 10, 1, 1000) == 10 && rs::setting(nullptr, 10, 1, 1000) == 10,
               "text that is not a whole number keeps the default");
    }
    {
        std::vector<rs::Entry> slots(64);
        rs::Table t{slots.data(), 63, 0, 0};
        for (uint32_t k = 1; k <= 20; k++) {
            const uint32_t one[] = {0x140000u + k};
            rs::record(t, one, 1, true);
        }
        const uint32_t leaf[] = {0x7f590e0u | rs::LEAF};
        rs::record(t, leaf, 1, true);
        std::vector<std::string> got;
        char line[96];
        size_t n = rs::lines(t, "[reach] race new:", true, line, sizeof line, [&](const char *l) { got.push_back(l); });
        bool fits = true, prefixed = true;
        size_t entries = 0;
        for (const std::string &l : got) {
            fits = fits && l.size() < sizeof line;
            prefixed = prefixed && l.rfind("[reach] race new: ", 0) == 0;
            for (char ch : l)
                entries += ch == ':';
        }
        expect(n == 21 && got.size() > 1, "the new entries spread over lines");
        expect(fits && prefixed, "every line fits and starts with its prefix");
        expect(entries == got.size() + 21 * 3, "each entry is key:incl:top:self");
        bool leaf_seen = false;
        for (const std::string &l : got)
            leaf_seen = leaf_seen || l.find(" 87f590e0:1:1:1") != std::string::npos;
        expect(leaf_seen, "a leaf key keeps bit 31 in hex");
        got.clear();
        n = rs::lines(t, "[reach] race new:", true, line, sizeof line, [&](const char *l) { got.push_back(l); });
        expect(n == 0 && got.empty(), "a second flush logs nothing new");
        const uint32_t again[] = {0x140001u, 0x150000u};
        rs::record(t, again, 2, true);
        got.clear();
        n = rs::lines(t, "[reach] race new:", true, line, sizeof line, [&](const char *l) { got.push_back(l); });
        expect(n == 1 && got.size() == 1 && got[0] == "[reach] race new: 150000:1:0:0", "only a function first seen since is new");
        got.clear();
        n = rs::lines(t, "[reach] race final:", false, line, sizeof line, [&](const char *l) { got.push_back(l); });
        bool counted = false;
        for (const std::string &l : got)
            counted = counted || l.find(" 140001:2:2:2") != std::string::npos;
        expect(n == 22 && counted, "the final lines hold every entry with its counts");
    }
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
