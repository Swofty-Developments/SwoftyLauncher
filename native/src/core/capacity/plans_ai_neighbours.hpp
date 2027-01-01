#pragma once

#include "core/capacity/relocate_logic.hpp"

namespace swofty_core::capacity::ai_neighbours {

extern const Plan plan;

// True once the plan applied: core code that reads a neighbour mask reads all 64 bits only then.
bool live();

}
