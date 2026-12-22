// Host unit test of draw.guard's match (native/f1m/common/draw_guard.h): only the one fault in the one RenoirCore build
// is answered.
#include "draw_guard.h"

#include <cstring>
#include <vector>

#include "check.hpp"

using check::expect;

static std::vector<uint8_t> module()
{
    std::vector<uint8_t> m(0x13000, 0);
    uint32_t nt = 0x80, stamp = SWOFTY_F1M_DRAW_STAMP, size = SWOFTY_F1M_DRAW_IMAGE_SIZE;
    memcpy(&m[0x3c], &nt, 4);
    memcpy(&m[nt + 8], &stamp, 4);
    memcpy(&m[nt + 0x50], &size, 4);
    const uint8_t fault[] = {0xf6, 0x40, 0x14, 0x40, 0x0f, 0x85};
    const uint8_t last[] = {0xc6, 0x44, 0x24, 0x30, 0x01, 0x48, 0x8b, 0x8d, 0x68, 0x05, 0x00, 0x00, 0x0f, 0x57, 0xc0};
    memcpy(&m[SWOFTY_F1M_DRAW_FAULT], fault, sizeof fault);
    memcpy(&m[SWOFTY_F1M_DRAW_LAST], last, sizeof last);
    return m;
}

int main()
{
    auto m = module();
    const uint8_t *image = m.data();
    std::vector<uint8_t> frame(0x600, 0);
    uint32_t count = 2;
    memcpy(&frame[SWOFTY_F1M_DRAW_COUNT], &count, 4);
    auto resume = [&](const uint8_t *at, uintptr_t offset, uint64_t target, uint64_t rax, uint64_t next) {
        return swofty_f1m_draw_resume(at, offset, target, rax, next, frame.data());
    };
    expect(resume(image, 0x122e6, 0x14, 0, 1) == (uintptr_t)image + 0x1139e,
           "a last image with no texture resumes on the last image's path");
    expect(!resume(image, 0x122e6, 0x14, 0, 0) && !resume(image, 0x122e6, 0x14, 0, 2),
           "a null image with more after it, or an index past the count, is left alone");
    expect(!resume(image, 0x122e2, 0x14, 0, 1), "another instruction is left alone");
    expect(!resume(image, 0x122e6, 0x1014, 0x1000, 1), "a read through a pointer that is not null is");
    expect(!resume(image, 0x122e6, 0x18, 0, 1), "another address read is");
    expect(!resume(nullptr, 0x122e6, 0x14, 0, 1), "no module is");
    for (size_t at : {size_t{0x88}, size_t{0xd0}, size_t{SWOFTY_F1M_DRAW_FAULT}, size_t{SWOFTY_F1M_DRAW_LAST}}) {
        auto other = module();
        other[at] ^= 1;
        expect(!resume(other.data(), 0x122e6, 0x14, 0, 1), "another build of the module is left alone");
    }
    return check::done("f1m draw guard");
}
