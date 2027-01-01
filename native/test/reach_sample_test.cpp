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
        expect(rs::setting("5ms", 10, 1, 1000) == 10 && rs::setting("", 10, 1, 1000) == 10 &&
                   rs::setting(nullptr, 10, 1, 1000) == 10,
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
        expect(n == 1 && got.size() == 1 && got[0] == "[reach] race new: 150000:1:0:0",
               "only a function first seen since is new");
        got.clear();
        n = rs::lines(t, "[reach] race final:", false, line, sizeof line, [&](const char *l) { got.push_back(l); });
        bool counted = false;
        for (const std::string &l : got)
            counted = counted || l.find(" 140001:2:2:2") != std::string::npos;
        expect(n == 22 && counted, "the final lines hold every entry with its counts");
    }
    {
        constexpr uint64_t BASE = 0x10000000, S = 0x7000, TOP = 0x7100;
        std::vector<uint8_t> image(0x1000);
        uint64_t stack[(TOP - 0x6f00) / 8] = {};
        auto at = [&](uint64_t a) -> uint64_t & { return stack[(a - 0x6f00) / 8]; };
        auto read = [&](uint64_t a, uint64_t &v) {
            if (a < 0x6f00 || a > TOP - 8 || (a & 7))
                return false;
            v = at(a);
            return true;
        };
        auto bytes = [&](uint64_t a, size_t n) -> const uint8_t * {
            return a >= BASE && a + n <= BASE + image.size() ? image.data() + (a - BASE) : nullptr;
        };
        auto info = [&](uint32_t rva, uint8_t flags, uint8_t prolog, uint8_t frame, std::vector<uint16_t> codes) {
            image[rva] = uint8_t(1 | flags << 3);
            image[rva + 1] = prolog;
            image[rva + 2] = uint8_t(codes.size());
            image[rva + 3] = frame;
            for (size_t i = 0; i < codes.size(); i++) {
                image[rva + 4 + 2 * i] = uint8_t(codes[i]);
                image[rva + 5 + 2 * i] = uint8_t(codes[i] >> 8);
            }
        };
        auto op = [](uint8_t offset, uint8_t code, uint8_t arg) { return uint16_t(offset | code << 8 | arg << 12); };
        const rs::Function f{0x100, 0x200, 0x800};

        info(0x800, 0, 5, 0, {op(5, rs::ALLOC_SMALL, 3), op(1, rs::PUSH_NONVOL, rs::RBX)});
        at(S + 0x20) = 0xbbbb;
        at(S + 0x28) = 0xcafe;
        rs::Regs g;
        g.rip = BASE + 0x140;
        g.r[rs::RSP] = S;
        bool ok = rs::unwind(g, BASE, f, read, bytes);
        expect(ok && g.rip == 0xcafe && g.r[rs::RSP] == S + 0x30 && g.r[rs::RBX] == 0xbbbb,
               "a body frame undoes its allocation and push, then pops the return address");

        g = {};
        g.rip = BASE + 0x102;
        g.r[rs::RSP] = S + 0x20;
        ok = rs::unwind(g, BASE, f, read, bytes);
        expect(ok && g.rip == 0xcafe && g.r[rs::RSP] == S + 0x30 && g.r[rs::RBX] == 0xbbbb,
               "a pc inside the prologue undoes only the steps before it");

        info(0x800, 0, 10, uint8_t(rs::RBP | 2 << 4),
             {op(10, rs::SET_FPREG, 0), op(5, rs::ALLOC_SMALL, 7), op(1, rs::PUSH_NONVOL, rs::RBP)});
        at(S + 0x40) = 0x5555;
        at(S + 0x48) = 0xbeef;
        g = {};
        g.rip = BASE + 0x150;
        g.r[rs::RSP] = S - 0x100;
        g.r[rs::RBP] = S + 0x20;
        ok = rs::unwind(g, BASE, f, read, bytes);
        expect(ok && g.rip == 0xbeef && g.r[rs::RSP] == S + 0x50 && g.r[rs::RBP] == 0x5555,
               "a frame pointer function unwinds from its frame register, whatever rsp holds");

        g.rip = BASE + 0x150;
        g.r[rs::RSP] = S - 0x100;
        g.r[rs::RBP] = 0x41414141;
        expect(!rs::unwind(g, BASE, f, read, bytes), "a garbage frame register ends the walk instead of reading off the stack");

        info(0x800, 0, 9, 0, {op(9, rs::SAVE_NONVOL, rs::RSI), 6, op(4, rs::ALLOC_SMALL, 4)});
        at(S + 0x28) = 0xf00d;
        at(S + 0x30) = 0x5151;
        g = {};
        g.rip = BASE + 0x160;
        g.r[rs::RSP] = S;
        ok = rs::unwind(g, BASE, f, read, bytes);
        expect(ok && g.rip == 0xf00d && g.r[rs::RSP] == S + 0x30 && g.r[rs::RSI] == 0x5151,
               "a saved register is read from its slot above the frame");

        info(0x800, rs::CHAININFO, 4, 0, {op(4, rs::ALLOC_SMALL, 1)});
        const uint32_t chained[] = {0x80, 0x100, 0x900};
        std::memcpy(image.data() + 0x800 + 4 + 2 * 2, chained, sizeof chained);
        info(0x900, 0, 1, 0, {op(1, rs::PUSH_NONVOL, rs::RBX)});
        at(S + 0x10) = 0x7777;
        at(S + 0x18) = 0xd00d;
        g = {};
        g.rip = BASE + 0x180;
        g.r[rs::RSP] = S;
        ok = rs::unwind(g, BASE, f, read, bytes);
        expect(ok && g.rip == 0xd00d && g.r[rs::RSP] == S + 0x20 && g.r[rs::RBX] == 0x7777,
               "chained unwind data is followed to the parent's prologue");

        info(0x800, 0, 1, 0, {op(1, rs::PUSH_MACHFRAME, 0)});
        at(S) = 0x1234;
        at(S + 24) = S + 0x80;
        g = {};
        g.rip = BASE + 0x110;
        g.r[rs::RSP] = S;
        ok = rs::unwind(g, BASE, f, read, bytes);
        expect(ok && g.rip == 0x1234 && g.r[rs::RSP] == S + 0x80, "a machine frame gives rip and rsp from the frame");

        info(0x800, 0, 5, 0, {op(5, rs::ALLOC_SMALL, 15), op(1, rs::PUSH_NONVOL, rs::RBX)});
        g = {};
        g.rip = BASE + 0x140;
        g.r[rs::RSP] = TOP - 0x40;
        expect(!rs::unwind(g, BASE, f, read, bytes), "a frame reaching past the stack base ends the walk");

        info(0x800, 0, 1, 0, {op(1, 11, 0)});
        g = {};
        g.rip = BASE + 0x140;
        g.r[rs::RSP] = S;
        expect(!rs::unwind(g, BASE, f, read, bytes), "an unknown unwind code ends the walk");

        g = {};
        g.rip = BASE + 0x140;
        g.r[rs::RSP] = S;
        expect(!rs::unwind(g, BASE, rs::Function{0x100, 0x200, 0xfff0}, read, bytes),
               "unwind data outside the image ends the walk");
    }
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
