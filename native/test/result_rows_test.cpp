#include "core/capacity/result_rows_logic.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

namespace rr = swofty_core::capacity::result_rows;

namespace {

constexpr size_t BLOCK = rr::COUNT_OFFSET + sizeof(uint64_t);
constexpr uint8_t GUARD = 0xcd;

struct Frame {
    std::array<uint8_t, BLOCK + 64> bytes{};

    Frame() { bytes.fill(GUARD); }

    uint8_t *block() { return bytes.data(); }

    uint64_t &count() { return *reinterpret_cast<uint64_t *>(bytes.data() + rr::COUNT_OFFSET); }

    bool guard_intact() const
    {
        for (size_t i = BLOCK; i < bytes.size(); i++)
            if (bytes[i] != GUARD)
                return false;
        return true;
    }
};

std::array<uint8_t, rr::ROW> row_of(uint32_t entrant)
{
    std::array<uint8_t, rr::ROW> row{};
    const uint32_t fields[] = {entrant | (entrant << 16), entrant * 7, entrant * 11, entrant * 13};
    std::memcpy(row.data(), fields, sizeof fields);
    const float time = 90.0f + float(entrant);
    std::memcpy(row.data() + 0x10, &time, sizeof time);
    const uint16_t team = uint16_t(entrant / 2);
    std::memcpy(row.data() + 0x18, &team, sizeof team);
    return row;
}

// The builder with the hooks: the count counts every row; the block takes a row only below the limit, the core all.
void build(Frame &f, rr::Shadow &s, uint32_t rows, size_t limit)
{
    f.count() = 0;
    for (uint32_t e = 0; e < rows; e++) {
        const auto row = row_of(e);
        const uint64_t at = f.count();
        if (at >= rr::ROWS)
            continue;
        if (rr::append(s, at, row.data(), limit))
            std::memcpy(f.block() + at * rr::ROW, row.data(), rr::ROW);
        f.count()++;
    }
}

void expect_rows(const uint8_t *rows, size_t n)
{
    for (uint32_t e = 0; e < n; e++)
        assert(!std::memcmp(rows + e * rr::ROW, row_of(e).data(), rr::ROW));
}

void builds_past_the_block()
{
    for (size_t limit : {rr::STOCK_ROWS, size_t(8), size_t(20)})
        for (uint32_t rows : {0u, 1u, 8u, 20u, 22u, 26u, 27u, 40u, 60u, 64u, 70u}) {
            Frame f;
            auto s = std::make_unique<rr::Shadow>();
            build(f, *s, rows, limit);
            const uint64_t expected = rows < rr::ROWS ? rows : rr::ROWS;
            assert(f.count() == expected);
            assert(f.guard_intact());
            expect_rows(f.block(), expected < limit ? expected : limit);
            std::vector<uint8_t> out(rr::ROWS * rr::ROW);
            assert(rr::view(f.block(), f.count(), s.get(), limit, out.data()) == expected);
            expect_rows(out.data(), expected);
        }
}

void copies_through_the_core()
{
    Frame from, to;
    auto from_core = std::make_unique<rr::Shadow>();
    auto into = std::make_unique<rr::Shadow>();
    build(from, *from_core, 60, rr::STOCK_ROWS);
    to.count() = from.count();
    assert(rr::copy(from.block(), from_core.get(), from.count(), to.block(), *into, rr::STOCK_ROWS) == 60);
    assert(to.guard_intact());
    expect_rows(to.block(), rr::STOCK_ROWS);
    expect_rows(into->rows.data(), 60);
    assert(into->count == 60);

    Frame again;
    auto next = std::make_unique<rr::Shadow>();
    assert(rr::copy(to.block(), into.get(), 60, again.block(), *next, rr::STOCK_ROWS) == 60);
    expect_rows(next->rows.data(), 60);
    expect_rows(again.block(), rr::STOCK_ROWS);
}

void keeps_the_block_rows_without_the_core()
{
    Frame from, to;
    auto into = std::make_unique<rr::Shadow>();
    auto core = std::make_unique<rr::Shadow>();
    build(from, *core, 40, rr::STOCK_ROWS);
    assert(rr::copy(from.block(), nullptr, 40, to.block(), *into, rr::STOCK_ROWS) == rr::STOCK_ROWS);
    expect_rows(into->rows.data(), rr::STOCK_ROWS);
    core->count = 30;
    std::vector<uint8_t> out(rr::ROWS * rr::ROW);
    assert(rr::view(from.block(), 40, core.get(), rr::STOCK_ROWS, out.data()) == rr::STOCK_ROWS);
    assert(rr::view(from.block(), 20, nullptr, rr::STOCK_ROWS, out.data()) == 20);
}

void appends_in_order_only()
{
    auto s = std::make_unique<rr::Shadow>();
    const auto row = row_of(3);
    assert(!rr::append(*s, 30, row.data(), rr::STOCK_ROWS));
    assert(s->count == 0);
    assert(rr::append(*s, 0, row.data(), rr::STOCK_ROWS));
    assert(s->count == 1);
    assert(rr::append(*s, 1, row.data(), rr::STOCK_ROWS));
    assert(s->count == 2);
    assert(rr::append(*s, 0, row.data(), rr::STOCK_ROWS));
    assert(s->count == 1);
    assert(!rr::append(*s, rr::ROWS, row.data(), rr::STOCK_ROWS));
}

void finds_like_the_table()
{
    Frame f;
    auto s = std::make_unique<rr::Shadow>();
    build(f, *s, 60, rr::STOCK_ROWS);
    const uint8_t *rows = s->rows.data();
    for (uint32_t e : {0u, 25u, 26u, 59u}) {
        const auto r = rr::find(rows, 60, 60, uint8_t(e), uint16_t(e), true);
        assert(r.value == e && r.at == e);
        const auto v = rr::find(rows, 60, 60, uint8_t(e), uint16_t(e), false);
        assert(v.value == e * 7 && v.at == e);
    }
    const auto miss = rr::find(rows, 60, 60, 61, 61, false);
    assert(miss.value == 60 && miss.at == 59);
    const auto past = rr::find(rows, 60, rr::STOCK_ROWS, 40, 40, true);
    assert(past.value == 60 && past.at == rr::STOCK_ROWS - 1);
    const auto none = rr::find(rows, 0, 0, 1, 1, true);
    assert(none.value == 0 && none.at == 0);
}

void reuses_the_least_used_slot()
{
    auto shadows = std::make_unique<rr::Shadows<3>>();
    rr::Shadow &a = shadows->take(0x1000);
    a.count = 5;
    shadows->take(0x2000).count = 6;
    shadows->take(0x3000).count = 7;
    assert(shadows->find(0x1000) == &a);
    rr::Shadow &d = shadows->take(0x4000);
    assert(!shadows->find(0x2000));
    assert(d.count == 0 && d.block == 0x4000);
    assert(shadows->find(0x1000)->count == 5);
    assert(shadows->take(0x1000).count == 0);
    assert(!shadows->find(0));
}

} // namespace

int main()
{
    builds_past_the_block();
    copies_through_the_core();
    keeps_the_block_rows_without_the_core();
    appends_in_order_only();
    finds_like_the_table();
    reuses_the_least_used_slot();
    return 0;
}
