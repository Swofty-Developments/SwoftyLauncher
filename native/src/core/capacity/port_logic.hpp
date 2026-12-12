#pragma once

#include "core/capacity/extension_stub_logic.hpp"
#include "core/capacity/fn_site_logic.hpp"

#include "Zydis.h"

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

struct Port {
    const char *site = nullptr;
    // The body's .pdata length and FNV-1a 64 over its bytes, on the build of fn's row.
    uint32_t length = 0;
    uint64_t hash = 0;
    // The offsets of the extension table instructions inside the body.
    std::span<const uint16_t> sites;
    // The ordinary thunk, a `jmp rel32` to the body: an image row whose bytes hold that jump.
    FnSite fn;
};

// True when every port names its thunk by one image row per build whose bytes are a `jmp rel32`, and lists its sites
// in rising order inside its length. The plans file holds a static_assert of it.
constexpr bool ports_ok(std::span<const Port> ports)
{
    for (const Port &p : ports) {
        if (!p.site || !p.length || p.sites.empty() || !is_image(p.fn) || !fn_table_ok(p.fn.at))
            return false;
        for (const FnAt &a : p.fn.at) {
            Instruction i = parse_instruction(a.bytes);
            if (i.length != 5 || i.bytes[0] != 0xe9)
                return false;
        }
        for (size_t k = 0; k < p.sites.size(); k++)
            if (p.sites[k] >= p.length || (k && p.sites[k] <= p.sites[k - 1]))
                return false;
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

// The bytes a copy takes in the core's block: the body, then a stub slot per site.
constexpr size_t footprint(const Port &p) { return align16(p.length) + p.sites.size() * STUB; }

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
};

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

// Copies `length` bytes of the body at `from` into `out`, which runs at `to`, and its sites' stubs into `stubs` (slot k
// of STUB bytes for sites[k]), which run at `stubs_at`. Refused when the body does not decode to its end, when a branch
// of the body lands inside an instruction, when a branch out of it is short (rel8), when it jumps through a register (a
// switch table would land in the original), when it addresses its own bytes rip-relatively, or when a site is not an
// instruction of the body that ext_scaled takes.
inline Built clone(const uint8_t *body, size_t length, uint64_t from, uint8_t *out, uint64_t to,
                   std::span<const uint16_t> sites, const Extension &x, int64_t gap, uint8_t *stubs, uint64_t stubs_at,
                   uint64_t *stray = nullptr)
{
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
    for (size_t t : targets)
        if (!start[t])
            return refuse(t, "is a branch target inside an instruction");
    for (size_t k = 0; k < sites.size(); k++) {
        size_t s = sites[k];
        for (size_t j = 0; j < k; j++)
            if (sites[j] == s)
                return refuse(s, "is listed twice");
        if (s >= length || !start[s])
            return refuse(s, "is not an instruction of the body");
        extstub::Stub st = extstub::scaled(body + s, length - s, x, gap, stray);
        if (!st.ok)
            return refuse(s, st.error);
        if (st.original < hooked::JUMP)
            return refuse(s, "is shorter than a jump");
        uint8_t *slot = stubs + k * STUB;
        std::memcpy(slot, st.bytes, st.length);
        uint64_t back = to + s + st.original;
        std::memcpy(slot + st.back, &back, sizeof back);
        int32_t rel;
        if (!jump_rel(to + s, stubs_at + k * STUB, rel))
            return refuse(s, "its stub is out of reach");
        out[s] = 0xe9;
        std::memcpy(out + s + 1, &rel, sizeof rel);
        std::memset(out + s + hooked::JUMP, 0xcc, st.original - hooked::JUMP);
    }
    b.ok = true;
    return b;
}

}
