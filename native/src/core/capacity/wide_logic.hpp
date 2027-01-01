#pragma once

#include "core/capacity/extension_stub_logic.hpp"
#include "core/capacity/hooked_logic.hpp"

#include "Zydis.h"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>

// Wide accessors (Field::wide, lanes/COMMON.md "Shared mechanisms"): a 32-bit operation on a per-vehicle bit mask (one
// bit per vehicle id, so 32 ids) becomes the same operation on 64 bits, and ids 32 to 63 get bits of their own once the
// mask's next 4 bytes are its upper half. An instruction with a REX prefix widens in place by setting REX.W, when the
// result decodes as the same operation on 64 bits (same length, mnemonic, registers and address). Any other one runs
// from a core stub that an inline hook at the site jumps to: the stub holds the instructions the hook's jump covers up to
// the last of the plan's wide ones, those re-encoded on 64 bits and the rest copied as they are, then jumps to the hook's
// trampoline past its copy of them (or to the game's bytes past a run that goes on beyond the span). A widened immediate
// is sign-extended from 32 bits, so one with bit 31 set is taken only by `and` (a cleared bit stays cleared and the upper
// half is kept) and by a `mov` of all ones (every vehicle). Shift counts and bit indexes stay as they are. A listed
// instruction that already runs on 64 bits is copied as it is: it starts the run of a 32-bit one after it that has no
// room for a hook of its own (a `bt` right before its `jb`). A run may also cover a direct jump, which its stub re-encodes
// as an absolute one to the same target (run() below). Two kinds of listed instruction change more than their width.
// One that addresses a 32-bit frame local whose next 4 bytes hold another local names a Slot (Field::wide_slot): its
// widened form addresses 8 bytes at another offset from rsp, a part of the frame the function leaves unused on every
// path. A `mov r64, imm64` whose upper dword is 32 loads a {mask, 32} pair that a qword store writes over a mask and the
// dword after it; once that dword is the mask's upper half its 32 would set id 37's bit, so the stub loads the lower
// dword alone. No Windows calls, so the host unit test builds and runs the stubs.
namespace swofty_core::capacity::wide {

struct Flip {
    bool ok = false;
    char error[ERROR_SIZE] = {};
    uint8_t offset = 0;
    uint8_t rex = 0;
};

// A listed instruction on a moved frame local (Field::wide_slot): the one at `at` addresses [rsp + from], and its
// widened form the 8 bytes at [rsp + to].
struct Slot {
    uint64_t at = 0;
    int32_t from = 0;
    int32_t to = 0;
};

inline const Slot *slot_at(std::span<const Slot> slots, uint64_t at)
{
    for (const Slot &s : slots)
        if (s.at == at)
            return &s;
    return nullptr;
}

// The count a {mask, count} pair constant carries in its upper dword (each mask's constructor stores 32 after it).
inline constexpr uint64_t PAIR_COUNT = 32;

inline bool gpr32(ZydisRegister r) { return ZydisRegisterGetClass(r) == ZYDIS_REGCLASS_GPR32; }

inline ZydisRegister to64(ZydisRegister r)
{
    return gpr32(r) ? ZydisRegisterEncode(ZYDIS_REGCLASS_GPR64, ZyanU8(ZydisRegisterGetId(r))) : r;
}

inline bool counts(ZydisMnemonic m)
{
    switch (m) {
    case ZYDIS_MNEMONIC_SHL:
    case ZYDIS_MNEMONIC_SHR:
    case ZYDIS_MNEMONIC_SAR:
    case ZYDIS_MNEMONIC_ROL:
    case ZYDIS_MNEMONIC_ROR:
    case ZYDIS_MNEMONIC_BT:
    case ZYDIS_MNEMONIC_BTS:
    case ZYDIS_MNEMONIC_BTR:
    case ZYDIS_MNEMONIC_BTC:
        return true;
    default:
        return false;
    }
}

// The 64-bit value a widened immediate must have, or false when widening would change what it means.
inline bool widened_immediate(const ZydisDecodedInstruction &i, const ZydisDecodedOperand &o, uint64_t &want)
{
    if (o.imm.is_relative)
        return false;
    if (counts(i.mnemonic)) {
        want = o.imm.value.u;
        return true;
    }
    uint32_t v = uint32_t(o.imm.value.u);
    if (!(v & 0x80000000u)) {
        want = v;
        return true;
    }
    if (i.mnemonic != ZYDIS_MNEMONIC_AND && !(i.mnemonic == ZYDIS_MNEMONIC_MOV && v == 0xffffffffu))
        return false;
    want = uint64_t(int64_t(int32_t(v)));
    return true;
}

// Why the instruction cannot be widened before it is encoded, or nullptr.
inline const char *refused(const ZydisDecodedInstruction &i, const ZydisDecodedOperand *ops)
{
    if (i.operand_width != 32)
        return "is not a 32-bit operation";
    if (hooked::branches(i))
        return "branches, calls or returns";
    for (int k = 0; k < i.operand_count_visible; k++) {
        uint64_t want = 0;
        if (ops[k].type == ZYDIS_OPERAND_TYPE_IMMEDIATE && !widened_immediate(i, ops[k], want))
            return "has an immediate whose meaning changes on 64 bits (bit 31 set, not an and or a mov of all ones)";
    }
    return nullptr;
}

// True when w is a's operation on 64 bits: same mnemonic and operand kinds, each 32-bit general register its 64-bit
// register, each memory operand the same address (the slot's new offset from rsp for a moved local) with a 32-bit access
// now 64-bit, each immediate its widened value.
inline bool is_widened(const ZydisDecodedInstruction &a, const ZydisDecodedOperand *ao, const ZydisDecodedInstruction &w,
                       const ZydisDecodedOperand *wo, const Slot *slot = nullptr)
{
    if (a.mnemonic != w.mnemonic || a.operand_count_visible != w.operand_count_visible || a.operand_width != 32 ||
        w.operand_width != 64)
        return false;
    for (int k = 0; k < a.operand_count_visible; k++) {
        const ZydisDecodedOperand &x = ao[k], &y = wo[k];
        if (x.type != y.type)
            return false;
        switch (x.type) {
        case ZYDIS_OPERAND_TYPE_REGISTER:
            if (y.reg.value != to64(x.reg.value))
                return false;
            break;
        case ZYDIS_OPERAND_TYPE_MEMORY: {
            const int64_t disp = slot ? slot->to : x.mem.disp.value;
            if (x.mem.base != y.mem.base || x.mem.index != y.mem.index || x.mem.scale != y.mem.scale ||
                x.mem.segment != y.mem.segment || y.mem.disp.value != disp || y.size != (x.size == 32 ? 64 : x.size))
                return false;
            break;
        }
        case ZYDIS_OPERAND_TYPE_IMMEDIATE: {
            uint64_t want = 0;
            if (!widened_immediate(a, x, want) || y.imm.is_relative || y.imm.value.u != want)
                return false;
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

// The in-place widening of the instruction at code: its REX byte with W set, when that decodes as the same operation on
// 64 bits at the same length.
inline Flip flip(const uint8_t *code, size_t avail)
{
    Flip out;
    ZydisDecodedInstruction i;
    ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
    if (!hooked::decode(code, avail, i, ops))
        return hooked::failed(out, "does not decode");
    if (const char *why = refused(i, ops))
        return hooked::failed(out, why);
    if (!(i.attributes & ZYDIS_ATTRIB_HAS_REX))
        return hooked::failed(out, "has no REX prefix");
    uint8_t bytes[hooked::MAX_INSN] = {};
    std::memcpy(bytes, code, i.length);
    bytes[i.raw.rex.offset] |= 0x08;
    ZydisDecodedInstruction w;
    ZydisDecodedOperand wo[ZYDIS_MAX_OPERAND_COUNT];
    if (!hooked::decode(bytes, i.length, w, wo) || w.length != i.length || !is_widened(i, ops, w, wo))
        return hooked::failed(out, "does not widen in place (REX.W changes it otherwise)");
    out.offset = i.raw.rex.offset;
    out.rex = bytes[i.raw.rex.offset];
    out.ok = true;
    return out;
}

// A `mov r64, imm64` of a {mask, 32} pair: the `mov r32, imm32` of its lower dword, which zeroes the upper one.
inline hooked::Encoded pair_mask(const ZydisDecodedInstruction &i, const ZydisDecodedOperand *ops)
{
    hooked::Encoded out;
    out.original = i.length;
    const uint32_t mask = uint32_t(ops[1].imm.value.u);
    ZydisEncoderRequest req;
    std::memset(&req, 0, sizeof req);
    req.machine_mode = ZYDIS_MACHINE_MODE_LONG_64;
    req.mnemonic = ZYDIS_MNEMONIC_MOV;
    req.operand_count = 2;
    req.operands[0].type = ZYDIS_OPERAND_TYPE_REGISTER;
    req.operands[0].reg.value = ZydisRegisterEncode(ZYDIS_REGCLASS_GPR32, ZyanU8(ZydisRegisterGetId(ops[0].reg.value)));
    req.operands[1].type = ZYDIS_OPERAND_TYPE_IMMEDIATE;
    req.operands[1].imm.u = mask;
    ZyanUSize n = sizeof out.bytes;
    if (!ZYAN_SUCCESS(ZydisEncoderEncodeInstruction(&req, out.bytes, &n)))
        return hooked::failed(out, "its pair's mask does not encode");
    ZydisDecodedInstruction w;
    ZydisDecodedOperand wo[ZYDIS_MAX_OPERAND_COUNT];
    if (!hooked::decode(out.bytes, n, w, wo) || w.length != n || w.mnemonic != ZYDIS_MNEMONIC_MOV || w.operand_width != 32 ||
        wo[0].type != ZYDIS_OPERAND_TYPE_REGISTER || to64(wo[0].reg.value) != ops[0].reg.value ||
        wo[1].type != ZYDIS_OPERAND_TYPE_IMMEDIATE || uint32_t(wo[1].imm.value.u) != mask)
        return hooked::failed(out, "its pair's mask re-encodes as another operation");
    out.length = uint8_t(n);
    out.ok = true;
    return out;
}

inline bool is_pair(const ZydisDecodedInstruction &i, const ZydisDecodedOperand *ops)
{
    return i.mnemonic == ZYDIS_MNEMONIC_MOV && i.operand_width == 64 && i.raw.imm[0].size == 64 &&
           ops[0].type == ZYDIS_OPERAND_TYPE_REGISTER && ops[1].type == ZYDIS_OPERAND_TYPE_IMMEDIATE &&
           (ops[1].imm.value.u >> 32) == PAIR_COUNT;
}

// The instruction at code re-encoded on 64 bits (at the slot's offset for a moved frame local), a pair constant's
// mask, or a copy when it already runs on 64 bits.
inline hooked::Encoded widen(const uint8_t *code, size_t avail, const Slot *slot = nullptr)
{
    hooked::Encoded out;
    ZydisDecodedInstruction i;
    ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
    if (!hooked::decode(code, avail, i, ops))
        return hooked::failed(out, "does not decode");
    out.original = i.length;
    if (i.operand_width == 64 && !hooked::branches(i)) {
        if (slot)
            return hooked::failed(out, "a moved frame local's instruction already runs on 64 bits");
        if (i.attributes & ZYDIS_ATTRIB_IS_RELATIVE)
            return hooked::failed(out, "is rip-relative, which a stub cannot hold");
        if (is_pair(i, ops))
            return pair_mask(i, ops);
        std::memcpy(out.bytes, code, i.length);
        out.length = i.length;
        out.ok = true;
        return out;
    }
    if (const char *why = refused(i, ops))
        return hooked::failed(out, why);
    if (i.attributes & ZYDIS_ATTRIB_IS_RELATIVE)
        return hooked::failed(out, "is rip-relative, which a stub cannot hold");
    int local = -1;
    if (slot) {
        for (int k = 0; k < i.operand_count_visible; k++)
            if (ops[k].type == ZYDIS_OPERAND_TYPE_MEMORY)
                local = k;
        if (local < 0 || ops[local].mem.base != ZYDIS_REGISTER_RSP || ops[local].mem.index != ZYDIS_REGISTER_NONE ||
            ops[local].mem.disp.value != slot->from || ops[local].size != 32)
            return hooked::failed(out, "does not address the 32-bit frame local its slot names");
    }
    ZydisEncoderRequest req;
    if (!ZYAN_SUCCESS(ZydisEncoderDecodedInstructionToEncoderRequest(&i, ops, i.operand_count_visible, &req)))
        return hooked::failed(out, "cannot be turned into an encoder request");
    req.operand_size_hint = ZYDIS_OPERAND_SIZE_HINT_64;
    for (int k = 0; k < i.operand_count_visible; k++) {
        if (ops[k].type == ZYDIS_OPERAND_TYPE_REGISTER)
            req.operands[k].reg.value = to64(ops[k].reg.value);
        else if (ops[k].type == ZYDIS_OPERAND_TYPE_MEMORY && ops[k].size == 32)
            req.operands[k].mem.size = 8;
        if (k == local)
            req.operands[k].mem.displacement = slot->to;
        else if (ops[k].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) {
            uint64_t want = 0;
            widened_immediate(i, ops[k], want);
            req.operands[k].imm.u = want;
        }
    }
    ZyanUSize n = sizeof out.bytes;
    if (!ZYAN_SUCCESS(ZydisEncoderEncodeInstruction(&req, out.bytes, &n)))
        return hooked::failed(out, "does not encode on 64 bits");
    ZydisDecodedInstruction w;
    ZydisDecodedOperand wo[ZYDIS_MAX_OPERAND_COUNT];
    if (!hooked::decode(out.bytes, n, w, wo) || w.length != n || !is_widened(i, ops, w, wo, slot))
        return hooked::failed(out, "re-encodes as another operation");
    out.length = uint8_t(n);
    out.ok = true;
    return out;
}

inline bool listed(std::span<const uint64_t> wide, uint64_t at)
{
    for (uint64_t w : wide)
        if (w == at)
            return true;
    return false;
}

// Listed instructions a run takes past its hook's span, at most.
inline constexpr size_t MAX_BEYOND = 4;

// The bytes of code a run needs from its site: the span and the instructions it may take past it.
constexpr size_t run_bytes(size_t span) { return span + (MAX_BEYOND + 1) * hooked::MAX_INSN; }

// The stub of the hook at `at`, whose jump covers `span` bytes (code holds `avail` bytes from `at`, run_bytes(span) when
// the function has them): the covered instructions up to the last one `wide` lists, each listed one widened and the rest
// copied, then the jump back (its address goes at `back`; `original` is the bytes the stub replaces). When the
// instruction right after the span is listed too, the stub takes the whole span and up to MAX_BEYOND listed instructions
// that follow it with no gap (a `bt` before its `jae`, which no hook can cover), and `original` passes the span: the
// jump back then goes to the game's own bytes there, which the hook leaves as they are. A direct conditional jump in the
// span (a `bt` or `test` and its `jcc` under one hook) becomes the inverted short jump over an absolute jump to its
// target, and a direct jmp ending the span an absolute jump; a span with one is taken whole, so the jump back goes to the
// game's bytes past it, and a run ends at a jmp. The instruction at `at` must be listed; a listed address inside the run
// must start an instruction; a copied one may not be rip-relative. A listed one that `slots` names moves its frame local.
inline extstub::Stub run(const uint8_t *code, size_t avail, uint64_t at, size_t span, std::span<const uint64_t> wide,
                         std::span<const Slot> slots = {})
{
    extstub::Stub out;
    if (!listed(wide, at))
        return hooked::failed(out, "its site is not one of the plan's wide accessors");
    size_t consumed = 0, off = 0;
    bool jumps = false;
    for (size_t beyond = 0; off < span || (listed(wide, at + off) && beyond++ < MAX_BEYOND);) {
        ZydisDecodedInstruction i;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (off >= avail || !hooked::decode(code + off, avail - off, i, ops))
            return hooked::failed(out, "a covered instruction does not decode");
        for (uint64_t w : wide)
            if (w > at + off && w < at + off + i.length)
                return hooked::failed(out, "a wide accessor of the plan is not the start of a covered instruction");
        if (hooked::branches(i)) {
            const bool last = off + i.length >= span;
            if (off >= span || !(hooked::jcc_condition(i) >= 0 || (hooked::direct_jmp(i) && last)))
                return hooked::failed(out, "covers a branch it cannot re-encode");
            jumps = true;
        }
        if (listed(wide, at + off))
            consumed = off + i.length;
        off += i.length;
        if (hooked::direct_jmp(i))
            break;
    }
    if (jumps && consumed < span)
        consumed = span;
    extstub::Emit e(out);
    for (size_t k = 0; k < consumed;) {
        ZydisDecodedInstruction i;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        hooked::decode(code + k, avail - k, i, ops);
        if (hooked::branches(i)) {
            ZyanU64 target = 0;
            if (!ZYAN_SUCCESS(ZydisCalcAbsoluteAddress(&i, &ops[0], at + k, &target)))
                return hooked::failed(out, "a covered jump has no target");
            const int cc = hooked::jcc_condition(i);
            if (cc >= 0) {
                size_t skip = e.jump(uint8_t(0x70 | (cc ^ 1)));
                e.to(target);
                e.land(skip);
            } else {
                e.to(target);
            }
        } else if (listed(wide, at + k)) {
            hooked::Encoded w = widen(code + k, avail - k, slot_at(slots, at + k));
            if (!w.ok) {
                std::snprintf(out.error, sizeof out.error, "+0x%zx %s", k, w.error);
                return out;
            }
            e.raw(w.bytes, w.length);
        } else {
            if (i.attributes & ZYDIS_ATTRIB_IS_RELATIVE)
                return hooked::failed(out, "a covered instruction before the last wide one is rip-relative");
            e.raw(code + k, i.length);
        }
        k += i.length;
    }
    e.back();
    if (!e.ok())
        return hooked::failed(out, "the widened instructions do not fit a stub");
    out.original = uint8_t(consumed);
    out.ok = true;
    return out;
}

}
