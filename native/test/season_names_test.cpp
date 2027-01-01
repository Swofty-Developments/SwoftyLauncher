#include "core/guards/career/season_names_logic.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace sn = runtime::season_names;
using sn::Value;

namespace {

int failed = 0;

void check(bool ok, const char *what)
{
    if (!ok) {
        std::printf("FAIL %s\n", what);
        ++failed;
    }
}

Value team(int slot, const char *ref)
{
    Value t = Value::object();
    t["slot"] = Value(slot);
    t["team"] = Value(ref);
    return t;
}

Value identity(const Value &title)
{
    Value names = Value::object();
    names["title"] = title;
    Value r = Value::object();
    r["names"] = names;
    return r;
}

}

int main()
{
    const std::vector<uint32_t> slots{169, 167, 0, 185};
    check(sn::slot_of(169u << 16, slots) == 1, "the first slot's team");
    check(sn::slot_of(185u << 16, slots) == 4, "a later slot's team");
    check(sn::slot_of((169u << 16) | 1, slots) == 0, "a custom team with the same number is not the database team");
    check(sn::slot_of(0, slots) == 0, "no stat id takes no slot, an empty slot included");
    check(sn::slot_of(200u << 16, slots) == 0, "a team outside the table");
    check(sn::slot_of(169u << 16, {}) == 0, "a career with no slot table");

    check(sn::past(false, false, 0, 1), "an earlier season");
    check(!sn::past(true, false, 0, 1), "a row the game builds for the current season");
    check(!sn::past(false, true, 0, 1), "a row the game writes no team name for");
    check(!sn::past(false, false, 1, 1), "the current season");
    check(!sn::past(false, false, 2, 1), "a season not reached");
    check(!sn::past(false, false, 0, 0xffffffffu), "a current season that cannot be one");

    Value teams = Value::array();
    teams.push_back(team(1, "pack/old_one|game/mercedes|constructor/old_one?"));
    teams.push_back(team(2, "missing/pack|game/ferrari|constructor/two?"));
    teams.push_back(team(3, "game/williams"));
    teams.push_back(team(4, "missing/pack?"));
    Value season = Value::object();
    season["teams"] = teams;

    Value literal = Value::object();
    literal["literal"] = Value("Constructor Two");
    auto records = [&](const std::string &id) {
        if (id == "pack/old_one")
            return identity(Value("lng_pack_old_one"));
        if (id == "constructor/two")
            return identity(literal);
        if (id.rfind("game/", 0) == 0)
            return identity(Value("lng_team_today"));
        return Value();
    };
    check(sn::name_of(season, 1, records) == "lng_pack_old_one", "the pack's name for that year");
    check(sn::name_of(season, 2, records) == "Constructor Two", "the next name when the pack is not there");
    check(sn::name_of(season, 3, records).empty(), "a game team keeps what the game shows");
    check(sn::name_of(season, 4, records).empty(), "no identity there");
    check(sn::name_of(season, 5, records).empty(), "no such slot");
    check(sn::name_of(Value(), 1, records).empty(), "no season record");

    if (!failed)
        std::printf("season names: ok\n");
    return failed ? 1 : 0;
}
