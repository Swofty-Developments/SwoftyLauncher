#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include <swofty/json.hpp>

// A finished season's team names (season_names.cpp), without the game. A season results row names its team by the
// game's team key, so it shows whatever that team is called now; the career.season record of the season's year says
// which team identity held the key's career slot then.

namespace runtime::season_names {

using swofty::json::Value;

constexpr uint32_t MOST_SEASONS = 128;

// Whether a row is one whose name may be replaced: an earlier season's, for which the game writes a team name.
inline bool past(bool shows_current_season, bool writes_no_name, uint32_t season, uint32_t current)
{
    return !shows_current_season && !writes_no_name && season < current && current < MOST_SEASONS;
}

// The career slot, from 1, of a team key: a database team's (kind 0) stat id in the data group's slot table
// (career::set_slots); 0 for none.
inline int slot_of(uint32_t team_key, const std::vector<uint32_t> &slot_teams)
{
    if (team_key & 0xff)
        return 0;
    for (size_t i = 0; i < slot_teams.size(); ++i)
        if (slot_teams[i] && slot_teams[i] == team_key >> 16)
            return int(i + 1);
    return 0;
}

// What the season record's team in `slot` is called: its identity's names.title as the game's team row holds it (a
// lang key, or a literal). `identity(id)` is that team.identity record, or a null value for one that isn't there. The
// first alternative of the slot's team ref that is there counts, the game's own teams left out: those show today's
// names already. Empty for no such slot or alternative.
template <class Identity> std::string name_of(const Value &season, int slot, Identity &&identity)
{
    const swofty::json::Array *teams = season["teams"].if_array();
    if (!teams || slot <= 0)
        return {};
    for (const Value &team : *teams) {
        if (!team["slot"].is_int() || team["slot"].as_int() != slot)
            continue;
        std::string_view chain = team["team"].as_string();
        while (!chain.empty()) {
            const size_t bar = chain.find('|');
            std::string id(chain.substr(0, bar));
            chain = bar == std::string_view::npos ? std::string_view() : chain.substr(bar + 1);
            if (!id.empty() && id.back() == '?')
                id.pop_back();
            if (id.empty() || id.rfind("game/", 0) == 0)
                continue;
            const Value record = identity(id);
            if (!record.is_object())
                continue;
            const Value &title = record["names"]["title"];
            if (title.is_string())
                return std::string(title.as_string());
            return title.is_object() ? std::string(title["literal"].as_string()) : std::string();
        }
        return {};
    }
    return {};
}

}
