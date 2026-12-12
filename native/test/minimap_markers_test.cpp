#include "core/capacity/minimap_markers_logic.hpp"

#include <cassert>
#include <cstdint>

namespace mm = swofty_core::capacity::minimap_markers;

namespace {

constexpr uint32_t STOCK_TABLE[mm::STOCK_MARKERS] = {
    0xf47ec68d, 0xf47ec68e, 0xf47ec68f, 0xf47ec690, 0xf47ec691, 0xf47ec692, 0xf47ec693, 0xf47ec694, 0xf47ec695,
    0xf47ec6ad, 0xf47ec6ae, 0xf47ec6af, 0xf47ec6b0, 0xf47ec6b1, 0xf47ec6b2, 0xf47ec6b3, 0xf47ec6b4, 0xf47ec6b5,
    0xf47ec6b6, 0xf47ec6ce, 0xf47ec6cf, 0xf47ec6d0, 0xf47ec6d1, 0xf47ec6d2, 0xf47ec6d3, 0xf47ec6d4,
};

uint32_t djb2_digits(uint32_t prefix, size_t number)
{
    uint32_t h = prefix;
    h = h * 33 + uint32_t('0' + number / 10);
    return h * 33 + uint32_t('0' + number % 10);
}

} // namespace

int main()
{
    for (size_t i = 0; i < mm::STOCK_MARKERS; i++)
        assert(mm::name_hash(i) == STOCK_TABLE[i]);
    const uint32_t inverse = 0x3e0f83e1;
    static_assert(uint32_t(33u * 0x3e0f83e1u) == 1);
    const uint32_t prefix = ((mm::NAME_HASH_00 - '0') * inverse - '0') * inverse;
    for (size_t i = 0; i < mm::MARKERS; i++)
        assert(mm::name_hash(i) == djb2_digits(prefix, i + 1));
    for (size_t i = 1; i < mm::MARKERS; i++)
        assert(mm::name_hash(i) != mm::name_hash(i - 1));
    return 0;
}
