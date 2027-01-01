#pragma once

#include "core/capacity/extension_stub_logic.hpp"
#include "core/capacity/fn_site_logic.hpp"
#include "core/capacity/relocate_logic.hpp"
#include "core/capacity/wide_logic.hpp"

#include "Zydis.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <vector>

// Ported copies of protected bodies (lanes/COMMON.md item 11 "Ports"; the GT3 repo's lanes/sixty-helper.md). A
// `.data1`/`.trace` body is never patched. When such a body indexes an extension table (the VehicleHelperSystem cache
// `[owner + id*8 + 0xa0]`), the core copies it next to the image, retargets every relative operand that leaves it,
// turns each table instruction of the copy into a jump to its ext_scaled stub, and points the body's ordinary thunk
// (`jmp body`) at the copy. The copy then runs the game's own instructions for every id: below the table's capacity
// the stub runs the instruction as the game has it, at or past it the stub adds the gap. This header holds the copy
// and its checks, with no Windows calls, so the host unit test builds and runs copies (port.cpp places them).
namespace swofty_core::capacity::port {

// One stub slot per site: extstub::MAX_STUB rounded up.
inline constexpr size_t STUB = 128;
static_assert(STUB >= extstub::MAX_STUB);

// The absolute jump (`jmp [rip+0]` and its address) that ends the instructions a short site carries into its slot.
inline constexpr size_t CARRY_JUMP = 14;

// An instruction of a ported body whose displacement names an owner field the plan moves (Plan::moves): the copy holds
// it with its 32-bit displacement `from` replaced by `to`.
struct Rewrite {
    uint16_t at = 0;
    int32_t from = 0;
    int32_t to = 0;
};

// An immediate the copy runs changed (a safety car box, a count): its instruction's offset in the body, the value the
// body holds there and the copy's.
struct PortImm {
    uint16_t at = 0;
    uint32_t old = 0;
    uint32_t value = 0;
};

struct Port {
    const char *site = nullptr;
    // The body's .pdata length and FNV-1a 64 over its bytes, on the build of fn's row.
    uint32_t length = 0;
    uint64_t hash = 0;
    // The offsets of the extension table instructions inside the body.
    std::span<const uint16_t> sites;
    // For a body whose sites index more than one extension of the plan: each site's extension (its index in
    // Plan::extensions), in the order of sites. Empty: every site indexes its set's.
    std::span<const uint8_t> site_extensions = {};
    // Immediates the copy runs changed, in rising order of offset, none of them a site, rewrite or wide offset.
    std::span<const PortImm> imms = {};
    // The instructions that address moved fields, in rising order, none of them a site.
    std::span<const Rewrite> rewrites = {};
    // A leaf the image's .pdata does not cover (no frame, no saved registers, so no unwind info): `length` is then the
    // audited body up to and including its ret, and its copy gets no unwind entry either.
    bool leaf = false;
    // The offsets of 32-bit vehicle mask instructions inside the body that the copy runs on 64 bits (wide_logic.hpp):
    // each one not inside an earlier one's run becomes a jump to a stub holding its run.
    std::span<const uint16_t> wide = {};
    // When set, the copy widens only while it says so (the plan that widens the mask's other users has applied);
    // otherwise the wide offsets run as the game has them.
    bool (*wide_when)() = nullptr;
    // The ordinary thunk, a `jmp rel32` to the body: an image row whose bytes hold that jump.
    FnSite fn;
};

// A port set with no extension behind it: its ports only rewrite moved fields or run wide offsets.
inline constexpr size_t NO_EXTENSION = SIZE_MAX;

// An extension owned by an earlier-applied plan, addressable from Port::site_extensions past Plan::extensions.
struct ForeignExtension {
    const Plan *plan = nullptr;
    size_t extension = 0;
};

// The ports whose sites index one extension of the plan (its index in Plan::extensions, or NO_EXTENSION).
struct PortSet {
    size_t extension = 0;
    std::span<const Port> ports;
    std::span<const ForeignExtension> foreign = {};
};

constexpr bool rising(std::span<const uint16_t> offsets, uint32_t length)
{
    for (size_t k = 0; k < offsets.size(); k++)
        if (offsets[k] >= length || (k && offsets[k] <= offsets[k - 1]))
            return false;
    return true;
}

// True when every port names its thunk by one image row per build whose bytes are a `jmp rel32`, and lists its sites,
// rewrites and wide offsets (at least one of them) in rising order inside its length, no offset in two of them, and no
// rewrite that keeps its displacement. The plans file holds a static_assert of it.
constexpr bool ports_ok(std::span<const Port> ports)
{
    for (const Port &p : ports) {
        if (!p.site || !p.length || (p.sites.empty() && p.rewrites.empty() && p.wide.empty() && p.imms.empty()) ||
            !is_image(p.fn) || !fn_table_ok(p.fn.at))
            return false;
        if (!p.site_extensions.empty() && p.site_extensions.size() != p.sites.size())
            return false;
        for (size_t k = 0; k < p.imms.size(); k++) {
            const uint16_t at = p.imms[k].at;
            if (at >= p.length || (k && at <= p.imms[k - 1].at))
                return false;
            for (uint16_t s : p.sites)
                if (s == at)
                    return false;
            for (uint16_t w : p.wide)
                if (w == at)
                    return false;
            for (const Rewrite &r : p.rewrites)
                if (r.at == at)
                    return false;
        }
        for (const FnAt &a : p.fn.at) {
            Instruction i = parse_instruction(a.bytes);
            if (i.length != 5 || i.bytes[0] != 0xe9)
                return false;
        }
        if (!rising(p.sites, p.length) || !rising(p.wide, p.length))
            return false;
        for (uint16_t s : p.sites)
            for (uint16_t w : p.wide)
                if (s == w)
                    return false;
        for (size_t k = 0; k < p.rewrites.size(); k++) {
            const Rewrite &r = p.rewrites[k];
            if (r.at >= p.length || r.from == r.to || (k && r.at <= p.rewrites[k - 1].at))
                return false;
            for (uint16_t s : p.sites)
                if (s == r.at)
                    return false;
            for (uint16_t w : p.wide)
                if (w == r.at)
                    return false;
        }
    }
    return true;
}

constexpr uint64_t fnv1a(const uint8_t *p, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

constexpr size_t align16(size_t n) { return (n + 15) & ~size_t(15); }

// The bytes a copy takes in the core's block: the body, then a stub slot per site and per wide offset.
constexpr size_t footprint(const Port &p) { return align16(p.length) + (p.sites.size() + p.wide.size()) * STUB; }

// The thunk's target when its five bytes are a `jmp rel32` at `at`, else 0.
inline uint64_t jump_target(const uint8_t *code, uint64_t at)
{
    if (code[0] != 0xe9)
        return 0;
    int32_t rel;
    std::memcpy(&rel, code + 1, sizeof rel);
    return at + 5 + int64_t(rel);
}

// The rel32 that makes a `jmp rel32` at `at` reach `to`, false when it is out of reach.
inline bool jump_rel(uint64_t at, uint64_t to, int32_t &rel)
{
    int64_t d = int64_t(to) - int64_t(at + 5);
    if (d < INT32_MIN || d > INT32_MAX)
        return false;
    rel = int32_t(d);
    return true;
}

struct Built {
    bool ok = false;
    char error[ERROR_SIZE] = {};
    // Relative operands retargeted (branches and calls out of the body, rip-relative data).
    uint32_t moved = 0;
    // Wide runs placed.
    uint32_t widened = 0;
};

inline bool listed_at(const std::vector<uint64_t> &listed, uint64_t at)
{
    for (uint64_t w : listed)
        if (w == at)
            return true;
    return false;
}

inline Built refuse(uint64_t off, const char *why)
{
    Built b;
    std::snprintf(b.error, sizeof b.error, "+0x%llx %.120s", (unsigned long long)off, why);
    return b;
}

inline bool put_rel32(uint8_t *out, size_t at, uint64_t target, uint64_t next)
{
    int64_t d = int64_t(target) - int64_t(next);
    if (d < INT32_MIN || d > INT32_MAX)
        return false;
    int32_t v = int32_t(d);
    std::memcpy(out + at, &v, sizeof v);
    return true;
}

// The extension table site k of a copy indexes, with the plan's gap for it and its stray counter.
struct SiteTable {
    const Extension *x = nullptr;
    int64_t gap = 0;
    uint64_t *stray = nullptr;
};

// Writes imm.value over the immediate of the instruction at imm.at in `out` (a copy of `body`), after checking that it
// starts an instruction (start[at]), holds imm.old in an immediate that is not relative and that the value fits it the
// way the instruction extends it. Its length, or 0 with why.
inline size_t change_imm(const uint8_t *body, size_t length, const std::vector<uint8_t> &start, uint8_t *out, const PortImm &imm,
                         const char *&why)
{
    why = nullptr;
    if (imm.at >= length || !start[imm.at])
        return why = "is not an instruction of the body", 0;
    ZydisDecodedInstruction i;
    ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
    if (!hooked::decode(body + imm.at, length - imm.at, i, ops))
        return why = "does not decode", 0;
    int k = -1;
    for (int n = 0; n < i.operand_count_visible; n++)
        if (ops[n].type == ZYDIS_OPERAND_TYPE_IMMEDIATE) {
            if (k >= 0 || ops[n].imm.is_relative)
                return why = "has no single immediate that is not relative", 0;
            k = n;
        }
    if (k < 0 || !i.raw.imm[0].size)
        return why = "has no immediate", 0;
    const unsigned bits = i.raw.imm[0].size;
    const bool sign = i.raw.imm[0].is_signed;
    auto fits = [&](uint32_t v) {
        if (bits >= 32)
            return true;
        const int64_t lo = sign ? -(int64_t(1) << (bits - 1)) : 0;
        const int64_t hi = sign ? (int64_t(1) << (bits - 1)) - 1 : (int64_t(1) << bits) - 1;
        return int64_t(v) >= lo && int64_t(v) <= hi;
    };
    uint64_t held = 0;
    std::memcpy(&held, body + imm.at + i.raw.imm[0].offset, bits / 8);
    const uint64_t mask = bits >= 64 ? ~uint64_t(0) : (uint64_t(1) << bits) - 1;
    if (!fits(imm.old) || held != (uint64_t(imm.old) & mask))
        return why = "does not hold the immediate the port names", 0;
    if (!fits(imm.value))
        return why = "cannot hold the new immediate", 0;
    const uint64_t value = uint64_t(imm.value) & mask;
    std::memcpy(out + imm.at + i.raw.imm[0].offset, &value, bits / 8);
    return i.length;
}

// Puts stub `st`, which takes the place of st.original bytes at s, in its slot (running at slot_at) and the jump to it
// at s over `covered` bytes; the instructions from st.original to covered go after the stub, which returns to them,
// and they jump back past the last one. Null on success, else why.
inline const char *place(const uint8_t *body, uint8_t *out, uint64_t to, size_t s, const extstub::Stub &st, size_t covered,
                         uint8_t *slot, uint64_t slot_at)
{
    const size_t carried = covered - st.original;
    if (st.length + (carried ? carried + CARRY_JUMP : 0) > STUB)
        return "its stub and the instructions it carries do not fit a slot";
    std::memcpy(slot, st.bytes, st.length);
    uint64_t back = to + s + st.original;
    if (carried) {
        uint8_t *carry = slot + st.length;
        std::memcpy(carry, body + s + st.original, carried);
        static constexpr uint8_t JUMP_ABS[6] = {0xff, 0x25, 0, 0, 0, 0};
        std::memcpy(carry + carried, JUMP_ABS, sizeof JUMP_ABS);
        const uint64_t resume = to + s + covered;
        std::memcpy(carry + carried + sizeof JUMP_ABS, &resume, sizeof resume);
        back = slot_at + st.length;
    }
    std::memcpy(slot + st.back, &back, sizeof back);
    int32_t rel;
    if (!jump_rel(to + s, slot_at, rel))
        return "its stub is out of reach";
    out[s] = 0xe9;
    std::memcpy(out + s + 1, &rel, sizeof rel);
    std::memset(out + s + hooked::JUMP, 0xcc, covered - hooked::JUMP);
    return nullptr;
}

// Copies `length` bytes of the body at `from` into `out`, which runs at `to`, and its sites' stubs into `stubs` (slot k
// of STUB bytes for sites[k]), which run at `stubs_at`. Refused when the body does not decode to its end, when a branch
// of the body lands inside an instruction, when a branch out of it is short (rel8), when it jumps through a register (a
// switch table would land in the original), when it addresses its own bytes rip-relatively, or when a site is not an
// instruction of the body that ext_scaled takes. A site shorter than a jump carries the instructions after it into its
// slot until the jump fits, as an inline hook would: the stub returns to them and they jump back past the last one.
// Each carried instruction must be neither a branch nor relative, nor another site, nor a branch target of the body.
// Each rewrite must start an instruction of the body that is not a site and addresses memory off a register with the
// 32-bit displacement it names; the copy holds the new displacement. Then each wide offset not inside an earlier one's
// run gets the stub of its run (wide::run over the instructions a jump covers, slot sites.size() + k for wide[k]): the
// covered instructions must not branch or move rsp, no branch of the body may land inside the run or the jump, and none
// of their bytes may be a site's. A stub carries the game's bytes, so no site's or run's jump may cover a rewrite.
// Site k indexes tables[k]. Each of `imms` changes an immediate of the copy (change_imm), which like a rewrite no
// site's or run's jump may cover.
inline Built clone(const uint8_t *body, size_t length, uint64_t from, uint8_t *out, uint64_t to, std::span<const uint16_t> sites,
                   std::span<const SiteTable> tables, uint8_t *stubs, uint64_t stubs_at, std::span<const Rewrite> rewrites = {},
                   std::span<const uint16_t> wide = {}, std::span<const PortImm> imms = {})
{
    if (tables.size() != sites.size())
        return refuse(0, "names a table count other than its site count");
    if (!length)
        return refuse(0, "is empty");
    std::memcpy(out, body, length);
    std::vector<uint8_t> start(length, 0);
    std::vector<size_t> targets;
    Built b;
    size_t off = 0;
    while (off < length) {
        ZydisDecodedInstruction i;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        if (!hooked::decode(body + off, length - off, i, ops))
            return refuse(off, "does not decode");
        start[off] = 1;
        const uint64_t next = from + off + i.length, moved_next = to + off + i.length;
        if (i.mnemonic == ZYDIS_MNEMONIC_JMP && i.operand_count_visible == 1 && ops[0].type == ZYDIS_OPERAND_TYPE_REGISTER)
            return refuse(off, "jumps through a register");
        for (int k = 0; k < i.operand_count_visible; k++) {
            const ZydisDecodedOperand &o = ops[k];
            if (o.type == ZYDIS_OPERAND_TYPE_IMMEDIATE && o.imm.is_relative) {
                uint64_t target = next + uint64_t(o.imm.value.s);
                if (target >= from && target < from + length) {
                    targets.push_back(size_t(target - from));
                    continue;
                }
                if (i.raw.imm[0].size != 32)
                    return refuse(off, "branches out of the body with a short displacement");
                if (!put_rel32(out, off + i.raw.imm[0].offset, target, moved_next))
                    return refuse(off, "branches out of the copy's reach");
                b.moved++;
            } else if (o.type == ZYDIS_OPERAND_TYPE_MEMORY && o.mem.base == ZYDIS_REGISTER_RIP) {
                uint64_t target = next + uint64_t(o.mem.disp.value);
                if (target >= from && target < from + length)
                    return refuse(off, "addresses its own body");
                if (i.raw.disp.size != 32)
                    return refuse(off, "has a rip-relative operand that is not 32 bits");
                if (!put_rel32(out, off + i.raw.disp.offset, target, moved_next))
                    return refuse(off, "addresses data out of the copy's reach");
                b.moved++;
            }
        }
        off += i.length;
    }
    if (off != length)
        return refuse(off, "does not end on an instruction");
    std::vector<uint8_t> taken(length, 0), rewritten(length, 0);
    for (size_t t : targets)
        if (!start[t])
            return refuse(t, "is a branch target inside an instruction");
    for (const Rewrite &r : rewrites) {
        if (r.at >= length || !start[r.at])
            return refuse(r.at, "is not an instruction of the body");
        for (uint16_t s : sites)
            if (s == r.at)
                return refuse(r.at, "is both a site and a rewrite");
        ZydisDecodedInstruction i;
        ZydisDecodedOperand ops[ZYDIS_MAX_OPERAND_COUNT];
        hooked::decode(body + r.at, length - r.at, i, ops);
        bool named = false;
        for (int k = 0; k < i.operand_count_visible; k++) {
            const ZydisDecodedOperand &o = ops[k];
            named = named || (o.type == ZYDIS_OPERAND_TYPE_MEMORY && o.mem.base != ZYDIS_REGISTER_RIP &&
                              o.mem.base != ZYDIS_REGISTER_NONE && o.mem.disp.value == r.from);
        }
        if (!named || i.raw.disp.size != 32)
            return refuse(r.at, "has no 32-bit register displacement the rewrite names");
        std::memcpy(out + r.at + i.raw.disp.offset, &r.to, sizeof r.to);
        std::fill(rewritten.begin() + long(r.at), rewritten.begin() + long(r.at + i.length), uint8_t(1));
    }
    for (const PortImm &m : imms) {
        for (uint16_t s : sites)
            if (s == m.at)
                return refuse(m.at, "is both a site and an immediate");
        const char *why = nullptr;
        const size_t n = change_imm(body, length, start, out, m, why);
        if (!n)
            return refuse(m.at, why);
        std::fill(rewritten.begin() + long(m.at), rewritten.begin() + long(m.at + n), uint8_t(1));
    }
    for (size_t k = 0; k < sites.size(); k++) {
        size_t s = sites[k];
        const Extension &x = *tables[k].x;
        const int64_t gap = tables[k].gap;
        uint64_t *stray = tables[k].stray;
        for (size_t j = 0; j < k; j++)
            if (sites[j] == s)
                return refuse(s, "is listed twice");
        if (s >= length || !start[s])
            return refuse(s, "is not an instruction of the body");
        extstub::Stub st = extstub::scaled(body + s, length - s, x, gap, stray);
        if (!st.ok)
            return refuse(s, st.error);
        size_t covered = st.original;
        while (covered < hooked::JUMP) {
            const size_t next = s + covered;
            ZydisDecodedInstruction n;
            ZydisDecodedOperand nops[ZYDIS_MAX_OPERAND_COUNT];
            if (next >= length || !hooked::decode(body + next, length - next, n, nops))
                return refuse(s, "is shorter than a jump and ends the body");
            if (hooked::branches(n) || (n.attributes & ZYDIS_ATTRIB_IS_RELATIVE))
                return refuse(s, "is shorter than a jump and the instruction after it branches or is relative");
            for (size_t t : targets)
                if (t == next)
                    return refuse(s, "is shorter than a jump and a branch lands on the instruction after it");
            for (size_t j = 0; j < sites.size(); j++)
                if (sites[j] == next)
                    return refuse(s, "is shorter than a jump and the instruction after it is another site");
            covered += n.length;
        }
        for (size_t i = s; i < s + covered; i++)
            if (rewritten[i])
                return refuse(s, "is a site whose jump covers a rewrite");
        if (const char *why = place(body, out, to, s, st, covered, stubs + k * STUB, stubs_at + k * STUB))
            return refuse(s, why);
        std::fill(taken.begin() + long(s), taken.begin() + long(s + covered), uint8_t(1));
    }
    std::vector<uint64_t> listed(wide.size());
    for (size_t k = 0; k < wide.size(); k++)
        listed[k] = from + wide[k];
    for (size_t k = 0, run_end = 0; k < wide.size(); k++) {
        const size_t s = wide[k];
        if (s < run_end)
            continue;
        if (s >= length || !start[s])
            return refuse(s, "is a wide offset that is not an instruction of the body");
        size_t span = 0;
        while (span < hooked::JUMP) {
            ZydisDecodedInstruction n;
            ZydisDecodedOperand nops[ZYDIS_MAX_OPERAND_COUNT];
            if (s + span >= length || !hooked::decode(body + s + span, length - s - span, n, nops))
                return refuse(s, "is a wide offset shorter than a jump that ends the body");
            if (hooked::branches(n) || hooked::moves_rsp(n, nops))
                return refuse(s, "is a wide offset whose jump would cover a branch or an rsp change");
            if (span && !listed_at(listed, from + s + span) && (n.attributes & ZYDIS_ATTRIB_IS_RELATIVE))
                return refuse(s, "is a wide offset whose jump would carry a relative instruction");
            span += n.length;
        }
        extstub::Stub st = wide::run(body + s, length - s, from + s, span, listed);
        if (!st.ok)
            return refuse(s, st.error);
        const size_t covered = st.original > span ? st.original : span;
        for (size_t t : targets)
            if (t > s && t < s + covered)
                return refuse(s, "is a wide offset whose run or jump a branch of the body lands inside");
        for (size_t i = s; i < s + covered; i++)
            if (taken[i])
                return refuse(s, "is a wide offset whose run or jump holds a site's bytes");
        for (size_t i = s; i < s + covered; i++)
            if (rewritten[i])
                return refuse(s, "is a wide offset whose run or jump covers a rewrite");
        const size_t slot = sites.size() + k;
        if (const char *why = place(body, out, to, s, st, covered, stubs + slot * STUB, stubs_at + slot * STUB))
            return refuse(s, why);
        run_end = s + covered;
        b.widened++;
    }
    b.ok = true;
    return b;
}

// A copy whose sites all index one extension.
inline Built clone(const uint8_t *body, size_t length, uint64_t from, uint8_t *out, uint64_t to, std::span<const uint16_t> sites,
                   const Extension &x, int64_t gap, uint8_t *stubs, uint64_t stubs_at, uint64_t *stray = nullptr,
                   std::span<const Rewrite> rewrites = {}, std::span<const uint16_t> wide = {})
{
    std::vector<SiteTable> tables(sites.size(), SiteTable{&x, gap, stray});
    return clone(body, length, from, out, to, sites, tables, stubs, stubs_at, rewrites, wide);
}

}
