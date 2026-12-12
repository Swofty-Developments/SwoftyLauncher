#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "sites.h"

// The core's own database of game sites (native/f1m/re/db, compiled in as sites.h by tools/sites.py): the builds it
// knows, and the rows its capabilities need, each of which must match exactly once on the running build.
namespace f1m {

// The known build with this SHA-256, or nullptr: on any other exe every capability is unavailable: build.
const SwoftyF1mKnownBuild *known_build(std::string_view sha256);

struct Section {
    std::string name;
    const uint8_t *start = nullptr;
    size_t size = 0;
};

struct RowResult {
    std::string id;
    uintptr_t address = 0;
    // Empty when the row resolved to exactly one match; else why not.
    std::string why;
};

// Each row's match in `sections` (the running exe's image).
std::vector<RowResult> resolve_rows(const SwoftyF1mSiteRow *rows, size_t count, const std::vector<Section> &sections);
std::vector<RowResult> resolve_rows(const std::vector<Section> &sections);

} // namespace f1m
