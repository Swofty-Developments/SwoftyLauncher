#include "core/render/postfx/stock_lens_logic.hpp"

#include <cassert>
#include <cstdio>

using namespace render::postfx;

int main()
{
    StockLensRequest request;
    constexpr When cockpit{1u << COCKPIT, 0};
    constexpr When mounted{(1u << TCAM) | (1u << NOSE), PHOTO};
    auto eligible = [&](unsigned frame, uint32_t serial, When when, uint32_t view, uint32_t flags = 0, bool valid = true) {
        return request.eligible(frame, serial, when, view, flags, valid);
    };

    assert(request.set("visor", "lens", true));
    assert(request.matches("visor", "lens"));
    assert(!request.set("another", "lens", true));
    assert(!request.set("visor", "washout", false));
    assert(!eligible(10, 5, cockpit, COCKPIT));

    request.recorded(10, 5);
    assert(eligible(10, 5, cockpit, COCKPIT));
    assert(eligible(11, 5, cockpit, COCKPIT, REPLAY | PAUSED));
    assert(!eligible(12, 5, cockpit, COCKPIT));
    assert(!eligible(11, 6, cockpit, COCKPIT));
    assert(!eligible(11, 5, cockpit, COCKPIT, 0, false));
    assert(!eligible(11, 5, cockpit, COCKPIT, MENU));
    assert(!eligible(11, 5, cockpit, COCKPIT, CUTSCENE));
    assert(!eligible(11, 5, cockpit, COCKPIT, SPECTATING));
    assert(!eligible(11, 5, cockpit, COCKPIT, PHOTO));
    assert(!eligible(11, 5, When{}, COCKPIT));
    assert(!eligible(11, 5, mounted, COCKPIT));
    assert(eligible(11, 5, mounted, TCAM));
    assert(eligible(11, 5, mounted, NOSE));
    assert(!eligible(11, 5, When{1u << TRACKSIDE, 0}, TRACKSIDE));
    assert(!eligible(11, 5, When{1u << REVERSE_POD, 0}, REVERSE_POD));
    assert(!eligible(11, 5, When{1u << CHASE_NEAR, 0}, CHASE_NEAR));
    assert(!eligible(11, 5, mounted, 32));

    assert(request.set("visor", "lens", false));
    assert(!eligible(11, 5, cockpit, COCKPIT));
    assert(request.set("another", "lens", true));
    assert(!eligible(11, 5, cockpit, COCKPIT));
    puts("Stock lens suppression policy passed.");
}
