#pragma once

#include "core/capacity/port_logic.hpp"
#include "core/capacity/relocate_logic.hpp"

#include <cstddef>
#include <span>

namespace swofty_core::capacity::port {

// For a plan's finish (port_logic.hpp): checks every port on the running build (its thunk's bytes, the body's .pdata
// entry, length, hash and unwind info, or for a leaf that no .pdata entry covers it), copies each body next to the
// image with its sites on its set's extension stubs and its wide offsets on wide runs (a set of NO_EXTENSION holds
// ports with wide offsets only), registers the copies' unwind entries and retargets every thunk at
// its copy (retarget_jumps). All or none across the sets: false, logged, when one port does not check out; nothing of
// them is then live. The copies stay for the process.
bool apply_ports(const Plan &p, std::span<const PortSet> sets);

// The ports of one extension, extension x, with optional earlier-applied foreign extensions.
bool apply_ports(const Plan &p, size_t x, std::span<const Port> ports, std::span<const ForeignExtension> foreign = {});

}
