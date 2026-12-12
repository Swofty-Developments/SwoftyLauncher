// Host test for ported copies of protected bodies (native/src/core/capacity/port_logic.hpp). Built and run by
// native/test/run_tests.sh port.
//
// A small body in the shape of the VehicleHelperSystem cache users (a bound check that leaves the body with a jcc rel32,
// the cache lookup `mov rax, [rdi+rsi*8+0xa0]`, a call out to fill it, the fill `mov [rdi+rsi*8+0xa0], rax` and a
// rip-relative read of data outside the body) is copied, its relative operands retargeted and both cache instructions
// put on extension stubs. On x86-64 Linux the original and the copy both run over an owner buffer: the copy keeps the
// stock slots for ids below 27 and uses the extension past them, where the original would write the service fields.

#include "core/capacity/port_logic.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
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
        0x0f, 0x87, 0, 0, 0, 0,                         // 04 ja REJECT
        0x48, 0x8b, 0x84, 0xf7, 0xa0, 0x00, 0x00, 0x00, // 0a mov rax, [rdi+rsi*8+0xa0]
        0x48, 0x85, 0xc0,                               // 12 test rax, rax
        0x75, 0x0d,                                     // 15 jne 0x24
        0xe8, 0, 0, 0, 0,                               // 17 call FILL
        0x48, 0x89, 0x84, 0xf7, 0xa0, 0x00, 0x00, 0x00, // 1c mov [rdi+rsi*8+0xa0], rax
        0x48, 0x03, 0x05, 0, 0, 0, 0,                   // 24 add rax, [rip+DATA]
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
    static constexpr port::Port ORDER[] = {{.site = "p", .length = 0x7f, .hash = 1, .sites = BACKWARDS, .fn = {"<image>", THUNK}}};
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
    expect(out[0x0a] == 0xe9 && base + COPY + 0x0f + rel_at(&out[0x0b]) == base + STUBS && out[0x0f] == 0xcc &&
               out[0x11] == 0xcc,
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
        port::Built r = port::clone(code.data(), code.size(), base + BODY, out.data(), to, sites, CACHE, GAP, stubs.data(),
                                    to + 0x1000);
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

#if defined(__x86_64__) && defined(__linux__)
static void runs()
{
    auto *mem = static_cast<uint8_t *>(mmap(nullptr, SIZE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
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

int main()
{
    tables();
    copies();
    refusals();
#if defined(__x86_64__) && defined(__linux__)
    runs();
#endif
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
