#pragma once

namespace career::ops::live {

// Checks each human's teammate rival against the line-up and, with
// SWOFTY_TEAMMATE_RIVAL_REFRESH=1, has the game rebuild the rivalries when one
// is out of date (rival_logic.hpp). On the flow thread.
void check_teammate_rivals(const char *moment);

} // namespace career::ops::live
