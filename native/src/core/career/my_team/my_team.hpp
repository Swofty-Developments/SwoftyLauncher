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

int pick_team(SwoftyText request_json);
int hide_setup_tile(const char *tile, int on);
// The team picker's hooks (picker.cpp): a route the game runs while the picker is open (true when renamed), and Back
// to the team icons step.
bool picker_route(const std::string &route, void *name);
void picker_back();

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
