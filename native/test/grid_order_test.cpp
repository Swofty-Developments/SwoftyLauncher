#include "core/capacity/grid_order_logic.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

namespace go = swofty_core::capacity::grid_order;

namespace {

// A writer under the hooks: its 26-slot stack list with the count right after and more frame behind it, an append
// that skips the store at or past 26 and keeps that entry per thread, then a copy of count * 4 bytes into the grown
// block and the block's finish.
std::vector<uint8_t> write_order(const std::vector<uint32_t> &cars)
{
    std::array<uint8_t, 0x200> frame{};
    frame.fill(0xcc);
    uint64_t zero = 0;
    std::memcpy(frame.data() + go::COUNT, &zero, sizeof zero);
    std::array<uint32_t, go::EXT_SLOTS> past{};
    for (uint32_t car : cars) {
        uint64_t count = 0;
        std::memcpy(&count, frame.data() + go::COUNT, sizeof count);
        if (count < go::STOCK_SLOTS)
            std::memcpy(frame.data() + count * 4, &car, sizeof car);
        else if (count - go::STOCK_SLOTS < go::EXT_SLOTS)
            past[count - go::STOCK_SLOTS] = car;
        count++;
        std::memcpy(frame.data() + go::COUNT, &count, sizeof count);
    }
    uint64_t count = 0;
    std::memcpy(&count, frame.data() + go::COUNT, sizeof count);
    count = go::clamp_total(count);
    std::vector<uint8_t> block(go::SIZE, 0xdd);
    std::memcpy(block.data() + go::COUNT, &count, sizeof count);
    std::memcpy(block.data(), frame.data(), count * 4);
    go::finish_block(block.data(), count, past.data());
    return block;
}

template <typename T> T read(const std::vector<uint8_t> &b, size_t at)
{
    T v{};
    std::memcpy(&v, b.data() + at, sizeof v);
    return v;
}

}

int main()
{
    static_assert(go::SIZE == 0x110 && go::EXT_SLOTS == 38);

    std::vector<uint32_t> sixty;
    for (uint32_t i = 0; i < 60; i++)
        sixty.push_back(1000 + 7 * i);
    const std::vector<uint8_t> b = write_order(sixty);
    assert(read<uint64_t>(b, go::COUNT) == 26);
    assert(read<uint64_t>(b, go::TOTAL) == 60);
    for (size_t i = 0; i < 26; i++)
        assert(read<uint32_t>(b, i * 4) == sixty[i]);
    for (size_t i = 26; i < 60; i++)
        assert(read<uint32_t>(b, go::EXT + (i - 26) * 4) == sixty[i]);

    const std::vector<uint32_t> stock(22, 5);
    const std::vector<uint8_t> s = write_order(stock);
    assert(read<uint64_t>(s, go::COUNT) == 22 && read<uint64_t>(s, go::TOTAL) == 22);
    for (size_t i = 0; i < 22; i++)
        assert(read<uint32_t>(s, i * 4) == 5);

    std::vector<uint32_t> too_many(70, 9);
    const std::vector<uint8_t> m = write_order(too_many);
    assert(read<uint64_t>(m, go::COUNT) == 26 && read<uint64_t>(m, go::TOTAL) == go::clamp_total(70));
    assert(read<uint32_t>(m, go::SIZE - 4) == 9);
    return 0;
}
