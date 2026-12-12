#include "core/capacity/team_list_logic.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <vector>

namespace tl = swofty_core::capacity::team_list;

namespace {

// The game's builder (0x1407c4330) on an unbounded block: a team is new unless an earlier slot has its byte at +0 and
// word at +2, and then the sort (0x140974b00) orders by that byte and then that word.
std::vector<uint32_t> game_list(const std::vector<uint32_t> &entrants)
{
    std::vector<uint32_t> out;
    for (uint32_t key : entrants)
        if (std::none_of(out.begin(), out.end(), [&](uint32_t k) {
                return uint16_t(k >> 16) == uint16_t(key >> 16) && uint8_t(k) == uint8_t(key);
            }))
            out.push_back(key);
    std::sort(out.begin(), out.end(), [](uint32_t a, uint32_t b) {
        return uint8_t(a) != uint8_t(b) ? uint8_t(a) < uint8_t(b) : uint16_t(a >> 16) < uint16_t(b >> 16);
    });
    return out;
}

tl::List core_list(const std::vector<uint32_t> &entrants)
{
    tl::List l;
    for (uint32_t key : entrants)
        tl::add(l, key);
    tl::sort(l);
    return l;
}

uint32_t team(uint8_t series, uint16_t id, uint8_t extra = 0) { return uint32_t(id) << 16 | uint32_t(extra) << 8 | series; }

}

int main()
{
    std::vector<uint32_t> grid;
    for (uint16_t t = 0; t < 30; t++) {
        grid.push_back(team(uint8_t(t % 3), uint16_t(100 - t), 1));
        grid.push_back(team(uint8_t(t % 3), uint16_t(100 - t), 2));
    }
    const tl::List l = core_list(grid);
    const std::vector<uint32_t> want = game_list(grid);
    assert(l.count == 30 && want.size() == 30 && l.dropped == 0);
    for (size_t i = 0; i < want.size(); i++)
        assert(l.keys[i] == want[i]);
    assert(((l.keys[0] >> 8) & 0xff) == 1);

    std::array<uint32_t, tl::STOCK_SLOTS + 2> block{};
    uint64_t count = 0;
    assert(tl::fill_stock(l, block.data(), count) == tl::STOCK_SLOTS && count == tl::STOCK_SLOTS);
    for (size_t i = 0; i < tl::STOCK_SLOTS; i++)
        assert(block[i] == want[i]);
    assert(block[tl::STOCK_SLOTS] == 0);

    std::vector<uint32_t> stock;
    for (uint16_t t = 0; t < 11; t++)
        for (int car = 0; car < 2; car++)
            stock.push_back(team(0, uint16_t(7 * t % 11)));
    const tl::List s = core_list(stock);
    assert(s.count == 11);
    assert(tl::fill_stock(s, block.data(), count) == 11 && count == 11);
    for (size_t i = 1; i < s.count; i++)
        assert(tl::before(s.keys[i - 1], s.keys[i]));

    std::vector<uint32_t> many;
    for (uint32_t t = 0; t < tl::SLOTS + 3; t++)
        many.push_back(team(0, uint16_t(t)));
    const tl::List m = core_list(many);
    assert(m.count == tl::SLOTS && m.dropped == 3);

    assert(tl::same_team(team(1, 5, 7), team(1, 5, 9)));
    assert(!tl::same_team(team(1, 5), team(2, 5)));
    assert(tl::before(team(0, 900), team(1, 2)));
    return 0;
}
