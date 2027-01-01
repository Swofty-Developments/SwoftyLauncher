#pragma once

namespace runtime::tow_pass {

// Whether the slipstream pass guard (tow_pass.cpp) can arm on the running exe: SWOFTY_TOW_PASS is not off and its
// build gate holds. A capacity plan that lets more than 26 cars into Car_Physics_PreAdvance depends on it, since the
// game's own pass overruns its stack arrays past 26.
bool admits();

}
