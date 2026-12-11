#pragma once
#include "core/guards/career/myteam_vehicle_heal_logic.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

// team.select_group: several teams of a box list shown on the Grand Prix and Time Trial team select as one tile, the
// special liveries button stepping through them. Pure logic; team_groups.cpp hooks the screen.
//
// The screen's view model (HomeSoloTeamSelectViewModel) builds one tile per u32 team handle that
// Sess_Get_SelectedEntrantIds gives it (Vm_HomeSoloTeamSelect_Update, call 0x141bf93a7), and keeps the handles in tile
// order at vm+0x868. A handle packs a kind byte with a u16 index into the team tables. The core rewrites that handle
// list before the tiles are built: one handle per group (the member the tile stands for) in group order, then the
// teams of the list that no group names, in list order.

namespace frontend::team_groups {

inline constexpr size_t MAX_PIPS = 9;
inline constexpr uint32_t OUTSIDE_HANDLE = UINT32_MAX;

inline size_t row_target(size_t index, size_t count, bool down)
{
    constexpr size_t columns = 7;
    if (index >= count)
        return index;
    if (down)
        return index < columns && index + columns < count ? index + columns : index;
    return index >= columns ? index - columns : index;
}

struct Text {
    std::string text;
    bool literal = false;
};

struct Member {
    std::string team;
    std::string label;
    Text title, description;
    std::string piece, vehicle;
};

struct Group {
    std::string id;
    Text name;
    int order = 0;
    std::vector<std::string> lists;
    std::vector<Member> members;
};

struct Tile {
    int group = -1;
    std::vector<uint32_t> handles;
    std::vector<size_t> members;
    size_t current = 0;
    uint32_t anchor = OUTSIDE_HANDLE;
};

struct Plan {
    std::vector<uint32_t> ids;
    std::vector<Tile> tiles;
    size_t grouped = 0;
};

inline bool names_list(const Group &g, const std::string &list)
{
    return std::find(g.lists.begin(), g.lists.end(), list) != g.lists.end();
}

// The groups that name the entrant list, lowest order first, then by id.
inline std::vector<size_t> groups_of(const std::vector<Group> &groups, const std::string &list)
{
    std::vector<size_t> out;
    for (size_t i = 0; i < groups.size(); i++)
        if (!list.empty() && names_list(groups[i], list))
            out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [&](size_t a, size_t b) {
        return groups[a].order != groups[b].order ? groups[a].order < groups[b].order : groups[a].id < groups[b].id;
    });
    return out;
}

// The tiles for the list's team handles and their team names: a tile per active group with a member in the list
// (standing for the member `standing` names for the group, else its first member in the list), then a tile per team
// no active group names. A team two groups name stays in the first. An outside member of a composed box browses
// through an in-list anchor until the actual pick, so no absent team handle is passed to the stock screen builder.
inline Plan plan(const std::vector<uint32_t> &ids, const std::vector<std::string> &names, const std::vector<Group> &groups,
                 const std::vector<size_t> &active, const std::map<std::string, std::string> &standing,
                 bool allow_outside = false)
{
    Plan p;
    std::vector<bool> taken(ids.size(), false);
    for (size_t gi : active) {
        const Group &g = groups[gi];
        Tile t;
        t.group = int(gi);
        for (size_t m = 0; m < g.members.size(); m++) {
            uint32_t handle = OUTSIDE_HANDLE;
            bool in_list = false;
            for (size_t i = 0; i < ids.size() && i < names.size(); i++) {
                if (names[i].empty() || names[i] != g.members[m].label)
                    continue;
                in_list = true;
                if (taken[i])
                    continue;
                taken[i] = true;
                handle = ids[i];
                if (t.anchor == OUTSIDE_HANDLE) {
                    t.anchor = handle;
                    t.current = t.handles.size();
                }
                break;
            }
            if (handle != OUTSIDE_HANDLE ||
                (allow_outside && !in_list && !g.members[m].piece.empty() && !g.members[m].vehicle.empty())) {
                t.handles.push_back(handle);
                t.members.push_back(m);
            }
        }
        if (t.anchor == OUTSIDE_HANDLE)
            continue;
        auto s = standing.find(g.id);
        for (size_t k = 0; s != standing.end() && k < t.members.size(); k++)
            if (g.members[t.members[k]].label == s->second)
                t.current = k;
        p.ids.push_back(t.handles[t.current] == OUTSIDE_HANDLE ? t.anchor : t.handles[t.current]);
        p.tiles.push_back(std::move(t));
        p.grouped++;
    }
    for (size_t i = 0; i < ids.size(); i++) {
        if (taken[i])
            continue;
        Tile t;
        t.handles.push_back(ids[i]);
        p.ids.push_back(ids[i]);
        p.tiles.push_back(std::move(t));
    }
    return p;
}

// Steps the tile to its next member; false when it has fewer than two.
inline bool step(Tile &t)
{
    if (t.group < 0 || t.handles.size() < 2)
        return false;
    t.current = (t.current + 1) % t.handles.size();
    return true;
}

// The picker's line under the model's name: its place among the tile's members.
inline std::string place_text(const Tile &t) { return std::to_string(t.current + 1) + " / " + std::to_string(t.handles.size()); }

enum class Pip { hidden, selected, inactive };

inline Pip pip_state(const Tile &tile, size_t index)
{
    if (index >= tile.handles.size())
        return Pip::hidden;
    return index == tile.current ? Pip::selected : Pip::inactive;
}

// SWOFTY_TEAM_GROUPS_PROBE=<group>:<vehicle label>: next_pip on that group's tile spawns the labelled vehicle on the
// turntable from its vehicle handle instead of stepping, whether or not the list holds it.
struct Probe {
    std::string group, label;
};

inline Probe probe_of(const std::string &text)
{
    size_t colon = text.find(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 >= text.size())
        return {};
    return {text.substr(0, colon), text.substr(colon + 1)};
}

// The handle of the database vehicle labelled `label` (its row's _metadata_, at +0x70 of the vehicle): kind 0 with
// its slot in the entrants system's stock vehicle table ([entrants+0x328], 16-byte slots, the vehicle at +8), which
// holds every vehicle of the database, not only the list's. NO_VEHICLE when no slot holds it; count is the table's.
template <class Mem> uint32_t vehicle_handle(Mem &mem, uint64_t entrants, const std::string &label, size_t &count)
{
    namespace mh = runtime::myteam_heal;
    uint64_t begin = 0;
    count = 0;
    if (label.empty() || !mh::slots(mem, entrants, mh::KIND_STOCK, begin, count))
        return mh::NO_VEHICLE;
    size_t n = std::min<size_t>(std::min(count, mh::MAX_SLOTS), 0x10000);
    std::string name;
    for (size_t i = 0; i < n; i++) {
        uint64_t v = 0;
        if (!mem.u64(begin + i * mh::SLOT_SIZE + mh::SLOT_VEHICLE, v) || !v)
            continue;
        if (mh::label(mem, v, name) && name == label)
            return uint32_t(mh::KIND_STOCK) | uint32_t(i) << 16;
    }
    return mh::NO_VEHICLE;
}

}
