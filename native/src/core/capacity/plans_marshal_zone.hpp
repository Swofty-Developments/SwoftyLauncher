#pragma once

#include "core/capacity/relocate_logic.hpp"

namespace swofty_core::capacity::marshal_zone {

extern const Plan plan;

// True once the plan applied: the zone table holds every vehicle id, so the marshal zone clamp lets them all through.
bool grown();

}
