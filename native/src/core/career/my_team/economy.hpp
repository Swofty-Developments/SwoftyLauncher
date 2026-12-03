#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "swofty_api.h"

// The ECON slots of SwoftyMyTeam (economy.cpp): the loaded career's player team. Flow thread only.
namespace career::my_team::econ {

int cash(int64_t *balance);
int add_cash(int64_t amount);
int resource_points(int64_t *points);
int add_resource_points(int64_t amount);
int facilities(char *json, size_t cap, size_t *len);
int set_facility(SwoftyText request_json);
int renown(double *points, int32_t *level);
int add_renown(double delta);
int add_sponsor_loyalty(int32_t amount, uint32_t reason);
int snapshot(char *json, size_t cap, size_t *len);

// The test agent's my_team.* paths: read my_team.snapshot | cash | resource_points | renown | facilities; set
// my_team.add_cash | add_resource_points | add_renown (a number) or my_team.set_facility (the request as a JSON string).
bool test_read(const std::string &path, std::string &out, std::string &why);
bool test_set(const std::string &path, double number, const std::string &text, std::string &out, std::string &why);

}
