#include "sites.hpp"

#include <cstring>

#include "pattern_scan.h"

namespace f1m {

const SwoftyF1mKnownBuild *known_build(std::string_view sha256)
{
    if (sha256.size() != 64)
        return nullptr;
    for (const auto &b : SWOFTY_F1M_KNOWN_BUILDS) {
        bool same = true;
        for (size_t i = 0; i < 64 && same; i++) {
            char c = sha256[i];
            if (c >= 'A' && c <= 'F')
                c = static_cast<char>(c - 'A' + 'a');
            same = c == b.sha256[i];
        }
        if (same)
            return &b;
    }
    return nullptr;
}

std::vector<RowResult> resolve_rows(const SwoftyF1mSiteRow *rows, size_t count, const std::vector<Section> &sections)
{
    std::vector<RowResult> out;
    out.reserve(count);
    for (size_t r = 0; r < count; r++) {
        RowResult res;
        res.id = rows[r].id;
        if (!rows[r].pattern) {
            res.why = "not found yet (no signature for this build)";
            out.push_back(std::move(res));
            continue;
        }
        int pat[512];
        int n = parse_pattern(rows[r].pattern, pat, 512);
        int a1, a2;
        if (n <= 0 || !pick_anchors(pat, n, &a1, &a2)) {
            res.why = "its signature does not parse";
            out.push_back(std::move(res));
            continue;
        }
        int hits = 0;
        uintptr_t first = 0;
        bool searched = false;
        for (const auto &s : sections) {
            if (rows[r].section && s.name != rows[r].section)
                continue;
            searched = true;
            uintptr_t at = 0;
            int h = scan_range(s.start, s.start + s.size, pat, n, a1, a2, &at);
            if (h && !hits)
                first = at;
            hits += h;
        }
        if (!searched)
            res.why = std::string("the exe has no ") + (rows[r].section ? rows[r].section : "section") + " section";
        else if (!hits)
            res.why = "no match on this build";
        else if (hits > 1)
            res.why = std::to_string(hits) + " matches on this build (needs exactly one)";
        else
            res.address = first;
        out.push_back(std::move(res));
    }
    return out;
}

std::vector<RowResult> resolve_rows(const std::vector<Section> &sections)
{
    return resolve_rows(SWOFTY_F1M_SITE_ROWS, sizeof SWOFTY_F1M_SITE_ROWS / sizeof *SWOFTY_F1M_SITE_ROWS, sections);
}

} // namespace f1m
