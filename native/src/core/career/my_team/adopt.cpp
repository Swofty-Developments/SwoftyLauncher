#include "core/career/my_team/my_team.hpp"

namespace career::my_team {

int team(SwoftyMyTeamInfo *) { return SWOFTY_ASSET_UNAVAILABLE; }

int grid_teams(const char *, char *, size_t, size_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

int adopt(SwoftyText) { return SWOFTY_ASSET_UNAVAILABLE; }

int adoption(char *, size_t, size_t *) { return SWOFTY_ASSET_UNAVAILABLE; }

int clear_adoption() { return SWOFTY_ASSET_UNAVAILABLE; }

}
