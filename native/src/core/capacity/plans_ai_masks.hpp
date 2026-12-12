#pragma once

#include "core/capacity/relocate_logic.hpp"

namespace swofty_core::capacity::ai_masks {

extern const Plan plan;

// True once the plan applied: a port of a body that touches the masks widens its copy only then.
bool live();

}
