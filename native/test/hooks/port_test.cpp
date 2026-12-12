// Host test for ported copies of protected bodies (native/src/core/capacity/port_logic.hpp). Built and run by
// native/test/run_tests.sh port.
//
// A small body in the shape of the VehicleHelperSystem cache users (a bound check that leaves the body with a jcc rel32,
// the cache lookup `mov rax, [rdi+rsi*8+0xa0]`, a call out to fill it, the fill `mov [rdi+rsi*8+0xa0], rax` and a
// rip-relative read of data outside the body) is copied, its relative operands retargeted and both cache instructions
// put on extension stubs. On x86-64 Linux the original and the copy both run over an owner buffer: the copy keeps the
// stock slots for ids below 27 and uses the extension past them, where the original would write the service fields.
//
// A second body in the shape of the stuck monitor builders (`lea rdx, [rdi+rsi]`, a site shorter than a jump, then
// `add rdx, 0x30` and the store through rdx) checks that a short site carries the instructions after it into its slot,
// and the refusals of a carry that a branch lands in, that branches, that reaches the body's end or another site.
//
// A third body in the shape of the steering wheel shader system's clear (a count read, an increment and a store of the
// count at owner +0x1180) checks that rewrites move each displacement to the count's new place, refuse an instruction
// that does not name it, and that the copy runs over the moved count while the original keeps the old one.
//
// A fourth body in the shape of the pit lane's box pose (a safety car box compare and load, a box record store at
// [owner + box*0x90 + 0x40] and a box handle store at [owner + box*8 + 0x790]) checks a copy whose sites index two
// extensions and whose safety car box immediates it runs changed from 12 to 32.

#include "core/capacity/port_logic.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <vector>

#if defined(__x86_64__) && defined(__linux__)
#include <sys/mman.h>
#endif

namespace cap = swofty_core::capacity;
namespace port = swofty_core::capacity::port;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

constexpr cap::Extension CACHE{.name = "cache", .base = 0xa0, .stride = 8, .cap = 27};
constexpr int64_t GAP = 0x650;

constexpr size_t BODY = 0x0000, FILL = 0x1000, REJECT = 0x1040, DATA = 0x1100, COPY = 0x2000, STUBS = 0x3000, SIZE = 0x4000;
constexpr uint16_t SITES[] = {0x0a, 0x1c};

static void put32(uint8_t *p, int64_t v)
{
    int32_t x = int32_t(v);
    std::memcpy(p, &x, sizeof x);
}

// The body at `base + BODY`, with its call, jcc and data read aimed at FILL, REJECT and DATA.
static std::vector<uint8_t> body(uint64_t base)
{
    std::vector<uint8_t> b = {
        0x48, 0x83, 0xfe, 0x3f,                         // 00 cmp rsi, 0x3f
        0x0f, 0x87, 0,    0,    0,    0,                // 04 ja REJECT
        0x48, 0x8b, 0x84, 0xf7, 0xa0, 0x00, 0x00, 0x00, // 0a mov rax, [rdi+rsi*8+0xa0]
        0x48, 0x85, 0xc0,                               // 12 test rax, rax
        0x75, 0x0d,                                     // 15 jne 0x24
        0xe8, 0,    0,    0,    0,                      // 17 call FILL
        0x48, 0x89, 0x84, 0xf7, 0xa0, 0x00, 0x00, 0x00, // 1c mov [rdi+rsi*8+0xa0], rax
        0x48, 0x03, 0x05, 0,    0,    0,    0,          // 24 add rax, [rip+DATA]
        0xc3,                                           // 2b ret
    };
    const uint64_t at = base + BODY;
    put32(&b[0x06], int64_t(base + REJECT) - int64_t(at + 0x0a));
    put32(&b[0x18], int64_t(base + FILL) - int64_t(at + 0x1c));
    put32(&b[0x27], int64_t(base + DATA) - int64_t(at + 0x2b));
    return b;
}

static int32_t rel_at(const uint8_t *p)
{
    int32_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

static void tables()
{
    static constexpr cap::FnAt THUNK[] = {{cap::Build::steam_1_0_145, 0x363de80, "e9 9b 39 d9 0c"}};
    static constexpr cap::FnAt NOT_JUMP[] = {{cap::Build::steam_1_0_145, 0x363de80, "e8 9b 39 d9 0c"}};
    static constexpr uint16_t BACKWARDS[] = {0x75, 0x15};
    static constexpr port::Port GOOD[] = {{.site = "p", .length = 0x7f, .hash = 1, .sites = SITES, .fn = {"<image>", THUNK}}};
    static constexpr port::Port CALL[] = {{.site = "p", .length = 0x7f, .hash = 1, .sites = SITES, .fn = {"<image>", NOT_JUMP}}};
    static constexpr port::Port NAMED[] = {{.site = "p", .length = 0x7f, .hash = 1, .sites = SITES, .fn = {"Game_Func", THUNK}}};
    static constexpr port::Port ORDER[] = {
        {.site = "p", .length = 0x7f, .hash = 1, .sites = BACKWARDS, .fn = {"<image>", THUNK}}};
    static constexpr port::Port SHORT[] = {{.site = "p", .length = 0x1c, .hash = 1, .sites = SITES, .fn = {"<image>", THUNK}}};
    static_assert(port::ports_ok(GOOD));
    static_assert(!port::ports_ok(CALL) && !port::ports_ok(NAMED) && !port::ports_ok(ORDER) && !port::ports_ok(SHORT));
    static constexpr uint8_t A[] = {'a'};
    static_assert(port::fnv1a(A, 1) == 0xaf63dc4c8601ec8cull);
    static_assert(port::footprint(GOOD[0]) == 0x80 + 2 * port::STUB);
    const uint8_t jump[] = {0xe9, 0x9b, 0x39, 0xd9, 0x0c};
    expect(port::jump_target(jump, 0x14363de80) == 0x1503d1820, "the thunk's jump leads to the safety car handler body");
    const uint8_t call[] = {0xe8, 0x9b, 0x39, 0xd9, 0x0c};
    expect(port::jump_target(call, 0x14363de80) == 0, "a call is not a thunk");
    int32_t rel = 0;
    expect(port::jump_rel(0x1000, 0x2000, rel) && rel == 0xffb, "a jump in reach gets its rel32");
    expect(!port::jump_rel(0x1000, 0x1000 + (uint64_t(1) << 32), rel), "a jump four gigabytes away is out of reach");
}

constexpr std::span<const uint16_t> NO_SITES{};
constexpr int32_t OLD_COUNT = 0x1180, NEW_COUNT = 0x2a70;
const std::vector<uint8_t> MOVED_BODY = {
    0x48, 0x8b, 0x87, 0x80, 0x11, 0x00, 0x00, // 00 mov rax, [rdi+0x1180]
    0x48, 0xff, 0x87, 0x80, 0x11, 0x00, 0x00, // 07 inc qword [rdi+0x1180]
    0x48, 0x39, 0x87, 0x80, 0x11, 0x00, 0x00, // 0e cmp [rdi+0x1180], rax
    0xc3,                                     // 15 ret
};
constexpr port::Rewrite MOVES[] = {{0x00, OLD_COUNT, NEW_COUNT}, {0x07, OLD_COUNT, NEW_COUNT}, {0x0e, OLD_COUNT, NEW_COUNT}};

static void rewrites()
{
    static constexpr cap::FnAt THUNK[] = {{cap::Build::steam_1_0_145, 0x2f43660, "e9 1b 8e 42 0c"}};
    static constexpr uint16_t ONE_SITE[] = {0x07};
    static constexpr port::Rewrite BACKWARDS[] = {{0x07, OLD_COUNT, NEW_COUNT}, {0x00, OLD_COUNT, NEW_COUNT}};
    static constexpr port::Rewrite SAME[] = {{0x00, OLD_COUNT, OLD_COUNT}};
    static constexpr port::Port ONLY[] = {
        {.site = "p", .length = 0x16, .hash = 1, .sites = NO_SITES, .rewrites = MOVES, .fn = {"<image>", THUNK}}};
    static constexpr port::Port BOTH[] = {
        {.site = "p", .length = 0x16, .hash = 1, .sites = ONE_SITE, .rewrites = MOVES, .fn = {"<image>", THUNK}}};
    static constexpr port::Port ORDER[] = {
        {.site = "p", .length = 0x16, .hash = 1, .sites = NO_SITES, .rewrites = BACKWARDS, .fn = {"<image>", THUNK}}};
    static constexpr port::Port NOOP[] = {
        {.site = "p", .length = 0x16, .hash = 1, .sites = NO_SITES, .rewrites = SAME, .fn = {"<image>", THUNK}}};
    static constexpr port::Port EMPTY[] = {{.site = "p", .length = 0x16, .hash = 1, .sites = NO_SITES, .fn = {"<image>", THUNK}}};
    static_assert(port::ports_ok(ONLY));
    static_assert(!port::ports_ok(BOTH) && !port::ports_ok(ORDER) && !port::ports_ok(NOOP) && !port::ports_ok(EMPTY));

    const uint64_t base = 0x140000000;
    std::vector<uint8_t> out(MOVED_BODY.size());
    port::Built r = port::clone(MOVED_BODY.data(), MOVED_BODY.size(), base + BODY, out.data(), base + COPY, NO_SITES, {}, 0,
                                nullptr, base + STUBS, nullptr, MOVES);
    bool moved = r.ok;
    for (const port::Rewrite &m : MOVES)
        moved = moved && rel_at(&out[m.at + 3]) == NEW_COUNT;
    expect(moved, "every rewrite holds the moved count's displacement in the copy");
    expect(std::memcmp(out.data(), MOVED_BODY.data(), 3) == 0 && out[0x15] == 0xc3,
           "and leaves the rest of each instruction as the body has it");

    const port::Rewrite inside[] = {{0x01, OLD_COUNT, NEW_COUNT}};
    const port::Rewrite other[] = {{0x00, 0x1190, NEW_COUNT}};
    const port::Rewrite on_site[] = {{0x07, OLD_COUNT, NEW_COUNT}};
    const port::Rewrite ret[] = {{0x15, OLD_COUNT, NEW_COUNT}};
    const struct {
        std::span<const port::Rewrite> moves;
        std::span<const uint16_t> sites;
        const char *what;
    } bad[] = {
        {inside, NO_SITES, "a rewrite inside an instruction is refused"},
        {other, NO_SITES, "a rewrite whose displacement is not the instruction's is refused"},
        {on_site, ONE_SITE, "a rewrite on an extension site is refused"},
        {ret, NO_SITES, "a rewrite on an instruction with no displacement is refused"},
    };
    std::vector<uint8_t> stubs(port::STUB, 0xcc);
    for (const auto &b : bad) {
        port::Built x = port::clone(MOVED_BODY.data(), MOVED_BODY.size(), base + BODY, out.data(), base + COPY, b.sites, CACHE,
                                    GAP, stubs.data(), base + STUBS, nullptr, b.moves);
        expect(!x.ok, b.what);
    }
}

static void copies()
{
    const uint64_t base = 0x140000000;
    std::vector<uint8_t> b = body(base);
    std::vector<uint8_t> out(b.size()), stubs(2 * port::STUB, 0xcc);
    uint64_t stray = 0;
    port::Built r = port::clone(b.data(), b.size(), base + BODY, out.data(), base + COPY, SITES, CACHE, GAP, stubs.data(),
                                base + STUBS, &stray);
    expect(r.ok && r.moved == 3, "the body copies with its jcc, call and data read retargeted");
    expect(base + COPY + 0x0a + rel_at(&out[0x06]) == base + REJECT, "the copy's jcc still reaches its target");
    expect(base + COPY + 0x1c + rel_at(&out[0x18]) == base + FILL, "the copy's call still reaches its target");
    expect(base + COPY + 0x2b + rel_at(&out[0x27]) == base + DATA, "the copy's data read still reaches its data");
    expect(out[0x15] == 0x75 && out[0x16] == 0x0d, "a short branch inside the body stays as it is");
    expect(out[0x0a] == 0xe9 && base + COPY + 0x0f + rel_at(&out[0x0b]) == base + STUBS && out[0x0f] == 0xcc && out[0x11] == 0xcc,
           "the lookup jumps to the first stub, the rest of it int3");
    expect(out[0x1c] == 0xe9 && base + COPY + 0x21 + rel_at(&out[0x1d]) == base + STUBS + port::STUB,
           "the fill jumps to the second stub");
    bool back = false;
    for (size_t k = 0; k + 8 <= port::STUB; k++) {
        uint64_t v;
        std::memcpy(&v, &stubs[k], sizeof v);
        back = back || v == base + COPY + 0x12;
    }
    expect(back, "the first stub returns past the lookup in the copy");
}

static void refusals()
{
    const uint64_t base = 0x140000000;
    std::vector<uint8_t> b = body(base);
    std::vector<uint8_t> out(0x100), stubs(4 * port::STUB);
    auto refused = [&](const std::vector<uint8_t> &code, std::span<const uint16_t> sites, uint64_t to, const char *why) {
        port::Built r =
            port::clone(code.data(), code.size(), base + BODY, out.data(), to, sites, CACHE, GAP, stubs.data(), to + 0x1000);
        return !r.ok && std::strstr(r.error, why) != nullptr;
    };
    expect(refused(b, SITES, base + BODY + (uint64_t(1) << 32), "out of the copy's reach"),
           "a copy four gigabytes from the body's targets is refused");
    const uint16_t inside[] = {0x0b};
    expect(refused(b, inside, base + COPY, "not an instruction of the body"), "a site inside an instruction is refused");
    const uint16_t twice[] = {0x0a, 0x0a};
    expect(refused(b, twice, base + COPY, "listed twice"), "a site listed twice is refused");
    const uint16_t test[] = {0x12};
    expect(refused(b, test, base + COPY, "has no memory operand"), "a site that is not a table instruction is refused");
    std::vector<uint8_t> short_out = {0x90, 0xeb, 0x40, 0xc3};
    expect(refused(short_out, {}, base + COPY, "short displacement"), "a short branch out of the body is refused");
    std::vector<uint8_t> through = {0x48, 0x8b, 0x07, 0xff, 0xe0};
    expect(refused(through, {}, base + COPY, "through a register"), "a jump through a register is refused");
    std::vector<uint8_t> self = {0x48, 0x8d, 0x05, 0xf9, 0xff, 0xff, 0xff, 0xc3};
    expect(refused(self, {}, base + COPY, "its own body"), "a rip-relative read of the body itself is refused");
    std::vector<uint8_t> middle = {0xeb, 0x01, 0x48, 0x8b, 0x07, 0xc3};
    expect(refused(middle, {}, base + COPY, "inside an instruction"), "a branch into the middle of an instruction is refused");
    std::vector<uint8_t> cut = {0x48, 0x8b, 0x84, 0xf7, 0xa0, 0x00};
    expect(refused(cut, {}, base + COPY, "does not decode"), "a body cut inside an instruction is refused");
}

constexpr cap::Extension MONITOR{.name = "monitor", .base = 0x30, .stride = 0x30, .cap = 27};
constexpr int64_t MONITOR_GAP = 0x800;
constexpr uint16_t SHORT_SITE[] = {0x03};

static const std::vector<uint8_t> SHORT_BODY = {
    0x48, 0x89, 0xd0,       // 00 mov rax, rdx
    0x48, 0x8d, 0x14, 0x37, // 03 lea rdx, [rdi+rsi]
    0x48, 0x83, 0xc2, 0x30, // 07 add rdx, 0x30
    0x48, 0x89, 0x02,       // 0b mov [rdx], rax
    0xc3,                   // 0e ret
};

static void carries()
{
    const uint64_t base = 0x140000000;
    std::vector<uint8_t> out(SHORT_BODY.size()), stubs(port::STUB, 0xcc);
    port::Built r = port::clone(SHORT_BODY.data(), SHORT_BODY.size(), base + BODY, out.data(), base + COPY, SHORT_SITE, MONITOR,
                                MONITOR_GAP, stubs.data(), base + STUBS);
    expect(r.ok, "a site shorter than a jump copies by carrying the instruction after it");
    expect(out[0x03] == 0xe9 && base + COPY + 0x08 + rel_at(&out[0x04]) == base + STUBS && out[0x08] == 0xcc &&
               out[0x0a] == 0xcc && out[0x0b] == 0x48,
           "the jump covers the site and the carried add, the store after them stays");
    size_t carry = 0;
    for (size_t k = 0; k + 4 <= port::STUB && !carry; k++)
        if (std::memcmp(&stubs[k], &SHORT_BODY[0x07], 4) == 0 && k + 4 + port::CARRY_JUMP <= port::STUB && stubs[k + 4] == 0xff &&
            stubs[k + 5] == 0x25)
            carry = k;
    uint64_t resume = 0, back = 0;
    if (carry)
        std::memcpy(&resume, &stubs[carry + 10], sizeof resume);
    for (size_t k = 0; k + 8 <= carry; k++) {
        uint64_t v;
        std::memcpy(&v, &stubs[k], sizeof v);
        back = v == base + STUBS + carry ? v : back;
    }
    expect(carry && resume == base + COPY + 0x0b, "the slot holds the carried add and a jump back to the store");
    expect(back == base + STUBS + carry, "the stub returns to the carried add");

    std::vector<uint8_t> o(0x40), st(4 * port::STUB);
    auto refused = [&](const std::vector<uint8_t> &code, std::span<const uint16_t> sites, const char *why) {
        port::Built b = port::clone(code.data(), code.size(), base + BODY, o.data(), base + COPY, sites, MONITOR, MONITOR_GAP,
                                    st.data(), base + STUBS);
        return !b.ok && std::strstr(b.error, why) != nullptr;
    };
    const uint16_t first[] = {0x00};
    const std::vector<uint8_t> landed = {0x48, 0x8d, 0x14, 0x37, 0x48, 0x83, 0xc2, 0x30, 0x48, 0x89, 0x02, 0x75, 0xf7, 0xc3};
    expect(refused(landed, first, "a branch lands on the instruction after it"),
           "a carry whose instruction a branch of the body lands on is refused");
    const std::vector<uint8_t> branching = {0x48, 0x8d, 0x14, 0x37, 0x74, 0x00, 0xc3};
    expect(refused(branching, first, "branches or is relative"), "a carry of a branch is refused");
    const std::vector<uint8_t> ending = {0x48, 0x8d, 0x14, 0x37};
    expect(refused(ending, first, "ends the body"), "a short site at the body's end is refused");
    const uint16_t both[] = {0x00, 0x04};
    const std::vector<uint8_t> sited = {0x48, 0x8d, 0x14, 0x37, 0x48, 0x8b, 0x04, 0x37, 0xc3};
    expect(refused(sited, both, "is another site"), "a carry of another site is refused");
}

constexpr cap::Extension BOX_RECORDS{.name = "box records", .base = 0x40, .stride = 0x90, .cap = 13};
constexpr cap::Extension BOX_HANDLES{.name = "box handles", .base = 0x790, .stride = 8, .cap = 13};
constexpr int64_t BOX_GAP = 0x2000 - 0x790, HANDLE_GAP = 0x4000 - 0x7f8;
constexpr uint16_t BOX_SITES[] = {0x18, 0x1d};
constexpr port::PortImm BOX_IMMS[] = {{0x03, 0xc, 0x20}, {0x08, 0xc, 0x20}};

static const std::vector<uint8_t> BOX_BODY = {
    0x45, 0x31, 0xc0,                               // 00 xor r8d, r8d
    0x83, 0xfe, 0x0c,                               // 03 cmp esi, 0xc
    0x75, 0x06,                                     // 06 jne 0x0e
    0x41, 0xb8, 0x0c, 0x00, 0x00, 0x00,             // 08 mov r8d, 0xc
    0x89, 0xf0,                                     // 0e mov eax, esi
    0x48, 0x8d, 0x04, 0xc0,                         // 10 lea rax, [rax+rax*8]
    0x48, 0xc1, 0xe0, 0x04,                         // 14 shl rax, 4
    0x48, 0x89, 0x54, 0x07, 0x40,                   // 18 mov [rdi+rax+0x40], rdx
    0x48, 0x89, 0x94, 0xf7, 0x90, 0x07, 0x00, 0x00, // 1d mov [rdi+rsi*8+0x790], rdx
    0x4c, 0x89, 0xc0,                               // 25 mov rax, r8
    0xc3,                                           // 28 ret
};

static void imms()
{
    static constexpr cap::FnAt THUNK[] = {{cap::Build::steam_1_0_145, 0x34c9120, "e9 9b 39 d9 0c"}};
    static constexpr uint8_t TWO[] = {0, 1};
    static constexpr uint8_t ONE[] = {0};
    static constexpr port::PortImm BACKWARDS[] = {{0x08, 0xc, 0x20}, {0x03, 0xc, 0x20}};
    static constexpr port::Port GOOD[] = {{.site = "p",
                                           .length = 0x29,
                                           .hash = 1,
                                           .sites = BOX_SITES,
                                           .site_extensions = TWO,
                                           .imms = BOX_IMMS,
                                           .fn = {"<image>", THUNK}}};
    static constexpr port::Port SHORT[] = {
        {.site = "p", .length = 0x29, .hash = 1, .sites = BOX_SITES, .site_extensions = ONE, .fn = {"<image>", THUNK}}};
    static constexpr port::Port ORDER[] = {
        {.site = "p", .length = 0x29, .hash = 1, .sites = BOX_SITES, .imms = BACKWARDS, .fn = {"<image>", THUNK}}};
    static_assert(port::ports_ok(GOOD));
    static_assert(!port::ports_ok(SHORT) && !port::ports_ok(ORDER));

    const uint64_t base = 0x140000000;
    const port::SiteTable tables[] = {{&BOX_RECORDS, BOX_GAP, nullptr}, {&BOX_HANDLES, HANDLE_GAP, nullptr}};
    std::vector<uint8_t> out(BOX_BODY.size()), stubs(2 * port::STUB, 0xcc);
    port::Built r = port::clone(BOX_BODY.data(), BOX_BODY.size(), base + BODY, out.data(), base + COPY, BOX_SITES, tables,
                                stubs.data(), base + STUBS, {}, {}, BOX_IMMS);
    expect(r.ok, "a body whose sites index two extensions copies with its immediates changed");
    expect(out[0x05] == 0x20 && out[0x0a] == 0x20 && out[0x0b] == 0 && BOX_BODY[0x05] == 0x0c,
           "the copy compares and loads the safety car box 32, the body still 12");

    auto refused = [&](std::span<const port::PortImm> m, std::span<const port::SiteTable> t, const char *why) {
        std::vector<uint8_t> o(BOX_BODY.size()), st(2 * port::STUB);
        port::Built b = port::clone(BOX_BODY.data(), BOX_BODY.size(), base + BODY, o.data(), base + COPY, BOX_SITES, t, st.data(),
                                    base + STUBS, {}, {}, m);
        return !b.ok && std::strstr(b.error, why) != nullptr;
    };
    const port::PortImm wrong[] = {{0x03, 0xd, 0x20}};
    expect(refused(wrong, tables, "does not hold the immediate"), "an immediate the body does not hold is refused");
    const port::PortImm wide[] = {{0x03, 0xc, 0x80}};
    expect(refused(wide, tables, "cannot hold the new immediate"), "a value past a sign-extended imm8 is refused");
    const port::PortImm inside[] = {{0x04, 0xc, 0x20}};
    expect(refused(inside, tables, "not an instruction of the body"), "an immediate inside an instruction is refused");
    const port::PortImm sited[] = {{0x18, 0x40, 0x20}};
    expect(refused(sited, tables, "both a site and an immediate"), "a site that changes an immediate is refused");
    const port::PortImm none[] = {{0x0e, 0xc, 0x20}};
    expect(refused(none, tables, "has no immediate"), "an instruction without an immediate is refused");
    expect(refused({}, std::span<const port::SiteTable>(tables, 1), "table count"),
           "a table list shorter than the sites is refused");
}

#if defined(__x86_64__) && defined(__linux__)
static void imm_runs()
{
    auto *mem =
        static_cast<uint8_t *>(mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (mem == MAP_FAILED) {
        expect(false, "an executable page for the box copy");
        return;
    }
    std::memset(mem, 0xcc, SIZE);
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::memcpy(mem + BODY, BOX_BODY.data(), BOX_BODY.size());
    const port::SiteTable tables[] = {{&BOX_RECORDS, BOX_GAP, nullptr}, {&BOX_HANDLES, HANDLE_GAP, nullptr}};
    port::Built r = port::clone(mem + BODY, BOX_BODY.size(), base + BODY, mem + COPY, base + COPY, BOX_SITES, tables, mem + STUBS,
                                base + STUBS, {}, {}, BOX_IMMS);
    expect(r.ok, "the box body copies in place");
    __builtin___clear_cache(reinterpret_cast<char *>(mem), reinterpret_cast<char *>(mem + SIZE));
    using Fn = uint64_t (*)(uint8_t *, uint64_t, uint64_t);
    auto original = reinterpret_cast<Fn>(mem + BODY), copy = reinterpret_cast<Fn>(mem + COPY);
    std::vector<uint8_t> stock(0x4400), ported(0x4400);
    bool same = true;
    for (uint64_t box = 0; box < 12; box++)
        same = same && original(stock.data(), box, 0x100 + box) == 0 && copy(ported.data(), box, 0x100 + box) == 0;
    expect(same && stock == ported, "boxes 0 to 11 store where the original stores, neither the safety car");
    expect(original(stock.data(), 12, 0x10c) == 0xc && copy(ported.data(), 12, 0x10c) == 0 && stock == ported,
           "box 12 is the safety car's for the original and a team's for the copy, in the same stock slots");
    bool ext = true, untouched = true;
    for (uint64_t box = 13; box < cap::VEHICLES; box++) {
        const uint64_t sc = copy(ported.data(), box, 0x100 + box);
        ext = ext && sc == (box == 32 ? 0x20 : 0);
        uint64_t rec = 0, handle = 0;
        std::memcpy(&rec, &ported[0x40 + box * 0x90 + BOX_GAP], sizeof rec);
        std::memcpy(&handle, &ported[0x790 + box * 8 + HANDLE_GAP], sizeof handle);
        ext = ext && rec == 0x100 + box && handle == 0x100 + box;
    }
    for (size_t k = 0x790; k < 0x2000; k++)
        untouched = untouched && (ported[k] == stock[k]);
    expect(ext, "boxes 13 to 63 store in both extensions, box 32 as the safety car");
    expect(untouched, "and leave the stock bytes past both tables alone");
    munmap(mem, SIZE);
}
#endif

#if defined(__x86_64__) && defined(__linux__)
static void carry_runs()
{
    auto *mem =
        static_cast<uint8_t *>(mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (mem == MAP_FAILED) {
        expect(false, "an executable page for the carried copy");
        return;
    }
    std::memset(mem, 0xcc, SIZE);
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::memcpy(mem + BODY, SHORT_BODY.data(), SHORT_BODY.size());
    port::Built r = port::clone(mem + BODY, SHORT_BODY.size(), base + BODY, mem + COPY, base + COPY, SHORT_SITE, MONITOR,
                                MONITOR_GAP, mem + STUBS, base + STUBS);
    expect(r.ok, "the short-site body copies in place");
    __builtin___clear_cache(reinterpret_cast<char *>(mem), reinterpret_cast<char *>(mem + SIZE));
    using Fn = void (*)(uint8_t *, uint64_t, uint64_t);
    auto original = reinterpret_cast<Fn>(mem + BODY), copy = reinterpret_cast<Fn>(mem + COPY);
    std::vector<uint8_t> stock(0x1800), ported(0x1800);
    for (uint64_t id = 0; id < 27; id++) {
        original(stock.data(), id * 0x30, 0x1000 + id);
        copy(ported.data(), id * 0x30, 0x1000 + id);
    }
    expect(stock == ported, "below 27 the copy stores where the original does");
    bool ext = true, untouched = true;
    for (uint64_t id = 27; id < cap::VEHICLES; id++) {
        copy(ported.data(), id * 0x30, 0x1000 + id);
        uint64_t v = 0, w = 0;
        std::memcpy(&v, &ported[0x30 + id * 0x30 + MONITOR_GAP], sizeof v);
        std::memcpy(&w, &ported[0x30 + id * 0x30], sizeof w);
        ext = ext && v == 0x1000 + id;
        untouched = untouched && w == 0;
    }
    expect(ext, "from 27 to 63 the copy stores in the extension through the carried add");
    expect(untouched, "and leaves the stock bytes past the table alone");
    munmap(mem, SIZE);
}

static void runs()
{
    auto *mem =
        static_cast<uint8_t *>(mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (mem == MAP_FAILED) {
        expect(false, "an executable page for the copies");
        return;
    }
    std::memset(mem, 0xcc, SIZE);
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::vector<uint8_t> b = body(base);
    std::memcpy(mem + BODY, b.data(), b.size());
    const uint8_t fill[] = {0x48, 0x8d, 0x86, 0x00, 0x01, 0x00, 0x00, 0xc3}; // lea rax, [rsi+0x100]; ret
    std::memcpy(mem + FILL, fill, sizeof fill);
    const uint8_t reject[] = {0x48, 0xc7, 0xc0, 0xff, 0xff, 0xff, 0xff, 0xc3}; // mov rax, -1; ret
    std::memcpy(mem + REJECT, reject, sizeof reject);
    const uint64_t data = 0x1000;
    std::memcpy(mem + DATA, &data, sizeof data);
    uint64_t stray = 0;
    port::Built r = port::clone(mem + BODY, b.size(), base + BODY, mem + COPY, base + COPY, SITES, CACHE, GAP, mem + STUBS,
                                base + STUBS, &stray);
    expect(r.ok, "the body copies in place");
    __builtin___clear_cache(reinterpret_cast<char *>(mem), reinterpret_cast<char *>(mem + SIZE));
    using Fn = uint64_t (*)(uint64_t *, uint64_t);
    auto original = reinterpret_cast<Fn>(mem + BODY), copy = reinterpret_cast<Fn>(mem + COPY);

    uint64_t stock[0x120] = {}, ported[0x120] = {};
    bool same = true;
    for (uint64_t id = 0; id < 27; id++)
        same = same && original(stock, id) == id + 0x1100 && copy(ported, id) == id + 0x1100 && copy(ported, id) == id + 0x1100;
    expect(same && std::memcmp(stock, ported, sizeof stock) == 0,
           "below 27 the copy fills and reads the stock slots as the original does");
    bool ext = true, untouched = true;
    for (uint64_t id = 27; id < cap::VEHICLES; id++) {
        ext = ext && copy(ported, id) == id + 0x1100 && copy(ported, id) == id + 0x1100;
        ext = ext && ported[(0xa0 + id * 8 + GAP) / 8] == id + 0x100;
        untouched = untouched && ported[(0xa0 + id * 8) / 8] == 0;
    }
    expect(ext, "from 27 to 63 the copy fills and reads the extension");
    expect(untouched, "and leaves the stock words past the table (the service fields) alone");
    ported[(0xa0 + 40 * 8 + GAP) / 8] = 0x7777;
    expect(copy(ported, 40) == 0x7777 + 0x1000, "a cached extension slot is read back without a fill");
    expect(copy(ported, 64) == uint64_t(-1) && stray == 0, "an id past 63 leaves through the retargeted jcc");
    uint64_t service[0x120] = {};
    original(service, 30);
    expect(service[(0xa0 + 30 * 8) / 8] == 30 + 0x100, "the original writes the stock word past the table for id 30");
    munmap(mem, SIZE);
}
#endif

#if defined(__x86_64__) && defined(__linux__)
static void rewrite_runs()
{
    auto *mem =
        static_cast<uint8_t *>(mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (mem == MAP_FAILED) {
        expect(false, "an executable page for the moved-field copy");
        return;
    }
    std::memset(mem, 0xcc, SIZE);
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::memcpy(mem + BODY, MOVED_BODY.data(), MOVED_BODY.size());
    port::Built r = port::clone(mem + BODY, MOVED_BODY.size(), base + BODY, mem + COPY, base + COPY, NO_SITES, {}, 0, nullptr,
                                base + STUBS, nullptr, MOVES);
    expect(r.ok, "the moved-field body copies in place");
    __builtin___clear_cache(reinterpret_cast<char *>(mem), reinterpret_cast<char *>(mem + SIZE));
    using Fn = uint64_t (*)(uint8_t *);
    auto original = reinterpret_cast<Fn>(mem + BODY), copy = reinterpret_cast<Fn>(mem + COPY);
    std::vector<uint8_t> owner(0x2a90, 0);
    const uint64_t stock = 26, grown = 40;
    std::memcpy(&owner[OLD_COUNT], &stock, sizeof stock);
    std::memcpy(&owner[NEW_COUNT], &grown, sizeof grown);
    expect(copy(owner.data()) == grown, "the copy reads the count at its new place");
    uint64_t at_old = 0, at_new = 0;
    std::memcpy(&at_old, &owner[OLD_COUNT], sizeof at_old);
    std::memcpy(&at_new, &owner[NEW_COUNT], sizeof at_new);
    expect(at_new == grown + 1 && at_old == stock, "and increments it there, leaving the old place to the records");
    expect(original(owner.data()) == stock, "the original still reads the old place");
    munmap(mem, SIZE);
}
#endif

// The AiManager callback's mask set (0x14f36f6c0+0xfa): mov edx, 1; mov ecx, esi; shl edx, cl; or [rdi+0x90], edx; ret.
static const std::vector<uint8_t> MASK_BODY = {0xba, 0x01, 0x00, 0x00, 0x00, 0x89, 0xf1, 0xd3,
                                               0xe2, 0x09, 0x97, 0x90, 0x00, 0x00, 0x00, 0xc3};
static constexpr uint16_t MASK_WIDE[] = {0x7, 0x9};

static void wide_offsets()
{
    static constexpr cap::FnAt THUNK[] = {{cap::Build::steam_1_0_145, 0x2f44450, "e9 6b b2 42 0c"}};
    static constexpr uint16_t ON_SITE[] = {0x1c};
    static constexpr port::Port WIDE_ONLY[] = {
        {.site = "p", .length = 0x7f, .hash = 1, .sites = {}, .wide = MASK_WIDE, .fn = {"<image>", THUNK}}};
    static constexpr port::Port NOTHING[] = {{.site = "p", .length = 0x7f, .hash = 1, .sites = {}, .fn = {"<image>", THUNK}}};
    static constexpr port::Port BOTH[] = {
        {.site = "p", .length = 0x7f, .hash = 1, .sites = SITES, .wide = ON_SITE, .fn = {"<image>", THUNK}}};
    static_assert(port::ports_ok(WIDE_ONLY) && !port::ports_ok(NOTHING) && !port::ports_ok(BOTH));
    static_assert(port::footprint(WIDE_ONLY[0]) == 0x80 + 2 * port::STUB);

    const uint64_t base = 0x140000000;
    std::vector<uint8_t> out(MASK_BODY.size()), stubs(2 * port::STUB);
    port::Built r = port::clone(MASK_BODY.data(), MASK_BODY.size(), base + BODY, out.data(), base + COPY, {}, CACHE, GAP,
                                stubs.data(), base + STUBS, nullptr, {}, MASK_WIDE);
    expect(r.ok && r.widened == 1 && out[7] == 0xe9 && rel_at(&out[8]) == int32_t(STUBS - (COPY + 7 + 5)) && out[12] == 0xcc &&
               out[15] == 0xc3,
           "shl and or of the copy jump to one wide run in the first slot past the sites");
    const uint8_t want[] = {0x48, 0xd3, 0xe2, 0x48, 0x09, 0x97, 0x90, 0x00, 0x00, 0x00};
    expect(std::memcmp(stubs.data(), want, sizeof want) == 0, "the run holds the 64-bit shl and or");
    const std::vector<uint8_t> ret_after = {0x89, 0xf1, 0xd3, 0xe2, 0xc3};
    static constexpr uint16_t SHL_ONLY[] = {0x2};
    std::vector<uint8_t> o2(ret_after.size());
    r = port::clone(ret_after.data(), ret_after.size(), base + BODY, o2.data(), base + COPY, {}, CACHE, GAP, stubs.data(),
                    base + STUBS, nullptr, {}, SHL_ONLY);
    expect(!r.ok && std::strstr(r.error, "branch"), "a wide offset whose jump would cover the ret is refused");
    const std::vector<uint8_t> shl_site = {0xd3, 0xe2, 0x48, 0x8b, 0x84, 0xf7, 0xa0, 0x00, 0x00, 0x00, 0xc3};
    static constexpr uint16_t SITE_AFTER[] = {0x2};
    static constexpr uint16_t SHL_FIRST[] = {0x0};
    std::vector<uint8_t> o3(shl_site.size()), s3(2 * port::STUB);
    r = port::clone(shl_site.data(), shl_site.size(), base + BODY, o3.data(), base + COPY, SITE_AFTER, CACHE, GAP, s3.data(),
                    base + STUBS, nullptr, {}, SHL_FIRST);
    expect(!r.ok && std::strstr(r.error, "site's bytes"), "a wide offset whose jump would cover an extension site is refused");
    r = port::clone(shl_site.data(), shl_site.size(), base + BODY, o3.data(), base + COPY, SITE_AFTER, CACHE, GAP, s3.data(),
                    base + STUBS);
    expect(r.ok, "the same body takes the extension site alone");
    static constexpr port::Rewrite OR_MOVED[] = {{0x9, 0x90, 0x98}};
    static constexpr uint16_t SHL_WIDE[] = {0x7};
    static constexpr port::Port ON_WIDE[] = {
        {.site = "p", .length = 0x7f, .hash = 1, .sites = {}, .rewrites = OR_MOVED, .wide = MASK_WIDE, .fn = {"<image>", THUNK}}};
    static constexpr port::Port APART[] = {
        {.site = "p", .length = 0x7f, .hash = 1, .sites = {}, .rewrites = OR_MOVED, .wide = SHL_WIDE, .fn = {"<image>", THUNK}}};
    static_assert(!port::ports_ok(ON_WIDE) && port::ports_ok(APART));
    std::vector<uint8_t> o4(MASK_BODY.size()), s4(2 * port::STUB);
    r = port::clone(MASK_BODY.data(), MASK_BODY.size(), base + BODY, o4.data(), base + COPY, {}, CACHE, GAP, s4.data(),
                    base + STUBS, nullptr, OR_MOVED, SHL_WIDE);
    expect(!r.ok && std::strstr(r.error, "covers a rewrite"), "a wide run whose jump covers a rewrite is refused");
    r = port::clone(MASK_BODY.data(), MASK_BODY.size(), base + BODY, o4.data(), base + COPY, {}, CACHE, GAP, s4.data(),
                    base + STUBS, nullptr, OR_MOVED);
    expect(r.ok && o4[0xb] == 0x98, "the same body takes the rewrite alone");
}

#if defined(__x86_64__) && defined(__linux__)
static void wide_runs()
{
    auto *mem =
        static_cast<uint8_t *>(mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if (mem == MAP_FAILED) {
        expect(false, "an executable page for the widened copy");
        return;
    }
    std::memset(mem, 0xcc, SIZE);
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::memcpy(mem + BODY, MASK_BODY.data(), MASK_BODY.size());
    port::Built r = port::clone(mem + BODY, MASK_BODY.size(), base + BODY, mem + COPY, base + COPY, {}, CACHE, GAP, mem + STUBS,
                                base + STUBS, nullptr, {}, MASK_WIDE);
    expect(r.ok, "the mask body copies with its wide run");
    __builtin___clear_cache(reinterpret_cast<char *>(mem), reinterpret_cast<char *>(mem + SIZE));
    using Fn = void (*)(uint8_t *, uint64_t);
    auto original = reinterpret_cast<Fn>(mem + BODY), copy = reinterpret_cast<Fn>(mem + COPY);
    uint8_t stock[0xa0] = {}, ported[0xa0] = {};
    for (uint64_t id = 0; id < 32; id++) {
        original(stock, id);
        copy(ported, id);
    }
    expect(std::memcmp(stock, ported, sizeof stock) == 0, "below 32 the copy sets the bits the original does");
    uint8_t high[0xa0] = {};
    copy(high, 40);
    uint64_t mask = 0;
    std::memcpy(&mask, high + 0x90, sizeof mask);
    expect(mask == 1ull << 40, "id 40 sets bit 40 in the copy");
    uint8_t aliased[0xa0] = {};
    original(aliased, 40);
    std::memcpy(&mask, aliased + 0x90, sizeof mask);
    expect(mask == 1ull << 8, "where the original sets id 8's bit");
    munmap(mem, SIZE);
}
#endif

int main()
{
    tables();
    copies();
    refusals();
    carries();
    imms();
    rewrites();
    wide_offsets();
#if defined(__x86_64__) && defined(__linux__)
    runs();
    carry_runs();
    imm_runs();
    rewrite_runs();
    wide_runs();
#endif
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
