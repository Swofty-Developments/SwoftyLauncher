// Host-native unit test for the core's AI alongside port (native/src/core/guards/ai/ai_alongside_logic.hpp).
// Built and run by native/test/run_tests.sh ai_alongside.
//
// Builds synthetic AI systems (car records, the neighbour masks behind each record, the state flags) in host memory and
// compares the core's evaluation with a transcription of the game's Ai_BehaviourTestAlongsideRecursive_Evaluate,
// _MarkReachable and _ChainDepth (re/decomp/140622c50.c, 140622d50.c, 140622ee0.c: 27-bit rows, 32-bit masks and
// visited sets, no bound on the matrix writes) up to 27 cars, and checks the core's own results past that.

#include "core/guards/ai/ai_alongside_logic.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <random>
#include <vector>

namespace aa = runtime::ai_alongside;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

static uint64_t addr(const void *p) { return reinterpret_cast<uint64_t>(p); }

static void put64(uint8_t *at, uint64_t v) { std::memcpy(at, &v, sizeof v); }

static uint64_t get64(const uint8_t *at)
{
    uint64_t v;
    std::memcpy(&v, at, sizeof v);
    return v;
}

static bool host_read(uint64_t at, void *out, size_t n)
{
    if (!at)
        return false;
    std::memcpy(out, reinterpret_cast<const void *>(at), n);
    return true;
}

struct Chain {
    uint8_t link[0x18];
    uint8_t next[0x38];
    uint8_t entry[0x58];
    uint8_t neighbours[0x60];
    uint8_t state[0x180];
};

struct System {
    std::vector<uint8_t> records;
    std::vector<std::unique_ptr<Chain>> chains;
    uint8_t sys[0xb0] = {};
    uint32_t count = 0;

    explicit System(uint32_t n) : records(size_t(n) * aa::RECORD_STRIDE), count(n)
    {
        std::memcpy(sys + aa::SYS_COUNT_AT, &count, sizeof count);
        put64(sys + aa::SYS_RECORDS_AT, addr(records.data()));
        for (uint32_t i = 0; i < n; i++) {
            auto c = std::make_unique<Chain>();
            std::memset(c.get(), 0, sizeof *c);
            put64(c->link + aa::LINK_NEXT_AT, addr(c->next));
            put64(c->next + aa::NEXT_ENTRY_AT, addr(c->entry));
            put64(c->entry + aa::ENTRY_NEIGHBOURS_AT, addr(c->neighbours));
            uint8_t *rec = record(i);
            rec[aa::RECORD_CAR_AT] = uint8_t(i);
            put64(rec + aa::RECORD_LINK_AT, addr(c->link));
            put64(rec + aa::RECORD_STATE_AT, addr(c->state));
            chains.push_back(std::move(c));
        }
    }

    uint8_t *record(uint32_t i) { return records.data() + size_t(i) * aa::RECORD_STRIDE; }

    void masks(uint32_t i, uint32_t first, uint32_t second)
    {
        std::memcpy(chains[i]->neighbours + aa::NEIGHBOURS_FIRST_AT, &first, 4);
        std::memcpy(chains[i]->neighbours + aa::NEIGHBOURS_SECOND_AT, &second, 4);
    }

    void wide_masks(uint32_t i, uint64_t first, uint64_t second)
    {
        std::memcpy(chains[i]->neighbours + aa::NEIGHBOURS_FIRST_AT, &first, 8);
        std::memcpy(chains[i]->neighbours + aa::NEIGHBOURS_SECOND_AT, &second, 8);
    }

    void skip(uint32_t i, bool on) { chains[i]->state[aa::STATE_FLAGS_AT] = on ? aa::STATE_SKIP : 0; }

    uint32_t first(uint32_t i) const
    {
        uint32_t v;
        std::memcpy(&v, chains[i]->neighbours + aa::NEIGHBOURS_FIRST_AT, 4);
        return v;
    }

    uint32_t second(uint32_t i) const
    {
        uint32_t v;
        std::memcpy(&v, chains[i]->neighbours + aa::NEIGHBOURS_SECOND_AT, 4);
        return v;
    }
};

// The game's walk, as its code runs it, on a test buffer large enough to hold what it writes past the 0x178 bytes.
struct Game {
    System &s;
    uint8_t *test;
    uint64_t highest = 0;

    void set(uint64_t base, uint64_t byte, uint32_t bit)
    {
        uint64_t at = base + byte;
        if (at + 8 > highest)
            highest = at + 8;
        put64(test + at, get64(test + at) | (uint64_t(1) << (bit & 63)));
    }

    void mark(uint32_t index, uint32_t &visited, int mode)
    {
        uint32_t id;
        std::memcpy(&id, s.record(index) + aa::RECORD_CAR_AT, 4);
        if ((visited >> (id & 31)) & 1u)
            return;
        visited |= 1u << (id & 31);
        uint32_t a = s.first(index), b = s.second(index);
        if ((a | b) == 0 || s.count == 0)
            return;
        uint64_t base = mode == 0 ? aa::TEST_FIRST_AT : mode == 2 ? aa::TEST_SECOND_AT : aa::TEST_EITHER_AT;
        for (uint32_t i = 0; i < s.count; i++) {
            bool on = mode == 0 ? ((a >> (i & 31)) & 1u) : mode == 2 ? (b & (1u << (i & 31))) : ((a | b) & (1u << (i & 31)));
            if (!on)
                continue;
            uint32_t cur = s.record(index)[aa::RECORD_CAR_AT];
            uint32_t bit = cur * 27 + i;
            set(base, uint64_t(bit >> 6) * 8, bit);
            uint32_t bit2 = i * 27 + cur;
            set(base, (uint64_t(bit2) >> 3) & 0x7fffffff8ull, bit2);
            mark(i, visited, mode);
        }
    }

    uint32_t depth(uint32_t car, uint64_t matrix, uint32_t visited)
    {
        if (s.count == 0)
            return 0;
        uint32_t vis = visited | (1u << (car & 31));
        uint32_t best = 0;
        for (uint32_t j = 0; j < s.count; j++) {
            if (uint8_t(car) == uint8_t(j) || ((vis >> (j & 31)) & 1u))
                continue;
            uint32_t bit = car * 27 + j;
            if (!((get64(test + matrix + uint64_t(bit >> 6) * 8) >> (bit & 63)) & 1u))
                continue;
            uint32_t d = depth(j, matrix, vis) + 1;
            if (d > best)
                best = d;
        }
        return best;
    }

    void evaluate()
    {
        std::memset(test + 0x50, 0, aa::TEST_SIZE - 0x50);
        uint8_t car = test[aa::TEST_CAR_AT];
        if (s.chains[car]->state[aa::STATE_FLAGS_AT] & aa::STATE_SKIP)
            return;
        uint32_t visited = 0;
        mark(car, visited, 4);
        visited = 0;
        mark(car, visited, 0);
        visited = 0;
        mark(car, visited, 2);
        uint32_t d1 = depth(car, aa::TEST_FIRST_AT, 0);
        uint32_t d2 = depth(car, aa::TEST_SECOND_AT, 0);
        std::memcpy(test + aa::TEST_DEPTH_FIRST_AT, &d1, 4);
        std::memcpy(test + aa::TEST_DEPTH_SECOND_AT, &d2, 4);
    }
};

// Sparse, as cars alongside each other are: each car has up to `links` cars on each side, one of them now and then
// itself (the game marks that pair too).
static void random_masks(System &s, std::mt19937 &rng, uint32_t links)
{
    uint32_t span = s.count < 32 ? s.count : 32;
    for (uint32_t i = 0; i < s.count; i++) {
        uint32_t a = 0, b = 0;
        for (uint32_t k = rng() % (links + 1); k; k--)
            a |= 1u << (rng() % span);
        for (uint32_t k = rng() % (links + 1); k; k--)
            b |= 1u << (rng() % span);
        s.masks(i, a, b);
    }
}

static void stock_parity()
{
    std::mt19937 rng(0x5a1d);
    uint64_t runs = 0, same = 0, nonzero = 0;
    for (uint32_t n = 1; n <= aa::STOCK_CARS; n++)
        for (int round = 0; round < 40; round++) {
            System s(n);
            random_masks(s, rng, 1 + round % 2);
            if (round % 9 == 0)
                s.skip(rng() % n, true);
            for (uint32_t car = 0; car < n; car++) {
                std::vector<uint8_t> buf(0x800, 0);
                buf[aa::TEST_CAR_AT] = uint8_t(car);
                Game g{s, buf.data()};
                g.evaluate();
                aa::Written game;
                auto rd = host_read;
                bool ok = aa::read_written(rd, addr(buf.data()), game);
                aa::Result r = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
                runs++;
                if (ok && r.valid && !aa::compare(game, aa::written(r)).any() && g.highest <= aa::TEST_SIZE)
                    same++;
                if (game.depth_first || game.depth_second)
                    nonzero++;
            }
        }
    char line[160];
    std::snprintf(line, sizeof line,
                  "up to 27 cars the core's depths and matrix bytes equal the game's (%llu of %llu tests, %llu with a chain)",
                  (unsigned long long)same, (unsigned long long)runs, (unsigned long long)nonzero);
    expect(same == runs && nonzero > runs / 8, line);
}

static void game_overruns()
{
    System s(29);
    for (uint32_t i = 0; i + 1 < 29; i++)
        s.masks(i, (i + 1 < 32 ? 1u << (i + 1) : 0) | (i ? 1u << (i - 1) : 0), 0);
    s.masks(28, 1u << 27, 0);
    std::vector<uint8_t> buf(0x800, 0);
    buf[aa::TEST_CAR_AT] = 0;
    Game g{s, buf.data()};
    g.evaluate();
    expect(g.highest > aa::TEST_FIRST_AT + aa::MATRIX_BYTES,
           "the game's walk of a 29-car chain writes past its 0x60-byte matrix");
}

static void line_depths()
{
    for (uint32_t n : {28u, 32u, 40u, 60u, 64u}) {
        System s(n);
        uint32_t chain = n < 32 ? n : 32;
        for (uint32_t i = 0; i < chain; i++) {
            uint32_t m = 0;
            if (i + 1 < chain)
                m |= 1u << (i + 1);
            if (i > 0)
                m |= 1u << (i - 1);
            s.masks(i, m, i + 1 < chain ? 1u << (i + 1) : 0);
        }
        std::vector<uint8_t> buf(aa::TEST_SIZE, 0);
        buf[aa::TEST_CAR_AT] = 0;
        auto rd = host_read;
        aa::Result r = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
        char line[160];
        std::snprintf(line, sizeof line, "%u cars in one line from car 0: depths %u and %u (want %u and %u)", n, r.depth_first,
                      r.depth_second, chain - 1, chain - 1);
        expect(r.valid && !r.cut && r.depth_first == chain - 1 && r.depth_second == chain - 1, line);
        buf[aa::TEST_CAR_AT] = uint8_t(chain / 2);
        aa::Result mid = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
        std::snprintf(line, sizeof line, "%u cars, from the middle car %u: depth %u (want %u)", n, chain / 2, mid.depth_first,
                      chain - 1 - chain / 2 > chain / 2 ? chain - 1 - chain / 2 : chain / 2);
        uint32_t want = chain - 1 - chain / 2 > chain / 2 ? chain - 1 - chain / 2 : chain / 2;
        expect(mid.valid && mid.depth_first == want, line);
    }
}

static void high_cars()
{
    System s(60);
    s.masks(5, 1u << 6, 0);
    s.masks(6, 1u << 5, 0);
    s.masks(40, 1u << 8, 0);
    s.masks(8, 1u << 9, 0);
    s.masks(9, 1u << 8, 0);
    std::vector<uint8_t> buf(aa::TEST_SIZE, 0);
    auto rd = host_read;
    buf[aa::TEST_CAR_AT] = 40;
    aa::Result r = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
    expect(r.valid && r.depth_first == 2 && ((r.first[40] >> 8) & 1u) && ((r.first[8] >> 40) & 1u),
           "car 40 reaches cars 8 and 9 through its own mask: depth 2, rows 40 and 8 hold each other");
    aa::Written w = aa::written(r);
    expect(!aa::stock_bit(w.first, 8, 40 % 27) && aa::stock_bit(w.first, 8, 9),
           "the test's 27x27 matrix keeps only the pairs below 27");
    expect(!aa::neighbour(~uint64_t(0), 32, false) && !aa::neighbour(~uint64_t(0), 63, false) &&
               aa::neighbour(0x80000000u, 31, false),
           "a car past bit 31 of a stock game mask is never a neighbour");
    buf[aa::TEST_CAR_AT] = 41;
    aa::Result alone = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
    expect(alone.valid && alone.depth_first == 0 && alone.depth_second == 0, "car 41 with an empty mask has no chain");
}

static void wide()
{
    System s(60);
    s.wide_masks(40, (uint64_t(1) << 45) | (uint64_t(1) << 8), uint64_t(1) << 50);
    s.wide_masks(45, uint64_t(1) << 40, 0);
    s.wide_masks(8, uint64_t(1) << 40, 0);
    s.wide_masks(50, 0, uint64_t(1) << 40);
    std::vector<uint8_t> buf(aa::TEST_SIZE, 0);
    auto rd = host_read;
    buf[aa::TEST_CAR_AT] = 40;
    aa::Result w = aa::evaluate(rd, addr(buf.data()), addr(s.sys), true);
    expect(w.valid && w.depth_first == 1 && w.depth_second == 1 && ((w.first[40] >> 45) & 1u) && ((w.first[40] >> 8) & 1u) &&
               ((w.second[50] >> 40) & 1u) && ((w.either[45] >> 40) & 1u),
           "with the masks widened car 40 has cars 45 and 8 on one side and 50 on the other");
    aa::Result n = aa::evaluate(rd, addr(buf.data()), addr(s.sys), false);
    expect(n.valid && n.depth_first == 1 && n.depth_second == 0 && ((n.first[40] >> 8) & 1u) && !((n.first[40] >> 45) & 1u),
           "stock masks are read as dwords: car 40 keeps only car 8");
    expect(aa::neighbour(~uint64_t(0), 63, true) && aa::neighbour(uint64_t(1) << 32, 32, true) &&
               !aa::neighbour(~uint64_t(0), 64, true),
           "a widened mask holds every car below 64");
}

static void skipped_and_bad()
{
    System s(40);
    s.masks(30, 1u << 31, 0);
    s.masks(31, 1u << 30, 0);
    s.skip(30, true);
    std::vector<uint8_t> buf(aa::TEST_SIZE, 0);
    auto rd = host_read;
    buf[aa::TEST_CAR_AT] = 30;
    aa::Result r = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
    aa::Written w = aa::written(r);
    expect(r.valid && r.skipped && w.depth_first == 0, "a car whose state skips the test keeps depths 0");
    buf[aa::TEST_CAR_AT] = 45;
    expect(!aa::evaluate(rd, addr(buf.data()), addr(s.sys)).valid, "a car id at or past the car count is not evaluated");
    uint32_t many = aa::CARS + 1;
    std::memcpy(s.sys + aa::SYS_COUNT_AT, &many, 4);
    buf[aa::TEST_CAR_AT] = 1;
    expect(!aa::evaluate(rd, addr(buf.data()), addr(s.sys)).valid, "a count past 64 is not evaluated");
}

static void dense_pack()
{
    System s(64);
    for (uint32_t i = 0; i < 64; i++)
        s.masks(i, 0xffffffffu & ~(i < 32 ? 1u << i : 0), 0xffffffffu & ~(i < 32 ? 1u << i : 0));
    std::vector<uint8_t> buf(aa::TEST_SIZE, 0);
    auto rd = host_read;
    buf[aa::TEST_CAR_AT] = 3;
    aa::Result r = aa::evaluate(rd, addr(buf.data()), addr(s.sys));
    char line[160];
    std::snprintf(line, sizeof line, "32 cars all alongside each other stop at the step budget (cut %d, depth %u)", int(r.cut),
                  r.depth_first);
    expect(r.valid && r.cut && r.depth_first > 0 && r.depth_first <= 31, line);
}

int main()
{
    stock_parity();
    game_overruns();
    line_depths();
    high_cars();
    wide();
    skipped_and_bad();
    dense_pack();
    if (failed)
        std::printf("%d check(s) failed\n", failed);
    return failed ? 1 : 0;
}
