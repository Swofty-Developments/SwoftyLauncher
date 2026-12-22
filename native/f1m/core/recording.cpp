#include "recording.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <swofty/json.hpp>

#include "race.hpp"
#include "ws.hpp"

namespace f1m::recording {

namespace {

using Writes = std::vector<std::pair<uintptr_t, std::vector<uint8_t>>>;

constexpr float MAX_COORDINATE = 1e8f;
constexpr unsigned KEY_STEP = 3;
constexpr unsigned RPM_BITS = 0x3fff, SPEED_SHIFT = 4, SPEED_BITS = 0x1ff;
constexpr unsigned COMPOUNDS = 8;
// Between seconds this far apart the cars are drawn moving; past it they stand at the later one's first pose.
constexpr unsigned MAX_JOINED_GAP = 4;
constexpr unsigned MAX_GAP_POSES = 120;
constexpr int32_t MAX_RECORDS = 0x10000, MAX_CAPACITY = 1 << 22;

template <class T> T load(const uint8_t *at)
{
    T v;
    std::memcpy(&v, at, sizeof v);
    return v;
}
template <class T> void store(uint8_t *at, T v) { std::memcpy(at, &v, sizeof v); }

template <class T> void put(std::string &out, const T &v) { out.append(reinterpret_cast<const char *>(&v), sizeof v); }
void put(std::string &out, const uint8_t *data, size_t n) { out.append(reinterpret_cast<const char *>(data), n); }

struct Reader {
    std::string_view in;
    bool ok = true;
    void bytes(void *out, size_t n)
    {
        if (!ok || in.size() < n) {
            ok = false;
            std::memset(out, 0, n);
            return;
        }
        std::memcpy(out, in.data(), n);
        in.remove_prefix(n);
    }
    template <class T> T get()
    {
        T v;
        bytes(&v, sizeof v);
        return v;
    }
};

// The floats of a row and of a record, which the UI formats and the readers multiply.
constexpr std::array<uintptr_t, 5> ROW_FLOATS = {0x1c, 0x20, 0x2c, 0x30, 0x34};
constexpr std::array<uintptr_t, 6> RECORD_FLOATS = {0x0, 0x4, 0x8, 0x10, 0x14, 0x18};

template <size_t N, size_t M> bool finite(const std::array<uint8_t, N> &data, const std::array<uintptr_t, M> &at)
{
    return std::all_of(at.begin(), at.end(), [&](uintptr_t o) { return std::isfinite(load<float>(data.data() + o)); });
}
template <size_t N, size_t M> void zero_non_finite(std::array<uint8_t, N> &data, const std::array<uintptr_t, M> &at)
{
    for (uintptr_t o : at)
        if (!std::isfinite(load<float>(data.data() + o)))
            store(data.data() + o, 0.0f);
}

unsigned place_of(const Car &c) { return c.records.back()[RECORD_PLACE] & 0x1f; }

void put_pose(std::string &out, const Pose &q)
{
    put(out, q.position);
    for (float v : q.orientation)
        put(out, static_cast<int16_t>(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767)));
    put(out, q.rpm);
    put(out, q.bits);
    put(out, q.record);
}

bool get_pose(Reader &r, Pose *q)
{
    q->position = r.get<std::array<float, 3>>();
    for (float &v : q->orientation)
        v = static_cast<float>(r.get<int16_t>()) / 32767;
    q->rpm = r.get<uint16_t>();
    q->bits = r.get<uint32_t>();
    q->record = r.get<uint8_t>();
    return r.ok && std::all_of(q->position.begin(), q->position.end(),
                               [](float v) { return std::isfinite(v) && std::fabs(v) <= MAX_COORDINATE; });
}

std::optional<Pose> read_pose(const uint8_t *entry, uint16_t *record)
{
    Pose q;
    q.orientation = load<std::array<float, 4>>(entry);
    q.position = load<std::array<float, 3>>(entry + POSE_POSITION);
    q.rpm = load<uint16_t>(entry + POSE_RPM);
    q.bits = load<uint32_t>(entry + POSE_BITS);
    *record = load<uint16_t>(entry + POSE_RECORD);
    for (float v : q.orientation)
        if (!std::isfinite(v))
            return std::nullopt;
    for (float v : q.position)
        if (!std::isfinite(v) || std::fabs(v) > MAX_COORDINATE)
            return std::nullopt;
    return q;
}

void write_pose(uint8_t *entry, const Pose &q, uint16_t record)
{
    store(entry, q.orientation);
    store(entry + POSE_POSITION, q.position);
    store(entry + POSE_RECORD, record);
    store(entry + POSE_RPM, q.rpm);
    store(entry + POSE_BITS, q.bits);
}

// Between two poses as the game's own reader mixes them: position, orientation, rpm and speed; the rest is `a`'s.
Pose between(const Pose &a, const Pose &b, float t)
{
    Pose q = a;
    for (size_t i = 0; i < 3; i++)
        q.position[i] = a.position[i] + (b.position[i] - a.position[i]) * t;
    float dot = 0, length = 0;
    for (size_t i = 0; i < 4; i++)
        dot += a.orientation[i] * b.orientation[i];
    for (size_t i = 0; i < 4; i++) {
        q.orientation[i] = a.orientation[i] * (1 - t) + b.orientation[i] * (dot < 0 ? -t : t);
        length += q.orientation[i] * q.orientation[i];
    }
    if (length = std::sqrt(length); length > 1e-3f)
        for (float &v : q.orientation)
            v /= length;
    else
        q.orientation = a.orientation;
    auto mix = [t](unsigned x, unsigned y) {
        return static_cast<unsigned>(std::lround(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t));
    };
    q.rpm = static_cast<uint16_t>((a.rpm & ~RPM_BITS) | mix(a.rpm & RPM_BITS, b.rpm & RPM_BITS));
    q.bits = (a.bits & ~(SPEED_BITS << SPEED_SHIFT)) |
             (mix(a.bits >> SPEED_SHIFT & SPEED_BITS, b.bits >> SPEED_SHIFT & SPEED_BITS) << SPEED_SHIFT);
    return q;
}

struct Ring {
    uintptr_t frames = 0, safety = 0;
    int32_t count = 0;
};

bool read_ring(Platform &p, uintptr_t sim, Ring *r)
{
    return p.get(sim + POSES, &r->frames) && r->frames && p.get(sim + POSE_COUNT, &r->count) && r->count >= int32_t(FPS) &&
           r->count <= MAX_CAPACITY && p.get(sim + SAFETY_POSES, &r->safety);
}

struct Records {
    uintptr_t data = 0;
    int32_t num = 0, max = 0;
};

bool read_records(Platform &p, uintptr_t sim, unsigned car, Records *r)
{
    return p.get(sim + RECORDS + car * 0x10, r) && r->num >= 0 && r->num <= r->max && r->max <= MAX_CAPACITY &&
           (r->data || !r->max);
}

bool idle(Platform &p, uintptr_t sim)
{
    uintptr_t task = 0;
    int32_t pending = 1, staged = 1;
    return p.get(sim + TASK, &task) && task && p.get(task + TASK_PENDING, &pending) && !pending &&
           p.get(sim + STAGED, &staged) && !staged;
}

bool in_session(float v) { return std::isfinite(v) && v >= 0 && v < float(MAX_SECOND + 1); }

template <class T> std::vector<uint8_t> bytes_of(const T &v)
{
    auto at = reinterpret_cast<const uint8_t *>(&v);
    return {at, at + sizeof v};
}

} // namespace

std::string layout_problem(Platform &p, uintptr_t sim)
{
    unsigned cars = car_count(p, sim);
    if (!cars || cars > SLOTS)
        return "the session's car count";
    Ring ring;
    if (!read_ring(p, sim, &ring))
        return "the pose recording";
    int32_t num = 0, max = 0;
    if (!p.get(sim + ROW_NUM, &num) || !p.get(sim + ROW_MAX, &max) || max != int32_t(MAX_SECOND + 1) || num < 0 || num > max)
        return "the per-second car rows";
    if (!p.get(sim + TIMELINE_NUM, &num) || !p.get(sim + TIMELINE_MAX, &max) || max != int32_t(MAX_SECOND + 1) || num < 0 ||
        num > max)
        return "the session timeline";
    if (!p.get(sim + RECORD_ARRAYS, &num) || num != int32_t(SLOTS))
        return "the car record arrays";
    for (unsigned i = 0; i < cars; i++)
        if (Records r; !read_records(p, sim, i, &r))
            return "the records of car " + std::to_string(i);
    if (!p.get(sim + TYRE_ROW_NUM, &num) || num < 0 || num > int32_t(MAX_TYRE_ROWS))
        return "the tyre rows";
    std::array<float, 3> clock{};
    if (!p.get(sim + NEXT, &clock) || !in_session(clock[0]) || !in_session(clock[1]) || !std::isfinite(clock[2]))
        return "the sim clock";
    return {};
}

unsigned published(Platform &p, uintptr_t sim)
{
    float v = 0;
    return p.get(sim + PUBLISHED, &v) && in_session(v) ? static_cast<unsigned>(v) : 0;
}

std::optional<Second> capture(Platform &p, uintptr_t sim, unsigned second)
{
    unsigned cars = car_count(p, sim);
    Ring ring;
    int32_t rows = 0, timeline = 0, tyre_rows = 0;
    if (!second || second > published(p, sim) || !cars || cars > SLOTS || !read_ring(p, sim, &ring) ||
        !p.get(sim + ROW_NUM, &rows) || rows <= int32_t(second) || !p.get(sim + TIMELINE_NUM, &timeline) ||
        timeline <= int32_t(second) || !p.get(sim + TYRE_ROW_NUM, &tyre_rows))
        return std::nullopt;
    Second s;
    s.number = second;
    s.cars.resize(cars);
    if (!p.get(sim + TIMELINE + second * TIMELINE_STRIDE, &s.timeline))
        return std::nullopt;
    for (unsigned f = 0; f < FPS; f += KEY_STEP)
        s.frames.push_back(static_cast<uint8_t>(f));
    if (s.frames.back() != FPS - 1)
        s.frames.push_back(FPS - 1);
    std::vector<std::map<uint16_t, uint8_t>> seen(cars);
    bool safety = ring.safety != 0;
    for (uint8_t f : s.frames) {
        auto at = static_cast<uintptr_t>(((second - 1) * FPS + f) % static_cast<unsigned>(ring.count));
        std::array<uint8_t, FRAME_STRIDE> frame;
        if (!p.get(ring.frames + at * FRAME_STRIDE, &frame))
            return std::nullopt;
        auto &poses = s.poses.emplace_back();
        for (unsigned i = 0; i < cars; i++) {
            uint16_t index = 0;
            auto q = read_pose(frame.data() + i * POSE_STRIDE, &index);
            if (!q)
                return std::nullopt;
            auto [it, fresh] = seen[i].emplace(index, static_cast<uint8_t>(s.cars[i].records.size()));
            if (fresh) {
                Records r;
                auto &record = s.cars[i].records.emplace_back();
                if (!read_records(p, sim, i, &r) || index >= r.num || !p.get(r.data + index * RECORD_SIZE, &record))
                    return std::nullopt;
                zero_non_finite(record, RECORD_FLOATS);
            }
            q->record = it->second;
            poses.push_back(*q);
        }
        std::array<uint8_t, POSE_STRIDE> entry;
        uint16_t unused = 0;
        std::optional<Pose> q;
        if (safety && p.get(ring.safety + at * POSE_STRIDE, &entry))
            q = read_pose(entry.data(), &unused);
        safety = q.has_value();
        if (safety)
            s.safety.push_back(*q);
    }
    if (!safety)
        s.safety.clear();
    for (unsigned i = 0; i < cars; i++) {
        Car &c = s.cars[i];
        uintptr_t block = car_block(sim, i);
        if (!p.get(sim + ROWS + second * ROW_SECOND + i * ROW_STRIDE, &c.row) || !p.get(block + CAR_LAP, &c.lap) ||
            !p.get(block + CAR_RACE_TIME, &c.race_time) || !p.get(block + CAR_LAP_DISTANCE, &c.lap_distance))
            return std::nullopt;
        zero_non_finite(c.row, ROW_FLOATS);
        if (!std::isfinite(c.race_time))
            c.race_time = 0;
        if (!std::isfinite(c.lap_distance))
            c.lap_distance = 0;
        for (const auto &record : c.records) {
            uint8_t id = record[RECORD_TYRE_ROW];
            if (int32_t(id) >= std::min<int32_t>(tyre_rows, MAX_TYRE_ROWS) ||
                std::any_of(s.tyre_rows.begin(), s.tyre_rows.end(), [&](const auto &t) { return t.first == id; }))
                continue;
            auto &row = s.tyre_rows.emplace_back(id, std::array<uint8_t, TYRE_ROW_SIZE>{});
            if (!p.get(sim + TYRE_ROWS + id * TYRE_ROW_SIZE, &row.second))
                return std::nullopt;
        }
    }
    return s;
}

std::string encode(const Second &s)
{
    std::string out;
    put(out, static_cast<uint8_t>(WIRE_VERSION));
    put(out, static_cast<uint8_t>(s.cars.size()));
    put(out, static_cast<uint16_t>(s.number));
    put(out, static_cast<uint8_t>(s.frames.size()));
    put(out, static_cast<uint8_t>(s.safety.empty() ? 0 : 1));
    put(out, static_cast<uint8_t>(s.tyre_rows.size()));
    put(out, s.frames.data(), s.frames.size());
    put(out, s.timeline);
    for (const Car &c : s.cars) {
        put(out, c.lap);
        put(out, c.race_time);
        put(out, c.lap_distance);
        put(out, c.row);
        put(out, static_cast<uint8_t>(c.records.size()));
        for (const auto &r : c.records)
            put(out, r);
    }
    for (const auto &frame : s.poses)
        for (const Pose &q : frame)
            put_pose(out, q);
    for (const Pose &q : s.safety)
        put_pose(out, q);
    for (const auto &[id, row] : s.tyre_rows) {
        put(out, id);
        put(out, row);
    }
    return out;
}

std::optional<Second> decode(std::string_view bytes, unsigned cars, std::string *why)
{
    auto bad = [why](const std::string &what) {
        *why = "a second of the host's recording is refused: " + what;
        return std::nullopt;
    };
    Reader r{bytes};
    if (r.get<uint8_t>() != WIRE_VERSION)
        return bad("not version " + std::to_string(WIRE_VERSION));
    if (r.get<uint8_t>() != cars || !cars || cars > SLOTS)
        return bad("its car count is not this session's");
    Second s;
    s.number = r.get<uint16_t>();
    if (!s.number || s.number > MAX_SECOND)
        return bad("its number is out of range");
    s.frames.resize(r.get<uint8_t>());
    uint8_t flags = r.get<uint8_t>(), tyre_rows = r.get<uint8_t>();
    if (s.frames.size() < 2 || s.frames.size() > FPS || flags > 1 || tyre_rows > MAX_TYRE_ROWS)
        return bad("its header is out of range");
    r.bytes(s.frames.data(), s.frames.size());
    if (!r.ok || s.frames.front() != 0 || s.frames.back() != FPS - 1 ||
        std::adjacent_find(s.frames.begin(), s.frames.end(), std::greater_equal<>()) != s.frames.end())
        return bad("its frames are not in order");
    s.timeline = r.get<std::array<uint8_t, TIMELINE_STRIDE>>();
    for (unsigned i = 0; i < cars; i++) {
        Car &c = s.cars.emplace_back();
        c.lap = r.get<int32_t>();
        c.race_time = r.get<float>();
        c.lap_distance = r.get<float>();
        c.row = r.get<std::array<uint8_t, ROW_STRIDE>>();
        c.records.resize(r.get<uint8_t>());
        if (!r.ok || c.lap < -100 || c.lap > 1000 || !std::isfinite(c.race_time) || !std::isfinite(c.lap_distance) ||
            !finite(c.row, ROW_FLOATS) || c.records.empty() || c.records.size() > s.frames.size())
            return bad("car " + std::to_string(i) + " is out of range");
        for (auto &record : c.records) {
            record = r.get<std::array<uint8_t, RECORD_SIZE>>();
            if (!r.ok || !finite(record, RECORD_FLOATS) || (record[RECORD_PLACE] & 0x1fu) > cars ||
                record[RECORD_TYRE_ROW] >= MAX_TYRE_ROWS)
                return bad("a record of car " + std::to_string(i) + " is out of range");
            // The pit crew indexes its wheel table by the compound of a tyre change, and ends the game on "none".
            if (record[RECORD_COMPOUND] >= COMPOUNDS)
                record[RECORD_TYRE] &= 0xfe;
        }
    }
    for (size_t f = 0; f < s.frames.size(); f++) {
        auto &poses = s.poses.emplace_back(cars);
        for (unsigned i = 0; i < cars; i++)
            if (!get_pose(r, &poses[i]) || poses[i].record >= s.cars[i].records.size())
                return bad("a pose of car " + std::to_string(i) + " is out of range");
    }
    for (size_t f = 0; flags && f < s.frames.size(); f++)
        if (!get_pose(r, &s.safety.emplace_back()))
            return bad("a pose of the safety car is out of range");
    for (unsigned i = 0; i < tyre_rows; i++) {
        auto id = r.get<uint8_t>();
        auto row = r.get<std::array<uint8_t, TYRE_ROW_SIZE>>();
        if (!r.ok || id >= MAX_TYRE_ROWS)
            return bad("a tyre row is out of range");
        s.tyre_rows.emplace_back(id, row);
    }
    if (!r.in.empty())
        return bad("it does not end where it should");
    return s;
}

std::string frame_recording(Platform &p, uintptr_t sim, unsigned last, std::optional<int64_t> stage)
{
    unsigned newest = published(p, sim);
    if (!newest || newest == last || !layout_problem(p, sim).empty())
        return {};
    if (last > newest || newest - last > FRAME_SECONDS)
        last = newest - std::min(newest, last > newest ? 1 : FRAME_SECONDS);
    swofty::json::Array seconds;
    for (unsigned n = last + 1; n <= newest; n++) {
        auto s = capture(p, sim, n);
        if (!s)
            continue;
        std::string data = encode(*s);
        swofty::json::Object o;
        o["second"] = static_cast<int64_t>(n);
        o["data"] = ws::base64(reinterpret_cast<const uint8_t *>(data.data()), data.size());
        seconds.emplace_back(std::move(o));
    }
    if (seconds.empty())
        return {};
    float clock = 0;
    p.get(sim + CLOCK, &clock);
    swofty::json::Object o;
    o["v"] = static_cast<int64_t>(WIRE_VERSION);
    o["stage"] = stage ? swofty::json::Value(*stage) : swofty::json::Value();
    o["clock"] = static_cast<double>(clock);
    o["seconds"] = std::move(seconds);
    return swofty::json::dump(swofty::json::Value(std::move(o)));
}

namespace {

bool number(const swofty::json::Value *v, float *out)
{
    if (!v || !v->is_number())
        return false;
    *out = static_cast<float>(v->as_double());
    return std::isfinite(*out);
}

std::optional<std::vector<Times>> frame_times(const swofty::json::Value &frame, unsigned cars)
{
    const auto *list = frame.find("cars");
    if (!list || !list->if_array() || list->if_array()->size() != cars)
        return std::nullopt;
    std::vector<Times> out(cars);
    std::vector<bool> seen(cars);
    for (const auto &c : *list->if_array()) {
        const auto *index = c.find("index");
        if (!index || !index->is_int() || index->as_int() < 0 || index->as_int() >= int64_t(cars) ||
            seen[static_cast<size_t>(index->as_int())])
            return std::nullopt;
        auto i = static_cast<size_t>(index->as_int());
        seen[i] = true;
        const auto *times = c.find("times"), *dq = c.find("disqualified");
        const auto *sectors = times ? times->find("sectors") : nullptr;
        Times &t = out[i];
        if (!times || !number(times->find("best_lap"), &t.best) || !number(times->find("last_lap"), &t.last) ||
            !number(times->find("current_lap"), &t.current) || !sectors || !sectors->if_array() ||
            sectors->if_array()->size() != 3 || !dq || !dq->is_bool())
            return std::nullopt;
        t.disqualified = dq->as_bool();
        for (size_t s = 0; s < 3; s++) {
            const auto &sector = (*sectors->if_array())[s];
            const auto *state = sector.find("state");
            if (!number(sector.find("time"), &t.sector[s]) || !state || !state->is_int() || state->as_int() < 0 ||
                state->as_int() > 255)
                return std::nullopt;
            t.sector_state[s] = static_cast<uint8_t>(state->as_int());
        }
    }
    return out;
}

// EWeekendStage: the race and the sprint.
bool race_stage(int64_t stage) { return stage == 9 || stage == 12; }

} // namespace

std::optional<Puppet::Taken> Puppet::take(Platform &p, uintptr_t sim, std::string_view frame_json, std::string *why)
{
    auto refuse = [why](std::string s) {
        *why = std::move(s);
        return std::nullopt;
    };
    swofty::json::Error err;
    const auto frame = swofty::json::parse(frame_json, &err);
    if (!err.ok() || !frame.is_object())
        return refuse("the frame is not a race.read frame");
    unsigned cars = car_count(p, sim);
    if (!cars)
        return refuse("no race session on this game");
    if (!frame["car_count"].is_int() || frame["car_count"].as_int() != int64_t(cars))
        return refuse("the frame's car count is not this session's (" + std::to_string(cars) + ")");
    const auto *rec = frame.find("recording");
    if (!rec || !rec->is_object())
        return refuse("the frame has no recording (the host's core is older, or its recording does not read)");
    const auto *list = rec->find("seconds"), *stage = rec->find("stage");
    if (!(*rec)["v"].is_int() || (*rec)["v"].as_int() != WIRE_VERSION)
        return refuse("the frame's recording is of another version");
    float clock = 0;
    if (!list || !list->if_array() || list->if_array()->empty() || list->if_array()->size() > FRAME_SECONDS || !stage ||
        !(stage->is_null() || stage->is_int()) || !number(rec->find("clock"), &clock))
        return refuse("the frame's recording is not laid out as expected");
    auto times = frame_times(frame, cars);
    if (!times)
        return refuse("the frame's lap times are missing or out of range");
    std::vector<Second> seconds;
    for (const auto &e : *list->if_array()) {
        std::string bytes;
        if (!e["data"].is_string() || !ws::unbase64(e["data"].as_string(), &bytes))
            return refuse("a second of the host's recording is not base64");
        auto s = decode(bytes, cars, why);
        if (!s)
            return std::nullopt;
        if (!seconds.empty() && s->number <= seconds.back().number)
            return refuse("the frame's seconds are not in order");
        seconds.push_back(std::move(*s));
    }
    std::optional<int64_t> now = stage->is_int() ? std::optional(stage->as_int()) : std::nullopt;
    unsigned newest = std::max(written_, buffer_.empty() ? 0 : buffer_.rbegin()->first);
    // Another stage, or seconds that start over: the host is in a new session.
    if (now != host_stage_ || seconds.back().number + MAX_BEHIND < newest) {
        buffer_.clear();
        written_ = 0;
        under_way_ = false;
        host_stage_ = now;
    }
    Taken t;
    for (auto &s : seconds) {
        for (const Car &c : s.cars)
            under_way_ = under_way_ || (c.lap >= 0 && c.lap_distance > START_METRES);
        unsigned n = s.number;
        if (n <= written_ || buffer_.count(n))
            continue;
        buffer_[n] = {std::move(s), *times, clock};
        t.seconds++;
    }
    while (buffer_.size() > MAX_BUFFERED)
        buffer_.erase(buffer_.begin());
    t.cars = cars;
    t.buffered = static_cast<unsigned>(buffer_.size());
    t.second = written_;
    t.attached = attached();
    return t;
}

bool Puppet::ready(std::optional<int64_t> stage)
{
    if (buffer_.empty() || (host_stage_ && stage && *host_stage_ != *stage))
        return false;
    auto known = host_stage_ ? host_stage_ : stage;
    return under_way_ || (known && !race_stage(*known));
}

bool Puppet::step(Platform &p, uintptr_t sim, std::optional<int64_t> stage)
{
    if (attached_ && attached_ != sim)
        forget();
    if (!on_)
        return !attached_ || restore(p, sim);
    if (!attached_) {
        // The session's own first step comes before its first tick, while its cars are still being set up.
        if (sim != ticked_ || !ready(stage) || !idle(p, sim) || !layout_problem(p, sim).empty())
            return true;
        snapshot(p, sim, car_count(p, sim));
        if (kept_.empty())
            return true;
        attached_ = sim;
        showing_ = false;
    }
    if (!idle(p, sim) || (host_stage_ && stage && *host_stage_ != *stage))
        return false;
    if (buffer_.size() > MAX_BEHIND)
        buffer_.erase(buffer_.begin(), std::prev(buffer_.end(), 2));
    while (!buffer_.empty()) {
        auto b = std::move(buffer_.begin()->second);
        buffer_.erase(buffer_.begin());
        if (std::string why = write(p, sim, b); why.empty())
            showing_ = true;
        else
            problem_ = "second " + std::to_string(b.second.number) + " of the host's race was not written: " + why;
    }
    // Nothing of the host's went in, so the guest's own race goes on instead of standing still.
    return !showing_ && restore(p, sim);
}

std::string Puppet::problem() { return std::exchange(problem_, {}); }

void Puppet::ticked(Platform &p, uintptr_t sim)
{
    if (attached_ && attached_ != sim)
        forget();
    ticked_ = sim;
    if (on_)
        return;
    if (attached_)
        restore(p, sim);
    buffer_.clear();
    under_way_ = false;
}

void Puppet::snapshot(Platform &p, uintptr_t sim, unsigned cars)
{
    kept_.clear();
    bool ok = true;
    auto keep = [&](uintptr_t at, size_t n) {
        std::vector<uint8_t> v(n);
        ok = ok && p.read(at, v.data(), n);
        kept_.emplace_back(at, std::move(v));
    };
    Ring ring;
    ok = read_ring(p, sim, &ring);
    unsigned now = published(p, sim), from = now > 2 ? now - 2 : 0;
    for (unsigned f = from * FPS; ok && f < now * FPS; f++) {
        auto at = static_cast<uintptr_t>(f % static_cast<unsigned>(ring.count));
        keep(ring.frames + at * FRAME_STRIDE, FRAME_STRIDE);
        if (ring.safety)
            keep(ring.safety + at * POSE_STRIDE, POSE_STRIDE);
    }
    keep(sim + ROWS + from * ROW_SECOND, (now - from + 1) * ROW_SECOND);
    keep(sim + TIMELINE + from * TIMELINE_STRIDE, (now - from + 1) * TIMELINE_STRIDE);
    keep(sim + TYRE_ROWS, MAX_TYRE_ROWS * TYRE_ROW_SIZE);
    keep(sim + TYRE_ROW_NUM, 4);
    keep(sim + ORDER, cars);
    keep(sim + ORDER_CARS, cars * sizeof(uintptr_t));
    for (unsigned i = 0; i < cars; i++)
        keep(car_block(sim, i) + CAR_PLACE, CAR_RACE_TIME + 4 - CAR_PLACE);
    keep(sim + ROW_NUM, 4);
    keep(sim + TIMELINE_NUM, 4);
    keep(sim + CLOCK, 8);
    keep(sim + PUBLISHED, 4);
    keep(sim + NEXT, 4);
    if (!ok)
        kept_.clear();
}

bool Puppet::restore(Platform &p, uintptr_t sim)
{
    if (!idle(p, sim))
        return false;
    for (const auto &[at, bytes] : kept_)
        p.write(at, bytes.data(), bytes.size());
    forget();
    return true;
}

void Puppet::forget()
{
    attached_ = 0;
    written_ = 0;
    kept_.clear();
    last_poses_.clear();
    times_.clear();
}

std::string Puppet::write(Platform &p, uintptr_t sim, const Buffered &b)
{
    const Second &s = b.second;
    const auto cars = static_cast<unsigned>(s.cars.size());
    unsigned before = published(p, sim), n = s.number;
    Ring ring;
    if (cars != car_count(p, sim) || !layout_problem(p, sim).empty() || !read_ring(p, sim, &ring))
        return "the sim is not laid out as expected";
    // Everything is read, checked and laid out first; the writes come last, the published second at the very end.
    Writes out;
    const auto count = static_cast<unsigned>(ring.count);

    std::vector<std::vector<uint16_t>> index(cars);
    for (unsigned i = 0; i < cars; i++) {
        Records r;
        std::array<uint8_t, RECORD_SIZE> last{};
        if (!read_records(p, sim, i, &r) || (r.num && !p.get(r.data + (r.num - 1) * RECORD_SIZE, &last)))
            return "a car's records do not read";
        int32_t num = r.num;
        std::vector<uint8_t> fresh;
        for (const auto &record : s.cars[i].records) {
            if (!num || record != last) {
                fresh.insert(fresh.end(), record.begin(), record.end());
                last = record;
                num++;
            }
            index[i].push_back(static_cast<uint16_t>(num - 1));
        }
        if (num > MAX_RECORDS)
            return "a car has too many records";
        if (num > r.max) {
            uintptr_t at = sim + RECORDS + i * 0x10, ret = 0;
            if (!grow_ || !p.call(grow_, at, static_cast<uintptr_t>(num + num / 2 + 16), 0, &ret) ||
                !read_records(p, sim, i, &r) || num > r.max)
                return "a car's records could not grow";
        }
        if (!fresh.empty()) {
            out.emplace_back(r.data + static_cast<uintptr_t>(r.num) * RECORD_SIZE, std::move(fresh));
            out.emplace_back(sim + RECORDS + i * 0x10 + 8, bytes_of(num));
        }
    }

    bool follows = written_ && before == written_ && last_poses_.size() == cars && n > before;
    unsigned gap = n > before + 1 ? n - before - 1 : 0;
    if (!follows && !gap)
        gap = 1;
    gap = std::min(gap, n);
    std::array<uint8_t, FRAME_STRIDE> frame;
    std::array<uint8_t, 8> footer;
    unsigned model = ((before ? before * FPS : 1) - 1) % count;
    if (!p.get(ring.frames + static_cast<uintptr_t>(model) * FRAME_STRIDE + SLOTS * POSE_STRIDE, &footer))
        return "the last pose frame does not read";
    if (load<int32_t>(footer.data()) < int32_t(cars) || load<int32_t>(footer.data()) > int32_t(SLOTS) ||
        load<int32_t>(footer.data() + 4) != int32_t(SLOTS))
        return "the last pose frame is not laid out as expected";
    auto lay = [&](unsigned at, const std::vector<Pose> &poses, const Pose *safety) {
        uintptr_t slot = at % count;
        if (!p.get(ring.frames + slot * FRAME_STRIDE, &frame))
            return false;
        for (unsigned i = 0; i < cars; i++)
            write_pose(frame.data() + i * POSE_STRIDE, poses[i], index[i][poses[i].record]);
        std::copy(footer.begin(), footer.end(), frame.begin() + SLOTS * POSE_STRIDE);
        out.emplace_back(ring.frames + slot * FRAME_STRIDE, std::vector<uint8_t>(frame.begin(), frame.end()));
        if (safety && ring.safety) {
            std::array<uint8_t, POSE_STRIDE> entry;
            if (!p.get(ring.safety + slot * POSE_STRIDE, &entry))
                return false;
            write_pose(entry.data(), *safety, load<uint16_t>(entry.data() + POSE_RECORD));
            out.emplace_back(ring.safety + slot * POSE_STRIDE, std::vector<uint8_t>(entry.begin(), entry.end()));
        }
        return true;
    };
    const Pose *first_safety = s.safety.empty() ? nullptr : s.safety.data();
    unsigned drawn = std::min({gap, n - 1, MAX_GAP_POSES, count / FPS - 1});
    for (unsigned k = 0; k < drawn * FPS; k++) {
        std::vector<Pose> poses = s.poses.front();
        if (follows && gap <= MAX_JOINED_GAP)
            for (unsigned i = 0; i < cars; i++) {
                Pose from = last_poses_[i];
                from.record = 0;
                poses[i] = between(from, s.poses.front()[i], float(k + 1) / float(drawn * FPS + 1));
            }
        if (!lay((n - 1 - drawn) * FPS + k, poses, first_safety))
            return "a pose frame does not read";
    }
    for (unsigned f = 0, key = 0; f < FPS; f++) {
        while (key + 2 < s.frames.size() && f >= s.frames[key + 1])
            key++;
        float t = float(f - s.frames[key]) / float(s.frames[key + 1] - s.frames[key]);
        const auto &a = s.poses[key], &c = s.poses[key + 1];
        std::vector<Pose> poses(cars);
        for (unsigned i = 0; i < cars; i++)
            poses[i] = t >= 1 ? c[i] : between(a[i], c[i], t);
        std::optional<Pose> safety;
        if (first_safety)
            safety = between(s.safety[key], s.safety[key + 1], t);
        if (!lay((n - 1) * FPS + f, poses, safety ? &*safety : nullptr))
            return "a pose frame does not read";
    }

    for (unsigned second = n - gap; second <= n; second++) {
        std::vector<uint8_t> row(ROW_SECOND);
        if (!p.read(sim + ROWS + second * ROW_SECOND, row.data(), row.size()))
            return "a row of cars does not read";
        for (unsigned i = 0; i < cars; i++)
            std::copy(s.cars[i].row.begin(), s.cars[i].row.end(), row.begin() + i * ROW_STRIDE);
        store(row.data() + SLOTS * ROW_STRIDE, int32_t(SLOTS));
        store(row.data() + SLOTS * ROW_STRIDE + 4, int32_t(SLOTS));
        out.emplace_back(sim + ROWS + second * ROW_SECOND, std::move(row));
        out.emplace_back(sim + TIMELINE + second * TIMELINE_STRIDE, bytes_of(s.timeline));
    }

    int32_t tyre_rows = 0;
    if (!p.get(sim + TYRE_ROW_NUM, &tyre_rows))
        return "the tyre rows do not read";
    for (const auto &[id, row] : s.tyre_rows) {
        out.emplace_back(sim + TYRE_ROWS + id * TYRE_ROW_SIZE, bytes_of(row));
        tyre_rows = std::max(tyre_rows, int32_t(id) + 1);
    }
    out.emplace_back(sim + TYRE_ROW_NUM, bytes_of(tyre_rows));

    // The race order, when the host's places are one for each car and this game's list is one it can be put into.
    std::vector<uint8_t> order(cars, 0xff);
    std::vector<uint8_t> cars_at;
    int32_t ordered = 0;
    bool whole = p.get(sim + ORDER_NUM, &ordered) && ordered == int32_t(cars);
    for (unsigned i = 0; i < cars; i++) {
        unsigned place = place_of(s.cars[i]);
        whole = whole && place >= 1 && order[place - 1] == 0xff;
        if (whole)
            order[place - 1] = static_cast<uint8_t>(i);
        uintptr_t block = car_block(sim, i);
        if (place >= 1)
            out.emplace_back(block + CAR_PLACE, bytes_of(int32_t(place)));
        out.emplace_back(block + CAR_LAP, bytes_of(s.cars[i].lap));
        out.emplace_back(block + CAR_RACE_TIME, bytes_of(s.cars[i].race_time));
    }
    if (whole) {
        for (uint8_t car : order)
            for (uint8_t byte : bytes_of(car_block(sim, car)))
                cars_at.push_back(byte);
        out.emplace_back(sim + ORDER, order);
        out.emplace_back(sim + ORDER_CARS, std::move(cars_at));
    }

    out.emplace_back(sim + ROW_NUM, bytes_of(int32_t(n + 1)));
    out.emplace_back(sim + TIMELINE_NUM, bytes_of(int32_t(n + 1)));
    float clock = 0;
    if (!p.get(sim + CLOCK, &clock))
        return "the playback clock does not read";
    if (!(clock > float(n) - 1 - float(MAX_BEHIND) && clock < float(n)) || !written_) {
        std::array<float, 2> now = {float(n) - 1, float(n) - 1};
        out.emplace_back(sim + CLOCK, bytes_of(now));
    }

    // Every target must read before the first is written, so an array that is not all there leaves the sim as it was.
    std::vector<uint8_t> probe;
    for (const auto &[at, bytes] : out) {
        probe.resize(bytes.size());
        if (!p.read(at, probe.data(), probe.size()))
            return "a target does not read";
    }
    for (const auto &[at, bytes] : out)
        if (!p.write(at, bytes.data(), bytes.size()))
            return "a target did not take the write";
    p.put(sim + PUBLISHED, float(n));
    p.put(sim + NEXT, float(n));
    written_ = n;
    last_poses_ = s.poses.back();
    times_ = b.times;
    times_clock_ = b.clock;
    return {};
}

void Puppet::car_updated(Platform &p, uintptr_t actor)
{
    using namespace cardata;
    uint8_t car = 0;
    uintptr_t own = 0;
    if (!attached_ || !on_ || times_.empty() || !p.get(actor + ACTOR_SIM_ID, &car) || car >= times_.size() ||
        !p.get(attached_ + CAR_ACTORS + car * 8, &own) || own != actor)
        return;
    const Times &t = times_[car];
    float clock = 0;
    p.get(attached_ + CLOCK, &clock);
    uintptr_t data = actor + CAR_DATA;
    p.put(data + BEST_LAP, t.best);
    p.put(data + LAST_LAP, t.last);
    p.put(data + CURRENT_LAP, t.current > 0 && clock > times_clock_ ? t.current + clock - times_clock_ : t.current);
    for (size_t i = 0; i < 3; i++) {
        p.put(data + SECTOR_TIMES + i * SECTOR_STRIDE, t.sector[i]);
        p.put(data + SECTOR_TIMES + i * SECTOR_STRIDE + SECTOR_STATE, t.sector_state[i]);
    }
    p.put(data + DISQUALIFIED, static_cast<uint8_t>(t.disqualified ? 1 : 0));
}

} // namespace f1m::recording
