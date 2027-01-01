// Host test for the core's wide capacity accessors (native/src/core/capacity/wide_logic.hpp): the in-place REX.W
// widening, the 64-bit re-encoding of a 32-bit mask operation and the stub a hooked one runs from. Built and run by
// native/test/run_tests.sh wide_accessor.
//
// The bytes are Steam 1.0.145 instructions on the AiManager's vehicle masks (+0x88, +0x90, +0x98): Ai_Manager_Update
// (0x140605410) and Ai_AiSystem_ResetDevToolState (0x140604d70); the moved frame locals and the pair constant are the
// HumanAttemptingDivebomb test's Evaluate (0x14064b180).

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

// The instruction at b decodes as `m` on `width` bits with a memory operand [base + disp] of `size` bits, or with no
// memory operand when base is ZYDIS_REGISTER_NONE; its length goes to len.
static bool decodes_as(const uint8_t *b, size_t n, ZydisMnemonic m, uint16_t width, ZydisRegister base, int64_t disp,
                       uint16_t size, size_t *len = nullptr)
{
    ZydisDecodedInstruction i;
    ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
    if (!hk::decode(b, n, i, ops) || i.mnemonic != m || i.operand_width != width)
        return false;
    if (len)
        *len = i.length;
    for (int k = 0; k < i.operand_count_visible; k++)
        if (ops[k].type == ZYDIS_OPERAND_TYPE_MEMORY)
            return ops[k].mem.base == base && ops[k].mem.index == ZYDIS_REGISTER_NONE && ops[k].mem.disp.value == disp &&
                   ops[k].size == size;
    return base == ZYDIS_REGISTER_NONE;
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

// Evaluate's car loop accumulator [rsp+0x14] (its next dword is the low half of the qword at [rsp+0x18]) moves to
// [rsp+0x0], and its copy of the test's +0x58 mask [rsp+0x44] (next to the qword at [rsp+0x48]) to [rsp+0xa0].
static void slot_tests()
{
    const wd::Slot acc{0, 0x14, 0x0}, old{0, 0x44, 0xa0};
    Code or_acc{0x44, 0x09, 0x64, 0x24, 0x14};
    hk::Encoded e = wd::widen(or_acc.b, sizeof or_acc.b, &acc);
    expect(e.ok && e.original == 5 && decodes_as(e.bytes, e.length, ZYDIS_MNEMONIC_OR, 64, ZYDIS_REGISTER_RSP, 0, 64),
           "or [rsp+0x14], r12d moves and widens to or qword [rsp], r12");
    Code test_old{0x44, 0x85, 0x64, 0x24, 0x44};
    e = wd::widen(test_old.b, sizeof test_old.b, &old);
    expect(e.ok && decodes_as(e.bytes, e.length, ZYDIS_MNEMONIC_TEST, 64, ZYDIS_REGISTER_RSP, 0xa0, 64),
           "test [rsp+0x44], r12d moves and widens to test qword [rsp+0xa0], r12 (a longer displacement)");
    Code clear_acc{0xc7, 0x44, 0x24, 0x14, 0x00, 0x00, 0x00, 0x00};
    e = wd::widen(clear_acc.b, sizeof clear_acc.b, &acc);
    expect(e.ok && decodes_as(e.bytes, e.length, ZYDIS_MNEMONIC_MOV, 64, ZYDIS_REGISTER_RSP, 0, 64),
           "mov dword [rsp+0x14], 0 moves and widens to mov qword [rsp], 0");
    const wd::Slot wrong{0, 0x10, 0x0};
    e = wd::widen(or_acc.b, sizeof or_acc.b, &wrong);
    expect(!e.ok && std::strstr(e.error, "frame local"), "a slot whose old offset is not the instruction's is refused");
    Code not_frame{0x44, 0x09, 0x60, 0x14};
    e = wd::widen(not_frame.b, sizeof not_frame.b, &acc);
    expect(!e.ok && std::strstr(e.error, "frame local"), "a slot on an operand not based on rsp is refused");
    Code add64{0x48, 0x01, 0x44, 0x24, 0x14};
    e = wd::widen(add64.b, sizeof add64.b, &acc);
    expect(!e.ok && std::strstr(e.error, "64 bits"), "a slot on a 64-bit instruction is refused");

    Code pair{0x48, 0xba, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00};
    e = wd::widen(pair.b, sizeof pair.b);
    expect(e.ok && e.original == 10 && decodes_as(e.bytes, e.length, ZYDIS_MNEMONIC_MOV, 32, ZYDIS_REGISTER_NONE, 0, 0),
           "movabs rdx, 0x2000000000 (a {0, 32} pair) loads its mask alone: mov edx, 0");
    Code pair_bits{0x48, 0xb9, 0x05, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00};
    e = wd::widen(pair_bits.b, sizeof pair_bits.b);
    ZydisDecodedInstruction i;
    ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
    expect(e.ok && hk::decode(e.bytes, e.length, i, ops) && i.operand_width == 32 && ops[0].reg.value == ZYDIS_REGISTER_ECX &&
               ops[1].imm.value.u == 5,
           "movabs rcx, 0x2000000005 loads mov ecx, 5");
    Code other{0x48, 0xba, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00, 0x00, 0x00};
    e = wd::widen(other.b, sizeof other.b);
    expect(bytes_are(e, {0x48, 0xba, 0x00, 0x00, 0x00, 0x00, 0x21, 0x00, 0x00, 0x00}),
           "a movabs whose upper dword is not the pair's 32 is copied as it is");

    // Evaluate+0x172: mov ecx, [rax+0x58]; mov [rsp+0x44], ecx; mov dword [rsp+0x14], 0, then a rip-relative vmovss.
    Code copy{0x8b, 0x48, 0x58, 0x89, 0x4c, 0x24, 0x44, 0xc7, 0x44, 0x24, 0x14, 0x00,
              0x00, 0x00, 0x00, 0xc5, 0xfa, 0x10, 0x05, 0x0f, 0x8f, 0xd3, 0x04};
    const uint64_t at = 0x14064b2f2;
    const uint64_t listed[] = {at, at + 3, at + 7};
    const wd::Slot moved[] = {{at + 3, 0x44, 0xa0}, {at + 7, 0x14, 0x0}};
    cap::extstub::Stub s = wd::run(copy.b, sizeof copy.b, at, 7, listed, moved);
    size_t a = 0, b = 0, c = 0;
    const bool first = s.ok && decodes_as(s.bytes, s.length, ZYDIS_MNEMONIC_MOV, 64, ZYDIS_REGISTER_RAX, 0x58, 64, &a);
    const bool second = first && decodes_as(s.bytes + a, s.length - a, ZYDIS_MNEMONIC_MOV, 64, ZYDIS_REGISTER_RSP, 0xa0, 64, &b);
    const bool third =
        second && decodes_as(s.bytes + a + b, s.length - a - b, ZYDIS_MNEMONIC_MOV, 64, ZYDIS_REGISTER_RSP, 0, 64, &c);
    expect(third && s.original == 15,
           "the run loads the 64-bit mask, stores it at [rsp+0xa0] and clears the qword at [rsp], one listed store past "
           "its span");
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

    // Ai_BehaviourTestAlongsideRecursive_MarkReachable 0x140622e34: bt edx, ecx; jae 0x140622eb6, under one hook.
    Code bt_jae{0x0f, 0xa3, 0xca, 0x73, 0x7d};
    const uint64_t bt_only[] = {0x140622e34};
    s = wd::run(bt_jae.b, sizeof bt_jae.b, 0x140622e34, 5, bt_only);
    expect(stub_starts(s, {0x48, 0x0f, 0xa3, 0xca, 0x72, 0x0e, 0xff, 0x25, 0, 0, 0, 0, 0xb6, 0x2e, 0x62, 0x40, 0x01, 0, 0, 0}) &&
               s.original == 5,
           "a covered jae becomes jb over an absolute jump to its target, and the run takes the whole span");
    // Ai_Lateral_AddOpponentIntervals 0x140666024: test edx, eax; jne 0x140665ff0; mov rbp, [r13+0xa8].
    Code test_jne{0x85, 0xc2, 0x75, 0xc8, 0x49, 0x8b, 0xad, 0xa8, 0x00, 0x00, 0x00};
    const uint64_t test_only[] = {0x140666024};
    s = wd::run(test_jne.b, sizeof test_jne.b, 0x140666024, 11, test_only);
    expect(stub_starts(s, {0x48, 0x85, 0xc2, 0x74, 0x0e, 0xff, 0x25, 0,    0,    0,    0,    0xf0, 0x5f,
                           0x66, 0x40, 0x01, 0,    0,    0,    0x49, 0x8b, 0xad, 0xa8, 0x00, 0x00, 0x00}) &&
               s.original == 11,
           "a jcc in the middle of the span is re-encoded and what follows it in the span is copied");
    // Ai_BehaviourTestBlock_Evaluate 0x140625a0a: cmp dword [rax+0x50], 0; jmp 0x140625a24.
    Code cmp_jmp{0x83, 0x78, 0x50, 0x00, 0xeb, 0x14, 0x83, 0x78, 0x58, 0x00};
    const uint64_t cmp_and_next[] = {0x140625a0a, 0x140625a10};
    s = wd::run(cmp_jmp.b, sizeof cmp_jmp.b, 0x140625a0a, 6, cmp_and_next);
    expect(stub_starts(s, {0x48, 0x83, 0x78, 0x50, 0x00, 0xff, 0x25, 0, 0, 0, 0, 0x24, 0x5a, 0x62, 0x40, 0x01, 0, 0, 0}) &&
               s.original == 6,
           "a jmp ending the span becomes an absolute jump and the run stops there");
    // Ai_BehaviourTestAlongside_Evaluate 0x140621e98: mov r15d, 1; mov ecx, r14d; shl r15d, cl; or [rdi+0x58], r15d;
    // mov eax, [rdi+0x50], whose next instruction is a branch target, so the run starts four instructions before it.
    Code evaluate{0x41, 0xbf, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xf1, 0x41, 0xd3, 0xe7,
                  0x44, 0x09, 0x7f, 0x58, 0x8b, 0x47, 0x50, 0x49, 0x8b, 0x4c, 0x34, 0x18};
    const uint64_t evaluate_run[] = {0x140621e98, 0x140621e9e, 0x140621ea1, 0x140621ea4, 0x140621ea8};
    s = wd::run(evaluate.b, sizeof evaluate.b, 0x140621e98, 6, evaluate_run);
    expect(stub_starts(s, {0x49, 0xc7, 0xc7, 0x01, 0x00, 0x00, 0x00, 0x4c, 0x89, 0xf1, 0x49,
                           0xd3, 0xe7, 0x4c, 0x09, 0x7f, 0x58, 0x48, 0x8b, 0x47, 0x50}) &&
               s.original == 19,
           "a run started by a widened mov of 1 reaches a load four instructions on and returns at the branch target");
    Code jmp_mid{0xd3, 0xe2, 0xeb, 0x01, 0x90, 0x90, 0x90};
    const uint64_t shl_only[] = {0x5000};
    s = wd::run(jmp_mid.b, sizeof jmp_mid.b, 0x5000, 5, shl_only);
    expect(!s.ok && std::strstr(s.error, "re-encode"), "a jmp that does not end the span is refused");
    Code jrcxz{0xd3, 0xe2, 0xe3, 0x01, 0x90, 0x90, 0x90};
    s = wd::run(jrcxz.b, sizeof jrcxz.b, 0x5000, 5, shl_only);
    expect(!s.ok && std::strstr(s.error, "re-encode"), "a jrcxz has no inverted form: refused");
    Code call{0xd3, 0xe2, 0xe8, 0x00, 0x00, 0x00, 0x00};
    s = wd::run(call.b, sizeof call.b, 0x5000, 7, shl_only);
    expect(!s.ok && std::strstr(s.error, "re-encode"), "a call is refused");
}

#if defined(__x86_64__) && defined(__linux__)

// A stub run for real: copied into an executable page with its jump back aimed at a ret, called with rbx, rcx and rdx
// set and read back.
struct Regs {
    uint64_t rbx = 0, rcx = 0, rdx = 0;
};

// The executable page the stubs run from, with a landing at TAKEN for a re-encoded jump that is taken: mov rdx, 0x77;
// ret.
static constexpr size_t TAKEN = 0x800;

static uint8_t *exec_page()
{
    static uint8_t *page = [] {
        auto *p =
            static_cast<uint8_t *>(mmap(nullptr, 4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (p != MAP_FAILED) {
            static constexpr uint8_t LANDING[] = {0x48, 0xc7, 0xc2, 0x77, 0x00, 0x00, 0x00, 0xc3};
            std::memcpy(p + TAKEN, LANDING, sizeof LANDING);
        }
        return p;
    }();
    return page;
}

static Regs execute(const cap::extstub::Stub &s, Regs r)
{
    uint8_t *page = exec_page();
    if (page == MAP_FAILED || !s.ok)
        return {};
    std::memcpy(page, s.bytes, s.length);
    page[s.length] = 0xc3;
    uint64_t back = reinterpret_cast<uint64_t>(page + s.length);
    std::memcpy(page + s.back, &back, sizeof back);
    __builtin___clear_cache(reinterpret_cast<char *>(page), reinterpret_cast<char *>(page + TAKEN + 8));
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

    // bt edx, ecx; jae +0x10, sited so that its target is the landing: taken it sets rdx to 0x77, not taken it returns
    // through the jump back with rdx as it was.
    if (exec_page() == MAP_FAILED)
        return;
    Code bt_jae{0x0f, 0xa3, 0xca, 0x73, 0x10};
    const uint64_t bt_at = reinterpret_cast<uint64_t>(exec_page()) + TAKEN - 0x15;
    const uint64_t bt_only[] = {bt_at};
    cap::extstub::Stub b = wd::run(bt_jae.b, sizeof bt_jae.b, bt_at, 5, bt_only);
    out = execute(b, {.rcx = 40, .rdx = 1ull << 40});
    expect(b.ok && out.rdx == 1ull << 40, "id 40's bit is set: the widened bt sets CF and the jae is not taken");
    out = execute(b, {.rcx = 8, .rdx = 1ull << 40});
    expect(b.ok && out.rdx == 0x77, "id 8's bit is clear (no aliasing onto id 40): the jae is taken to its target");
    Code movabs{0x48, 0xba, 0x00, 0x00, 0x00, 0x00, 0x20, 0x00, 0x00, 0x00};
    const uint64_t pair_only[] = {0x5000};
    cap::extstub::Stub p = wd::run(movabs.b, sizeof movabs.b, 0x5000, 10, pair_only);
    out = execute(p, {.rdx = 0xffffffffffffffffull});
    expect(p.ok && p.original == 10 && out.rdx == 0, "the pair's stub leaves rdx 0, with no 32 in its upper half");
    Code test_jmp{0x85, 0xd2, 0xeb, 0x10};
    const uint64_t jmp_at = reinterpret_cast<uint64_t>(exec_page()) + TAKEN - 0x14;
    const uint64_t test_only[] = {jmp_at};
    cap::extstub::Stub t = wd::run(test_jmp.b, sizeof test_jmp.b, jmp_at, 4, test_only);
    out = execute(t, {.rdx = 1ull << 40});
    expect(t.ok && out.rdx == 0x77, "a re-encoded jmp always goes to its target");
}

#endif

int main()
{
    flip_tests();
    widen_tests();
    slot_tests();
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
