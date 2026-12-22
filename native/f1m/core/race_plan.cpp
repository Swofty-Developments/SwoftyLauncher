#include "race_plan.hpp"

#include <algorithm>

#include <swofty/json.hpp>

namespace f1m::race_plan {

namespace {

uint8_t strategist_pace(uint8_t pace)
{
    if (pace < 2)
        return 2;
    return pace == 3 || pace == 4 ? 0 : 1;
}

} // namespace

std::optional<Plan> read(Platform &p, uintptr_t handlers, unsigned car)
{
    uintptr_t plans = 0, active = 0, stints = 0;
    uint8_t whose = 0;
    int32_t count = 0;
    if (!handlers || !p.get(handlers + PLANS, &plans) || !plans)
        return std::nullopt;
    uintptr_t mine = plans + CARS + (car & 1) * CAR_STRIDE;
    if (!p.get(mine, &whose) || whose != car || !p.get(mine + ACTIVE, &active) || !active || !p.get(active + STINTS, &stints) ||
        !stints || !p.get(active + STINTS + 8, &count) || count < 1 || count > static_cast<int32_t>(MAX_STINTS))
        return std::nullopt;
    Plan plan(static_cast<size_t>(count));
    for (size_t i = 0; i < plan.size(); i++) {
        uintptr_t at = stints + i * STINT;
        if (!p.get(at + STINT_TYPE, &plan[i].type) || !p.get(at + STINT_TYRE, &plan[i].tyre) ||
            !p.get(at + STINT_LAP, &plan[i].lap) || !p.get(at + STINT_PACE, &plan[i].pace))
            return std::nullopt;
    }
    return plan;
}

std::string dump(const Plan &plan)
{
    swofty::json::Array stints;
    for (const Stint &s : plan) {
        swofty::json::Object o;
        o["tyre"] = static_cast<int64_t>(s.tyre);
        o["tyre_type"] = static_cast<int64_t>(s.type);
        o["lap"] = static_cast<int64_t>(s.lap);
        o["pace"] = static_cast<int64_t>(s.pace);
        stints.push_back(std::move(o));
    }
    swofty::json::Object o;
    o["stints"] = std::move(stints);
    return swofty::json::dump(swofty::json::Value(std::move(o)));
}

std::optional<Plan> parse(std::string_view args, std::string *why)
{
    swofty::json::Error err;
    const auto o = swofty::json::parse(args.empty() ? std::string_view("null") : args, &err);
    const auto *stints = err.ok() ? o["stints"].if_array() : nullptr;
    if (!stints || stints->empty() || stints->size() > MAX_STINTS) {
        *why = "plan takes {\"stints\": [1.." + std::to_string(MAX_STINTS) + " of {tyre, tyre_type, lap, pace}]}";
        return std::nullopt;
    }
    Plan plan;
    for (const auto &s : *stints) {
        auto in = [&](const char *key, int64_t max) { return s[key].is_int() && s[key].as_int() >= 0 && s[key].as_int() <= max; };
        if (!in("tyre", 255) || !in("tyre_type", 255) || !in("lap", 255) || !in("pace", 4)) {
            *why = "a stint is {tyre 0..255, tyre_type 0..255, lap 0..255, pace 0..4}";
            return std::nullopt;
        }
        plan.push_back({static_cast<uint8_t>(s["tyre"].as_int()), static_cast<uint8_t>(s["tyre_type"].as_int()),
                        static_cast<uint8_t>(s["pace"].as_int()), static_cast<int32_t>(s["lap"].as_int())});
    }
    return plan;
}

std::vector<Entry> left(const Plan &plan, uint8_t tyre, int32_t done)
{
    int32_t lap = std::max(done, 0) + 1;
    std::optional<size_t> on;
    for (size_t i = 0; i < plan.size(); i++)
        if (plan[i].tyre == tyre && (!on || plan[i].lap <= lap))
            on = i;
    std::vector<Entry> out = {{tyre, 0, on ? strategist_pace(plan[*on].pace) : uint8_t(1)}};
    for (size_t i = on ? *on + 1 : 0; i < plan.size(); i++) {
        if (!on && plan[i].lap <= lap)
            continue;
        int32_t laps = std::clamp(plan[i].lap - lap, out.back().laps + 1, 255);
        out.push_back({plan[i].tyre, static_cast<uint8_t>(laps), strategist_pace(plan[i].pace)});
    }
    return out;
}

std::optional<std::string> give(Platform &p, uintptr_t strategist, const std::vector<Entry> &entries)
{
    static_assert(sizeof(Entry) == ENTRY);
    uintptr_t at = 0;
    int32_t room = 0;
    if (!p.get(strategist + AI_PLAN, &at) || !p.get(strategist + AI_PLAN + 12, &room))
        return "the car's plan does not read";
    if (!at || room < static_cast<int32_t>(entries.size()))
        return "the game has no room for a plan of " + std::to_string(entries.size()) + " stints";
    if (!p.write(at, entries.data(), entries.size() * ENTRY) ||
        !p.put(strategist + AI_PLAN + 8, static_cast<int32_t>(entries.size())) || !p.put(strategist + AI_PACE, entries[0].pace))
        return "the car's plan does not take a write";
    return std::nullopt;
}

} // namespace f1m::race_plan
