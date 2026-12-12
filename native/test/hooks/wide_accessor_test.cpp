// Host test for the core's wide capacity accessors (native/src/core/capacity/wide_logic.hpp): the in-place REX.W
// widening, the 64-bit re-encoding of a 32-bit mask operation and the stub a hooked one runs from. Built and run by
// native/test/run_tests.sh wide_accessor.
//
// The bytes are Steam 1.0.145 instructions on the AiManager's vehicle masks (+0x88, +0x90, +0x98): Ai_Manager_Update
// (0x140605410) and Ai_AiSystem_ResetDevToolState (0x140604d70).

#include "core/capacity/wide_logic.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <string>
#include <vector>

#if defined(__x86_64__) && defined(__linux__)
#include <sys/mman.h>
#endif

namespace cap = swofty_core::capacity;
namespace hk = swofty_core::capacity::hooked;
namespace wd = swofty_core::capacity::wide;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

struct Code {
    uint8_t b[64] = {};
    size_t n = 0;
    Code(std::initializer_list<uint8_t> bytes)
    {
        std::memset(b, 0xcc, sizeof b);
        for (uint8_t x : bytes)
            b[n++] = x;
    }
};

static bool bytes_are(const hk::Encoded &e, std::initializer_list<uint8_t> want)
{
    return e.ok && e.length == want.size() && std::memcmp(e.bytes, want.begin(), want.size()) == 0;
}

static bool stub_starts(const cap::extstub::Stub &s, std::initializer_list<uint8_t> want)
{
    static constexpr uint8_t JUMP_ABS[6] = {0xff, 0x25, 0, 0, 0, 0};
    return s.ok && s.length == want.size() + 14 && std::memcmp(s.bytes, want.begin(), want.size()) == 0 &&
           std::memcmp(s.bytes + want.size(), JUMP_ABS, 6) == 0 && s.back == want.size() + 6;
}

static void flip_tests()
{
    Code load{0x44, 0x8b, 0x86, 0x88, 0x00, 0x00, 0x00};
    wd::Flip f = wd::flip(load.b, sizeof load.b);
    expect(f.ok && f.offset == 0 && f.rex == 0x4c, "mov r8d, [rsi+0x88] widens in place to mov r8, [rsi+0x88]");
    Code bt{0x41, 0x0f, 0xa3, 0xc8};
    f = wd::flip(bt.b, sizeof bt.b);
    expect(f.ok && f.offset == 0 && f.rex == 0x49, "bt r8d, ecx widens in place to bt r8, rcx");
    Code shl{0x41, 0xd3, 0xe1};
    f = wd::flip(shl.b, sizeof shl.b);
    expect(f.ok && f.rex == 0x49, "shl r9d, cl widens in place to shl r9, cl");
    Code store{0x44, 0x89, 0x84, 0x24, 0x88, 0x00, 0x00, 0x00};
    f = wd::flip(store.b, sizeof store.b);
    expect(f.ok && f.rex == 0x4c, "mov [rsp+0x88], r8d widens in place to a qword store");
    Code mov_imm{0x41, 0xb9, 0x01, 0x00, 0x00, 0x00};
    f = wd::flip(mov_imm.b, sizeof mov_imm.b);
    expect(!f.ok && std::strstr(f.error, "in place"), "mov r9d, 1 does not: REX.W makes it a mov of an imm64");
    Code and_mem{0x21, 0x96, 0x98, 0x00, 0x00, 0x00};
    f = wd::flip(and_mem.b, sizeof and_mem.b);
    expect(!f.ok && std::strstr(f.error, "REX"), "and [rsi+0x98], edx has no REX prefix to set");
    Code wide{0x4c, 0x8b, 0x86, 0x88, 0x00, 0x00, 0x00};
    f = wd::flip(wide.b, sizeof wide.b);
    expect(!f.ok && std::strstr(f.error, "32-bit"), "a 64-bit load is not widened again");
    Code byte_op{0x41, 0x80, 0xf8, 0x1a};
    f = wd::flip(byte_op.b, sizeof byte_op.b);
    expect(!f.ok && std::strstr(f.error, "32-bit"), "an 8-bit compare is not a mask operation");
}

static void widen_tests()
{
    Code shl{0xd3, 0xe2};
    hk::Encoded e = wd::widen(shl.b, sizeof shl.b);
    expect(bytes_are(e, {0x48, 0xd3, 0xe2}) && e.original == 2, "shl edx, cl re-encodes as shl rdx, cl");
    Code not_edx{0xf7, 0xd2};
    expect(bytes_are(wd::widen(not_edx.b, sizeof not_edx.b), {0x48, 0xf7, 0xd2}), "not edx re-encodes as not rdx");
    Code and_mem{0x21, 0x96, 0x98, 0x00, 0x00, 0x00};
    expect(bytes_are(wd::widen(and_mem.b, sizeof and_mem.b), {0x48, 0x21, 0x96, 0x98, 0x00, 0x00, 0x00}),
           "and [rsi+0x98], edx re-encodes as and [rsi+0x98], rdx");
    Code test_mem{0x85, 0x96, 0x90, 0x00, 0x00, 0x00};
    expect(bytes_are(wd::widen(test_mem.b, sizeof test_mem.b), {0x48, 0x85, 0x96, 0x90, 0x00, 0x00, 0x00}),
           "test [rsi+0x90], edx re-encodes as test [rsi+0x90], rdx");
    Code clear{0xc7, 0x86, 0x88, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    expect(bytes_are(wd::widen(clear.b, sizeof clear.b), {0x48, 0xc7, 0x86, 0x88, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}),
           "mov dword [rsi+0x88], 0 re-encodes as mov qword [rsi+0x88], 0");
    Code all{0xc7, 0x81, 0x88, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff};
    expect(bytes_are(wd::widen(all.b, sizeof all.b), {0x48, 0xc7, 0x81, 0x88, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff}),
           "mov dword [rcx+0x88], 0xffffffff (every vehicle) re-encodes as mov qword [rcx+0x88], -1");
    Code and_imm{0x83, 0xe0, 0xfe};
    expect(bytes_are(wd::widen(and_imm.b, sizeof and_imm.b), {0x48, 0x83, 0xe0, 0xfe}),
           "and eax, 0xfffffffe keeps the upper half: and rax, -2");
    Code or_top{0x81, 0x88, 0x90, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80};
    e = wd::widen(or_top.b, sizeof or_top.b);
    expect(!e.ok && std::strstr(e.error, "bit 31"), "or with bit 31 set would set the whole upper half: refused");
    Code mov_mask{0xb8, 0x00, 0x00, 0x00, 0x80};
    e = wd::widen(mov_mask.b, sizeof mov_mask.b);
    expect(!e.ok && std::strstr(e.error, "bit 31"), "mov eax, 0x80000000 would sign-extend: refused");
    Code mov_one{0xba, 0x01, 0x00, 0x00, 0x00};
    expect(bytes_are(wd::widen(mov_one.b, sizeof mov_one.b), {0x48, 0xc7, 0xc2, 0x01, 0x00, 0x00, 0x00}),
           "mov edx, 1 re-encodes as mov rdx, 1");
    Code rip{0x09, 0x15, 0x10, 0x00, 0x00, 0x00};
    e = wd::widen(rip.b, sizeof rip.b);
    expect(!e.ok && std::strstr(e.error, "rip-relative"), "a rip-relative operation cannot go in a stub");
    Code jae{0x0f, 0x83, 0xb6, 0x00, 0x00, 0x00};
    e = wd::widen(jae.b, sizeof jae.b);
    expect(!e.ok, "a branch is refused");
    Code movzx{0x40, 0x0f, 0xb6, 0xcf};
    e = wd::widen(movzx.b, sizeof movzx.b);
    expect(bytes_are(e, {0x48, 0x0f, 0xb6, 0xcf}), "movzx ecx, dil re-encodes as movzx rcx, dil");
    Code add64{0x48, 0x01, 0xc2};
    e = wd::widen(add64.b, sizeof add64.b);
    expect(bytes_are(e, {0x48, 0x01, 0xc2}) && e.original == 3, "add rdx, rax already runs on 64 bits: copied as it is");
    Code rip64{0x48, 0x8b, 0x05, 0x10, 0x00, 0x00, 0x00};
    e = wd::widen(rip64.b, sizeof rip64.b);
    expect(!e.ok && std::strstr(e.error, "rip-relative"), "a rip-relative 64-bit one cannot go in a stub either");
    Code movzx_bh{0x0f, 0xb6, 0xcf};
    e = wd::widen(movzx_bh.b, sizeof movzx_bh.b);
    expect(!e.ok, "movzx ecx, bh has no 64-bit form (a REX prefix makes bh dil): refused");
}

// Ai_Manager_Update's reset test: shl edx, cl at 0x14060556e, then bt r8d, ecx (0x140605570) and jae.
static void run_tests()
{
    Code test{0xd3, 0xe2, 0x41, 0x0f, 0xa3, 0xc8, 0x0f, 0x83, 0xb6, 0x00, 0x00, 0x00};
    const uint64_t at = 0x14060556e;
    const uint64_t both[] = {0x14060556e, 0x140605570};
    cap::extstub::Stub s = wd::run(test.b, sizeof test.b, at, 6, both);
    expect(stub_starts(s, {0x48, 0xd3, 0xe2, 0x49, 0x0f, 0xa3, 0xc8}) && s.original == 6,
           "a hook over shl and bt widens both and returns past them");
    const uint64_t first[] = {0x14060556e};
    s = wd::run(test.b, sizeof test.b, at, 6, first);
    expect(stub_starts(s, {0x48, 0xd3, 0xe2}) && s.original == 2,
           "the stub ends after the last wide instruction; the rest runs in the trampoline");
    const uint64_t later[] = {0x140605570};
    s = wd::run(test.b, sizeof test.b, at, 6, later);
    expect(!s.ok && std::strstr(s.error, "not one of"), "the hooked site must be a wide accessor");
    const uint64_t inside[] = {0x14060556e, 0x140605571};
    s = wd::run(test.b, sizeof test.b, at, 6, inside);
    expect(!s.ok && std::strstr(s.error, "start"), "a wide accessor inside a covered instruction is refused");

    Code rip_between{0xd3, 0xe2, 0x8b, 0x05, 0x10, 0x00, 0x00, 0x00, 0x09, 0x53, 0x10};
    const uint64_t around[] = {0x1000, 0x1008};
    s = wd::run(rip_between.b, sizeof rip_between.b, 0x1000, 11, around);
    expect(!s.ok && std::strstr(s.error, "rip-relative"), "a copied rip-relative instruction before a wide one is refused");

    Code with_copy{0xba, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe2, 0x09, 0x53, 0x10};
    const uint64_t run_wide[] = {0x1000, 0x1005, 0x1007};
    s = wd::run(with_copy.b, sizeof with_copy.b, 0x1000, 10, run_wide);
    expect(stub_starts(s, {0x48, 0xc7, 0xc2, 0x01, 0x00, 0x00, 0x00, 0x48, 0xd3, 0xe2, 0x48, 0x09, 0x53, 0x10}) &&
               s.original == 10,
           "a longer run re-encodes every listed instruction");
    Code mov_first{0xd3, 0xe2, 0x09, 0x53, 0x10, 0xba, 0x01, 0x00, 0x00, 0x00};
    const uint64_t shl_or[] = {0x1000, 0x1002};
    s = wd::run(mov_first.b, sizeof mov_first.b, 0x1000, 5, shl_or);
    expect(stub_starts(s, {0x48, 0xd3, 0xe2, 0x48, 0x09, 0x53, 0x10}) && s.original == 5, "shl and or widen together");

    // Sess_ControllerSystem_ApplyRecord 0x14389cce5: mov eax, [rax+0x98], then bt eax, ebx right before its jae.
    Code load_bt{0x8b, 0x80, 0x98, 0x00, 0x00, 0x00, 0x0f, 0xa3, 0xd8, 0x0f, 0x83, 0x67, 0x01, 0x00, 0x00};
    const uint64_t load_and_bt[] = {0x14389cce5, 0x14389cceb};
    s = wd::run(load_bt.b, sizeof load_bt.b, 0x14389cce5, 6, load_and_bt);
    expect(stub_starts(s, {0x48, 0x8b, 0x80, 0x98, 0x00, 0x00, 0x00, 0x48, 0x0f, 0xa3, 0xd8}) && s.original == 9,
           "a listed bt right after the span joins the run, which returns past it");
    const uint64_t load_only[] = {0x14389cce5};
    s = wd::run(load_bt.b, sizeof load_bt.b, 0x14389cce5, 6, load_only);
    expect(stub_starts(s, {0x48, 0x8b, 0x80, 0x98, 0x00, 0x00, 0x00}) && s.original == 6,
           "an unlisted instruction after the span stays in the game's bytes");
    const uint64_t skip_middle[] = {0x14060556e, 0x140605574};
    Code middle{0xd3, 0xe2, 0x41, 0x0f, 0xa3, 0xc8, 0x0f, 0xa3, 0xd8, 0x0f, 0x83, 0xb6, 0x00, 0x00, 0x00};
    s = wd::run(middle.b, sizeof middle.b, 0x14060556e, 6, skip_middle);
    expect(stub_starts(s, {0x48, 0xd3, 0xe2, 0x41, 0x0f, 0xa3, 0xc8, 0x48, 0x0f, 0xa3, 0xd8}) && s.original == 9,
           "a run past the span takes the whole span, copying what is not listed");
    Code chain{0xd3, 0xe2, 0xf7, 0xd2, 0xf7, 0xd2, 0xf7, 0xd2, 0xf7, 0xd2, 0xf7, 0xd2, 0xf7, 0xd2, 0xf7, 0xd2};
    const uint64_t every[] = {0x3000, 0x3002, 0x3004, 0x3006, 0x3008, 0x300a, 0x300c, 0x300e};
    s = wd::run(chain.b, sizeof chain.b, 0x3000, 6, every);
    expect(s.ok && s.original == 6 + 2 * wd::MAX_BEYOND, "a run takes at most MAX_BEYOND instructions past the span");

    // Ai_SpeedLimit_Contrib_Reason0F 0x140669f3b: add rdx, rax; mov eax, [rdx]; bt ecx, eax right before its jb. The bt
    // has no room for a hook, so the listed add (already 64-bit) starts the run.
    Code add_bt{0x48, 0x01, 0xc2, 0x8b, 0x02, 0x0f, 0xa3, 0xc1, 0x0f, 0x82, 0x89, 0x00, 0x00, 0x00};
    const uint64_t add_and_bt[] = {0x140669f3b, 0x140669f40};
    s = wd::run(add_bt.b, sizeof add_bt.b, 0x140669f3b, 5, add_and_bt);
    expect(stub_starts(s, {0x48, 0x01, 0xc2, 0x8b, 0x02, 0x48, 0x0f, 0xa3, 0xc1}) && s.original == 8,
           "a listed 64-bit add starts the run of the bt after it and is copied as it is");
}

#if defined(__x86_64__) && defined(__linux__)

// A stub run for real: copied into an executable page with its jump back aimed at a ret, called with rbx, rcx and rdx
// set and read back.
struct Regs {
    uint64_t rbx = 0, rcx = 0, rdx = 0;
};

static Regs execute(const cap::extstub::Stub &s, Regs r)
{
    static uint8_t *page =
        static_cast<uint8_t *>(mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (page == MAP_FAILED || !s.ok)
        return {};
    std::memcpy(page, s.bytes, s.length);
    page[s.length] = 0xc3;
    uint64_t back = reinterpret_cast<uint64_t>(page + s.length);
    std::memcpy(page + s.back, &back, sizeof back);
    __builtin___clear_cache(reinterpret_cast<char *>(page), reinterpret_cast<char *>(page + s.length + 1));
    asm volatile("push %%rsi\n\t"
                 "mov 0(%%rsi), %%rbx\n\t"
                 "mov 8(%%rsi), %%rcx\n\t"
                 "mov 16(%%rsi), %%rdx\n\t"
                 "call *%%rdi\n\t"
                 "pop %%rsi\n\t"
                 "mov %%rbx, 0(%%rsi)\n\t"
                 "mov %%rcx, 8(%%rsi)\n\t"
                 "mov %%rdx, 16(%%rsi)"
                 :
                 : "S"(&r), "D"(page)
                 : "rax", "rbx", "rcx", "rdx", "memory", "cc");
    return r;
}

// mov edx, 1; shl edx, cl; or [rbx+0x10], edx: the stock mask set (Ai_Manager_Update 0x14060578f), which ids 32 and up
// alias onto bits 0 to 31; its widened stub sets their own bits.
static void execute_tests()
{
    Code set{0xba, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe2, 0x09, 0x53, 0x10};
    const uint64_t wide[] = {0x1005, 0x1007};
    cap::extstub::Stub s = wd::run(set.b + 5, sizeof set.b - 5, 0x1005, 5, wide);
    uint64_t mask[4] = {};
    for (uint64_t id : {3ull, 31ull, 32ull, 40ull, 63ull}) {
        execute(s, {.rbx = reinterpret_cast<uint64_t>(mask), .rcx = id, .rdx = 1});
    }
    expect(mask[2] == ((1ull << 3) | (1ull << 31) | (1ull << 32) | (1ull << 40) | (1ull << 63)),
           "the widened stub sets bits 32 to 63 for ids 32 to 63 and leaves 0 to 31 to ids 0 to 31");
    Code clear{0xf7, 0xd2, 0x21, 0x53, 0x10};
    const uint64_t pair[] = {0x2000, 0x2002};
    cap::extstub::Stub c = wd::run(clear.b, sizeof clear.b, 0x2000, 5, pair);
    execute(c, {.rbx = reinterpret_cast<uint64_t>(mask), .rdx = 1ull << 40});
    expect(mask[2] == ((1ull << 3) | (1ull << 31) | (1ull << 32) | (1ull << 63)), "not and and clear id 40's bit only");
    Code past{0x8b, 0x53, 0x10, 0x89, 0xc0, 0xd3, 0xea};
    const uint64_t load_shift[] = {0x3000, 0x3005};
    cap::extstub::Stub r = wd::run(past.b, sizeof past.b, 0x3000, 5, load_shift);
    uint64_t state[4] = {};
    state[2] = 1ull << 40;
    Regs out = execute(r, {.rbx = reinterpret_cast<uint64_t>(state), .rcx = 40});
    expect(r.original == 7 && out.rdx == 1, "a run past the span runs the listed shift on the 64-bit mask");
    Code lead{0x48, 0x01, 0xca, 0x8b, 0x0a, 0xd3, 0xeb};
    const uint64_t add_shift[] = {0x4000, 0x4005};
    cap::extstub::Stub l = wd::run(lead.b, sizeof lead.b, 0x4000, 5, add_shift);
    uint32_t ids[2] = {3, 40};
    out = execute(l, {.rbx = 1ull << 40, .rcx = sizeof ids[0], .rdx = reinterpret_cast<uint64_t>(ids)});
    expect(l.original == 7 && out.rbx == 1 && out.rcx == 40,
           "a run led by a 64-bit add loads the id and shifts the 64-bit mask by it");
}

#endif

int main()
{
    flip_tests();
    widen_tests();
    run_tests();
#if defined(__x86_64__) && defined(__linux__)
    execute_tests();
#endif
    if (failed) {
        std::printf("%d failed\n", failed);
        return 1;
    }
    std::printf("all passed\n");
    return 0;
}
