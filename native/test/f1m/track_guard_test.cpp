// Host unit test of track.guard's repair (native/f1m/common/track_guard.h) on the instruction bytes of the three
// builds' circuit-info builders: what it decodes, and when it gives a null base register the stand-in.
#include "track_guard.h"

#include <cstring>
#include <vector>

#include "check.hpp"

using check::expect;

static const uint8_t STEAM_R13[] = {0x41, 0x0f, 0xb6, 0xbd, 0x10, 0x01, 0x00, 0x00,
                                    0xe8, 0x77, 0x8f, 0xdf, 0xff, 0x44, 0x8b, 0xc7};
static const uint8_t EPIC10_RDI[] = {0x0f, 0xb6, 0x9f, 0x10, 0x01, 0x00, 0x00, 0xe8,
                                     0x90, 0x28, 0xdc, 0xff, 0x44, 0x8b, 0xc3, 0x48};
static const uint64_t STANDIN = 0x7ff600001000;

static std::vector<uint8_t> bytes(std::initializer_list<int> b)
{
    std::vector<uint8_t> v;
    for (int x : b)
        v.push_back(static_cast<uint8_t>(x));
    v.resize(16, 0xcc);
    return v;
}

static SwoftyF1mGuardRegs regs_with(int reg, uint64_t value)
{
    SwoftyF1mGuardRegs r;
    for (int i = 0; i < SWOFTY_F1M_GUARD_REGS; i++)
        r.reg[i] = 0x1000 + static_cast<uint64_t>(i);
    r.reg[reg] = value;
    return r;
}

static void decode()
{
    int base = -1;
    uint32_t disp = 0;
    expect(swofty_f1m_guard_decode(STEAM_R13, sizeof STEAM_R13, &base, &disp) == 8 && base == 13 && disp == 0x110,
           "Steam 1.11.0 and Epic 1.11.0: movzx edi, byte [r13+0x110], eight bytes, base r13");
    expect(swofty_f1m_guard_decode(EPIC10_RDI, sizeof EPIC10_RDI, &base, &disp) == 7 && base == 7 && disp == 0x110,
           "Epic 1.10.0: movzx ebx, byte [rdi+0x110], seven bytes, base rdi");
    auto disp8 = bytes({0x8b, 0x41, 0x10});
    expect(swofty_f1m_guard_decode(disp8.data(), disp8.size(), &base, &disp) == 3 && base == 1 && disp == 0x10,
           "mov eax, [rcx+0x10] takes a one byte displacement");
    auto word = bytes({0x4d, 0x0f, 0xb7, 0x87, 0x20, 0x00, 0x00, 0x00});
    expect(swofty_f1m_guard_decode(word.data(), word.size(), &base, &disp) == 8 && base == 15 && disp == 0x20,
           "movzx r8, word [r15+0x20] is a load too");
    for (auto bad : {bytes({0x41, 0x0f, 0xb6, 0xc5}), bytes({0x8b, 0x05, 0x10, 0x00, 0x00, 0x00}),
                     bytes({0x8b, 0x44, 0x24, 0x10}), bytes({0x89, 0x41, 0x10}), bytes({0x8b, 0x41, 0xf0}),
                     bytes({0x0f, 0xb8, 0x41, 0x10}), bytes({0xe8, 0x00, 0x00, 0x00, 0x00}), bytes({})})
        expect(swofty_f1m_guard_decode(bad.data(), bad.size(), &base, &disp) == 0,
               "a register operand, a rip-relative one, a SIB, a store, a negative offset and a call are not the guarded load");
    expect(swofty_f1m_guard_decode(STEAM_R13, 2, &base, &disp) == 0 && swofty_f1m_guard_decode(STEAM_R13, 7, &base, &disp) == 0,
           "a cut instruction does not decode");
}

static void repair()
{
    auto r = regs_with(13, 0);
    expect(swofty_f1m_guard_repair(&r, STEAM_R13, sizeof STEAM_R13, 0x110, STANDIN) == 1 && r.reg[13] == STANDIN,
           "a null r13 read at 0x110 gets the stand-in");
    for (int i = 0; i < SWOFTY_F1M_GUARD_REGS; i++)
        if (i != 13)
            expect(r.reg[i] == 0x1000 + static_cast<uint64_t>(i), "no other register changes");
    auto s = regs_with(7, 0);
    expect(swofty_f1m_guard_repair(&s, EPIC10_RDI, sizeof EPIC10_RDI, 0x110, STANDIN) == 1 && s.reg[7] == STANDIN,
           "a null rdi on Epic 1.10.0 gets it too");
    auto later = bytes({0x41, 0x0f, 0xb6, 0xbd, 0x11, 0x01, 0x00, 0x00});
    auto t = regs_with(13, 0);
    expect(swofty_f1m_guard_repair(&t, later.data(), later.size(), 0x111, STANDIN) == 1 && t.reg[13] == STANDIN,
           "the next two compound loads (+0x111, +0x112) are repaired the same way");
    auto u = regs_with(13, STANDIN);
    expect(swofty_f1m_guard_repair(&u, STEAM_R13, sizeof STEAM_R13, 0x110, STANDIN) == 0,
           "a register that is not null is not touched: a fault with the stand-in in place is the game's own");
    auto v = regs_with(13, 0);
    expect(swofty_f1m_guard_repair(&v, STEAM_R13, sizeof STEAM_R13, 0x118, STANDIN) == 0 &&
               swofty_f1m_guard_repair(&v, STEAM_R13, sizeof STEAM_R13, 0, STANDIN) == 0 &&
               swofty_f1m_guard_repair(&v, STEAM_R13, sizeof STEAM_R13, 0x7ffe0000, STANDIN) == 0 && v.reg[13] == 0,
           "a fault on any other address than the instruction's offset is not it");
    auto big = bytes({0x41, 0x0f, 0xb6, 0xbd, 0xd0, 0x01, 0x00, 0x00});
    auto w = regs_with(13, 0);
    expect(swofty_f1m_guard_repair(&w, big.data(), big.size(), 0x1d0, STANDIN) == 0,
           "an offset past the entry is not a field of it");
    auto sib = bytes({0x8b, 0x84, 0x24, 0x10, 0x00, 0x00, 0x00});
    auto x = regs_with(4, 0);
    expect(swofty_f1m_guard_repair(&x, sib.data(), sib.size(), 0x10, STANDIN) == 0 && x.reg[4] == 0,
           "a load through the stack pointer (a SIB) is not repaired");
    auto junk = bytes({0x90, 0x90});
    auto y = regs_with(13, 0);
    expect(swofty_f1m_guard_repair(&y, junk.data(), junk.size(), 0x110, STANDIN) == 0, "bytes that are not a load do nothing");
    expect(SWOFTY_F1M_GUARD_STANDIN_BYTES > 0x112 && SWOFTY_F1M_GUARD_DISP_MAX <= SWOFTY_F1M_GUARD_STANDIN_BYTES,
           "the stand-in covers every offset the guard accepts");
}

int main()
{
    decode();
    repair();
    return check::done("f1m track guard");
}
