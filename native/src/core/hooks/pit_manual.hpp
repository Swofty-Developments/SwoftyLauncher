#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "swofty_api.h"

// The manual pit stop and box release of the session operations (pit_manual.cpp, pit_manual_logic.hpp).
namespace swofty_core::hooks::pit_manual {

// SWOFTY_ASSET_UNAVAILABLE when the sites did not all install, SWOFTY_REFUSED outside a single-player session or for a
// car no local player drives, SWOFTY_ASSET_INVALID for bad arguments. Turning a setting off never fails that way.
int set_manual_stop(uint32_t car, uint32_t on, uint32_t minigame);
int set_release(uint32_t car, uint32_t release);
int read(uint32_t car, SwoftyManualStop *out);
// Every change of a car's pit status (car_live.cpp), and where the lane keeps it (read_pit_slot).
void on_status(uint32_t car, uint32_t status, uintptr_t slot);
// Around the game's own status function, on its thread; before is the car's status on the way in, when read.
void status_change_begins(uint32_t car, std::optional<uint32_t> before);
void status_change_ends();
void addon_faulted(const std::string &addon);
// The session ended: no stop is under way, and what was asked for stays until the next one starts.
void session_ended();
void reset();

}
