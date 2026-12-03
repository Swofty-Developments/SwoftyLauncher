#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include <swofty_api.h>

// SwoftyCoreMyTeam's slots. table.cpp builds the table; each lane defines its own block in its own files:
// adopt*.cpp (ADOPT), picker*.cpp (WIZARD), economy*.cpp (ECON).

namespace career::my_team {

int team(SwoftyMyTeamInfo *out);
int grid_teams(const char *data_group, char *json, size_t cap, size_t *len);
int adopt(SwoftyText request_json);
int adoption(char *json, size_t cap, size_t *len);
int clear_adoption();
// An adopted career's sessions load the stock world, not the My Team one (adopt.cpp); career.cpp calls these on the
// load and unload edges.
void career_loaded();
void career_unloaded();
// True when route opens one of a created team's livery, colour, badge or decal editors and the loaded career runs an
// adopted team; the route is refused with a popup (career_start.cpp's route wrap).
bool editor_route(const std::string &route);
// The game's name for a database team label in the current language (grid.cpp); the label when it has none.
std::string team_display_name(const std::string &label);

int pick_team(SwoftyText request_json);
int hide_setup_tile(const char *tile, int on);

int cash(int64_t *balance);
int add_cash(int64_t amount);
int resource_points(int64_t *points);
int add_resource_points(int64_t amount);
int facilities(char *json, size_t cap, size_t *len);
int set_facility(SwoftyText request_json);
int renown(int32_t *value);
int add_renown(int32_t delta);
int snapshot(char *json, size_t cap, size_t *len);

}
