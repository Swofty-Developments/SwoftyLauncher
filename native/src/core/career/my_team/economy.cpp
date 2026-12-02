#include "core/career/my_team/my_team.hpp"

namespace career::my_team {

int cash(int64_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

int add_cash(int64_t) { return SWOFTY_ASSET_UNAVAILABLE; }

int resource_points(int64_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

int add_resource_points(int64_t) { return SWOFTY_ASSET_UNAVAILABLE; }

int facilities(char *, size_t, size_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

int set_facility(SwoftyText) { return SWOFTY_ASSET_UNAVAILABLE; }

int renown(int32_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

int add_renown(int32_t) { return SWOFTY_ASSET_UNAVAILABLE; }

int snapshot(char *, size_t, size_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

}
