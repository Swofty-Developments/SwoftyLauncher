#include "core/render/postfx/stock_lens_logic.hpp"

#include <cassert>
#include <cstdio>

using namespace render::postfx;
using render::StockEffect;

int main()
{
    StockLensRequests requests;
    StockLensSnapshot snapshot;
    constexpr auto water = StockEffect::lens_waterdrops;
    constexpr auto dry = StockEffect::dry_screen_splats;
    constexpr When cockpit{1u << COCKPIT, 0};
    constexpr When offset{1u << TCAM_OFFSET, PAUSED | REPLAY};
    auto publish = [&](bool first_enabled = true) {
        StockLensSnapshot::Masks masks{};
        if (first_enabled)
            requests.add_views(masks, "first", "lens", cockpit);
        requests.add_views(masks, "second", "lens", cockpit);
        requests.add_views(masks, "first", "other", offset);
        snapshot.publish(masks);
    };

    assert(!snapshot.suppresses(water, COCKPIT, 0, true));
    requests.set("first", "lens", true, water);
    requests.set("first", "lens", true, water);
    requests.set("second", "lens", true, water);
    requests.set("first", "other", true, dry);
    publish();
    // Eligibility is available before the pass ever records or receives data.
    assert(snapshot.suppresses(water, COCKPIT, 0, true));
    assert(snapshot.suppresses(water, COCKPIT, REPLAY | PAUSED, true));
    assert(!snapshot.suppresses(water, COCKPIT, 0, false));
    for (auto flag : {MENU, CUTSCENE, SPECTATING, PHOTO})
        assert(!snapshot.suppresses(water, COCKPIT, flag, true));
    assert(!snapshot.suppresses(water, TRACKSIDE, 0, true));
    assert(!snapshot.suppresses(water, TCAM_OFFSET, 0, true));
    assert(snapshot.suppresses(dry, TCAM_OFFSET, 0, true));
    assert(!snapshot.suppresses(dry, TCAM_OFFSET, PAUSED, true));
    assert(!snapshot.suppresses(dry, TCAM_OFFSET, REPLAY, true));
    assert(!snapshot.suppresses(dry, TCAM_OFFSET, PAUSED | REPLAY, true));
    assert(!snapshot.suppresses(dry, COCKPIT, 0, true));
    assert(!snapshot.suppresses(dry, VIEWS, 0, true));

    publish(false);
    assert(snapshot.suppresses(water, COCKPIT, 0, true));
    requests.set("second", "lens", false, water);
    publish(false);
    assert(!snapshot.suppresses(water, COCKPIT, 0, true));
    publish();
    assert(snapshot.suppresses(water, COCKPIT, 0, true));
    requests.set("first", "lens", false, water);
    publish();
    assert(!snapshot.suppresses(water, COCKPIT, 0, true));
    assert(snapshot.suppresses(dry, TCAM_OFFSET, 0, true));

    StockLensSnapshot::Masks masks{};
    requests.add_views(masks, "first", "other", When{1u << TRACKSIDE, 0});
    requests.add_views(masks, "first", "other", When{});
    snapshot.publish(masks);
    assert(!snapshot.suppresses(dry, TRACKSIDE, 0, true));
    assert(!snapshot.suppresses(dry, TCAM_OFFSET, 0, true));
    puts("Stock lens suppression policy passed.");
}
