#include "knowledge.hpp"

#include <cmath>

#include <swofty/json.hpp>

#include "orders.hpp"
#include "recording.hpp"

namespace f1m::knowledge {

namespace {

// The car's block in the weekend that runs `sim`; 0 when there is none.
uintptr_t block_of(Platform &p, uintptr_t sim, uintptr_t handlers, unsigned car)
{
    uintptr_t weekend = 0, runs = 0;
    if (!sim || !handlers || car >= car_count(p, sim) || !p.get(handlers + setup::WEEKEND, &weekend) || !weekend ||
        !p.get(weekend + recording::WEEKEND_SIM, &runs) || runs != sim)
        return 0;
    return setup::block(weekend, car) - setup::IN_BLOCK;
}

std::optional<int64_t> whole(Platform &p, uintptr_t at)
{
    float v = 0;
    if (!p.get(at, &v) || !(v >= 0 && v <= 1))
        return std::nullopt;
    return std::llround(double(v) * double(WHOLE));
}

std::optional<Values> values_at(Platform &p, uintptr_t block)
{
    Values v;
    auto track = whole(p, block + TRACK);
    if (!track)
        return std::nullopt;
    v.track = *track;
    for (size_t i = 0; i < PART_COUNT; i++) {
        auto part = whole(p, block + PARTS + i * PART_STRIDE);
        if (!part)
            return std::nullopt;
        v.parts[i] = *part;
    }
    return v;
}

std::optional<Values> parse(const swofty::json::Value &o)
{
    auto take = [](const swofty::json::Value &n, int64_t *out) {
        if (!n.is_int() || n.as_int() < 0 || n.as_int() > WHOLE)
            return false;
        *out = n.as_int();
        return true;
    };
    Values v;
    const auto *parts = o["parts"].if_array();
    if (!take(o["track"], &v.track) || !parts || parts->size() != PART_COUNT)
        return std::nullopt;
    for (size_t i = 0; i < PART_COUNT; i++)
        if (!take((*parts)[i], &v.parts[i]))
            return std::nullopt;
    return v;
}

float share(int64_t v) { return static_cast<float>(double(v) / double(WHOLE)); }

bool write(Platform &p, uintptr_t block, const Values &v)
{
    uintptr_t data = 0;
    float track_weight = 0, parts_weight = 0;
    auto weight = [&](uintptr_t off, float *out) { return p.get(data + off, out) && *out >= 0 && *out <= MAX_WEIGHT; };
    if (!p.get(block + DATA, &data) || !data || !weight(TRACK_WEIGHT, &track_weight) || !weight(PARTS_WEIGHT, &parts_weight))
        return false;
    float sum = 0;
    bool wrote = p.put(block + TRACK, share(v.track));
    for (size_t i = 0; i < PART_COUNT; i++) {
        sum += share(v.parts[i]);
        wrote = wrote && p.put(block + PARTS + i * PART_STRIDE, share(v.parts[i]));
    }
    return wrote && p.put(block + TRACK_SHARE, share(v.track) * track_weight) &&
           p.put(block + PARTS_SHARE, sum / float(PART_COUNT) * parts_weight) && p.put(block + CHANGED, uint8_t(1));
}

} // namespace

std::optional<Values> read(Platform &p, uintptr_t sim, uintptr_t handlers, unsigned car)
{
    const uintptr_t block = block_of(p, sim, handlers, car);
    return block ? values_at(p, block) : std::nullopt;
}

std::string Sender::due(Platform &p, uintptr_t sim, uintptr_t handlers, const std::map<uint8_t, Controller> &driving,
                        int64_t now_ms)
{
    float second = 0;
    if (!p.get(sim + sim::SECOND, &second))
        return {};
    // The session's last second goes out whenever it comes, as no other follows it.
    const bool over = orders::before_session(p, sim);
    if (sent_ms_ && second >= second_ && !over && now_ms - *sent_ms_ < INTERVAL_MS)
        return {};
    second_ = second;
    sent_ms_ = now_ms;
    swofty::json::Array cars;
    for (const auto &[car, who] : driving) {
        if (who == Controller::ai || orders::own_car(p, sim, car))
            continue;
        const auto v = read(p, sim, handlers, car);
        if (!v)
            continue;
        swofty::json::Object o;
        o["car"] = static_cast<int64_t>(car);
        o["track"] = v->track;
        swofty::json::Array parts;
        for (int64_t part : v->parts)
            parts.emplace_back(part);
        o["parts"] = std::move(parts);
        cars.emplace_back(std::move(o));
    }
    return cars.empty() ? std::string() : swofty::json::dump(swofty::json::Value(std::move(cars)));
}

unsigned show(Platform &p, uintptr_t sim, uintptr_t handlers, std::string_view frame_json, std::string *why)
{
    if (frame_json.find("\"knowledge\"") == std::string_view::npos)
        return 0;
    swofty::json::Error err;
    const auto frame = swofty::json::parse(frame_json, &err);
    const auto *cars = err.ok() ? frame["knowledge"].if_array() : nullptr;
    if (!cars || !sim || orders::before_session(p, sim))
        return 0;
    unsigned changed = 0;
    for (const auto &c : *cars) {
        const auto &index = c["car"];
        if (!index.is_int() || index.as_int() < 0 || index.as_int() >= static_cast<int64_t>(car_count(p, sim)))
            continue;
        const auto car = static_cast<unsigned>(index.as_int());
        if (!orders::own_car(p, sim, car))
            continue;
        const auto host = parse(c);
        const uintptr_t block = block_of(p, sim, handlers, car);
        const auto now = block ? values_at(p, block) : std::nullopt;
        if (!host)
            *why = "a value of the host's is out of range";
        else if (!block)
            *why = "this game's weekend is not there";
        else if (!now)
            *why = "this game's own values are not from 0 to 1";
        else if (*now != *host && !write(p, block, *host))
            *why = "this game's values do not take a write";
        else
            changed += *now != *host;
    }
    return changed;
}

} // namespace f1m::knowledge
