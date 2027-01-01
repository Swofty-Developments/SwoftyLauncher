#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <swofty/systems/cars.hpp>

#include "core/hooks/car_live.hpp"

// Parts of a car model that move with the car (car.profile moving_parts, experimental): drive shafts, pulleys,
// throttle rods, an engine that shakes at idle. A part is a node of the car model. The physics step of a car
// (step) adds up what its engine and wheels turned. Once per drawn frame (draw) the core turns the node's local
// matrix from its rest pose, and the game composes the model from it as it does for every node.
//
// The model's pose (Ne_AnimPose_ComposeParentMatrices, Game_Actor_SetNodeMatrixByName): local 3x4 matrices at +0x00,
// the node table (u16 count, u16 parents at +0x10) at +0x38 and the flags at +0x40, where bit 1 says composed.
// Ops<Tag> keeps the state per tag, so the host test runs the same code on fake cars.

namespace swofty_core::hooks::car_parts {

using swofty::cars::MovingPart;

constexpr uint32_t MAX_CARS = car_live::MAX_CARS;
constexpr size_t MAX_PARTS = 16, MAX_RIGS = 4;
constexpr uintptr_t RIG_MODEL = 0x38, RIG_CAR = 0x58, RIG_WHEELS = 0xb50, MATRIX = 0x30;
constexpr uintptr_t POSE_LOCAL = 0x00, POSE_TABLE = 0x38, POSE_FLAGS = 0x40, TABLE_PARENTS = 0x10;
constexpr uint8_t POSE_COMPOSED = 2;
constexpr uintptr_t ENGINE_RATE = 0x2538, ENGINE_THROTTLE = 0x2574, SUSP_WHEELS = 0x70, WHEEL_SPIN_RATE = 0x188;
constexpr float MAX_STEP = 0.1f;       // the physics runs at a fixed small step; a longer one is not followed
constexpr float MAX_WHEEL_TRAVEL = 0.4f; // metres; a wheel farther from its place is off the car
constexpr const char *WHEELS[] = {"bl", "br", "fl", "fr"};

using Vec = std::array<double, 3>;
struct Matrix {
    float m[3][4];
};
static_assert(sizeof(Matrix) == MATRIX);
struct Rot {
    double r[3][3];
};

inline double dot(const Vec &a, const Vec &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
inline Vec cross(const Vec &a, const Vec &b)
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
inline bool unit(Vec &v)
{
    double n = std::sqrt(dot(v, v));
    if (!(n > 1e-6) || !std::isfinite(n))
        return false;
    for (double &x : v)
        x /= n;
    return true;
}

// The right-handed turn about a unit axis.
inline Rot turn(const Vec &a, double c, double s)
{
    double t = 1 - c;
    return {{{t * a[0] * a[0] + c, t * a[0] * a[1] - s * a[2], t * a[0] * a[2] + s * a[1]},
             {t * a[0] * a[1] + s * a[2], t * a[1] * a[1] + c, t * a[1] * a[2] - s * a[0]},
             {t * a[0] * a[2] - s * a[1], t * a[1] * a[2] + s * a[0], t * a[2] * a[2] + c}}};
}
inline Rot turn(const Vec &a, double angle) { return turn(a, std::cos(angle), std::sin(angle)); }

// The shortest turn that takes the unit vector a to b. Opposite vectors have none and stay.
inline Rot arc(const Vec &a, const Vec &b)
{
    Vec v = cross(a, b);
    double s = std::sqrt(dot(v, v)), c = dot(a, b);
    if (s < 1e-9)
        return turn({1, 0, 0}, 1, 0);
    return turn({v[0] / s, v[1] / s, v[2] / s}, c, s);
}

inline Rot mul(const Rot &a, const Rot &b)
{
    Rot o{};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++)
            for (int k = 0; k < 3; k++)
                o.r[i][j] += a.r[i][k] * b.r[k][j];
    return o;
}

inline int wheel_index(const std::string &name)
{
    for (int i = 0; i < 4; i++)
        if (name == WHEELS[i])
            return i;
    return -1;
}

// Why a part is refused. Empty: it is not.
inline std::string refused(const MovingPart &p)
{
    if (p.node.empty())
        return "a moving part needs a node";
    if (!p.reach.empty() && wheel_index(p.reach) < 0)
        return "reach takes bl, br, fl or fr";
    if (!p.wheel.empty() && wheel_index(p.wheel) < 0)
        return "wheel takes bl, br, fl or fr";
    if (!p.axis.empty()) {
        Vec a{};
        if (p.axis.size() != 3)
            return "axis takes three numbers";
        for (size_t i = 0; i < 3; i++)
            a[i] = p.axis[i];
        if (!unit(a))
            return "axis has no direction";
    }
    struct Limit {
        const char *name;
        float value, max;
    };
    for (const Limit &l : {Limit{"engine_spin", p.engine_spin, 4}, Limit{"wheel_spin", p.wheel_spin, 20},
                           Limit{"throttle_angle", p.throttle_angle, 3.1416f}, Limit{"throttle_slide", p.throttle_slide, 0.5f},
                           Limit{"shake_angle", p.shake_angle, 0.1f}})
        if (!std::isfinite(l.value) || std::fabs(l.value) > l.max)
            return std::string(l.name) + " is out of range";
    return {};
}

// What a car's engine and wheels have turned, in radians since it was built.
struct Motion {
    double engine = 0, wheel[4] = {};
    float rate = 0, throttle = 0;
};

// The shake is full at idle and fades to a tenth at higher revs. It follows the crank at half speed, the pace of a
// four-stroke engine's firing cycle.
constexpr float SHAKE_FULL_RAD_S = 160, SHAKE_FADED_RAD_S = 520, SHAKE_LEAST = 0.1f;
inline double shake(const Motion &m, float angle)
{
    if (angle == 0 || !(m.rate > 1))
        return 0;
    double f = std::clamp((SHAKE_FADED_RAD_S - m.rate) / (SHAKE_FADED_RAD_S - SHAKE_FULL_RAD_S), SHAKE_LEAST, 1.0f);
    return angle * f * std::sin(m.engine * 0.5);
}

// A part's node matrix. axis: a unit vector in the car's axes. wheel_now: where the wheel it reaches for is, or null.
inline Matrix pose(const MovingPart &p, const Matrix &rest, Vec axis, const Vec *wheel_rest, const Vec *wheel_now,
                   const Motion &m)
{
    const Vec pivot = {rest.m[0][3], rest.m[1][3], rest.m[2][3]};
    double side = axis[0] < 0 ? -1 : 1;
    int w = wheel_index(p.wheel.empty() ? p.reach : p.wheel);
    double wheel = w >= 0 ? m.wheel[w] : (m.wheel[0] + m.wheel[1]) / 2;
    double angle = m.engine * p.engine_spin + wheel * p.wheel_spin * side + double(m.throttle) * p.throttle_angle +
                   shake(m, p.shake_angle);
    Rot r = turn(axis, std::fmod(angle, 6.283185307179586));
    if (wheel_rest && wheel_now) {
        Vec from{}, to{};
        for (int i = 0; i < 3; i++) {
            from[i] = (*wheel_rest)[i] - pivot[i];
            to[i] = (*wheel_now)[i] - pivot[i];
        }
        if (unit(from) && unit(to))
            r = mul(arc(from, to), r);
    }
    Matrix out = rest;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++)
            out.m[i][j] = float(r.r[i][0] * rest.m[0][j] + r.r[i][1] * rest.m[1][j] + r.r[i][2] * rest.m[2][j]);
        out.m[i][3] = float(pivot[i] + axis[i] * double(m.throttle) * p.throttle_slide);
    }
    return out;
}

struct Env {
    std::function<bool(uintptr_t, void *, size_t)> read;
    std::function<bool(uintptr_t, const void *, size_t)> write;
    std::function<void(uintptr_t flags, uint8_t bits)> clear_bits; // atomic, the game's jobs use the byte too
    std::function<uintptr_t(uintptr_t model)> pose_of;
    std::function<int32_t(uintptr_t table, const char *node)> find_node;
    std::function<void(const std::string &)> log;
};

template <class Tag> struct Ops {
    struct Bound {
        MovingPart part;
        int32_t node = -1;
        uintptr_t at = 0;
        Matrix rest{}, last{};
        Vec axis{1, 0, 0}, wheel_rest{};
        int reach = -1;
        bool told = false;
    };
    // A model the car is drawn with. A car can have more than one; each keeps the rest poses read before it moved.
    struct Rig {
        uintptr_t model = 0, local = 0;
        bool dirty = true;
        std::vector<Bound> bound;
    };
    struct Car {
        std::mutex lock;
        std::vector<MovingPart> parts;
        std::vector<Rig> rigs;
        std::atomic<bool> active{false};
        std::atomic<double> engine{0}, wheel[4]{};
        std::atomic<float> rate{0}, throttle{0};
    };

    // Function-local: a global Env would run a dynamic initializer (tools/init_check.py).
    static Env &env()
    {
        static Env e;
        return e;
    }
    static inline Car cars[MAX_CARS];
    static inline std::atomic<bool> active{false};

    template <class T> static bool rd(uintptr_t a, T &v) { return a && env().read && env().read(a, &v, sizeof v); }
    static void say(const std::string &s)
    {
        if (env().log)
            env().log(s);
    }
    static bool same(const Matrix &a, const Matrix &b) { return std::memcmp(&a, &b, sizeof a) == 0; }
    static bool sane(const Matrix &m)
    {
        for (const auto &row : m.m)
            for (float v : row)
                if (!std::isfinite(v))
                    return false;
        Vec x = {m.m[0][0], m.m[1][0], m.m[2][0]};
        return dot(x, x) > 1e-6; // a hidden node has a zero matrix
    }

    static void refresh_active()
    {
        bool any = false;
        for (auto &c : cars)
            any = any || c.active.load(std::memory_order_relaxed);
        active = any;
    }

    // The parts of a car, from its profiles. An empty list puts the nodes back at the next drawn frame.
    static void set(uint32_t index, std::vector<MovingPart> parts)
    {
        if (index >= MAX_CARS)
            return;
        if (parts.size() > MAX_PARTS)
            parts.resize(MAX_PARTS);
        Car &c = cars[index];
        std::lock_guard g(c.lock);
        if (swofty::to_json(parts) == swofty::to_json(c.parts))
            return;
        c.parts = std::move(parts);
        for (auto &r : c.rigs)
            r.dirty = true;
        c.active = !c.parts.empty() || !c.rigs.empty();
        refresh_active();
    }

    // A car was built: its engine and wheels start again, and its nodes are read again.
    static void built(uint32_t index)
    {
        if (index >= MAX_CARS)
            return;
        Car &c = cars[index];
        std::lock_guard g(c.lock);
        for (auto &r : c.rigs)
            r.dirty = true;
        c.engine = 0;
        c.rate = 0;
        c.throttle = 0;
        for (auto &w : c.wheel)
            w = 0;
    }

    // One physics step of a car (site_Car_FuelFlowStore: CarLive and dt). Nothing turns while the game is paused.
    static void step(uintptr_t car, float dt)
    {
        uint8_t id = 0;
        if (!active.load(std::memory_order_relaxed) || !(dt > 0 && dt <= MAX_STEP) || !rd(car + car_live::CAR_VEHICLE_ID, id) ||
            id >= MAX_CARS || !cars[id].active.load(std::memory_order_relaxed))
            return;
        Car &c = cars[id];
        auto add = [&](std::atomic<double> &sum, float rate) {
            if (std::isfinite(rate))
                sum.store(sum.load(std::memory_order_relaxed) + double(rate) * dt, std::memory_order_relaxed);
        };
        uintptr_t engine = 0, susp = 0;
        float rate = 0, throttle = 0;
        if (rd(car + car_live::ENGINE, engine) && engine && rd(engine + ENGINE_RATE, rate) && std::isfinite(rate)) {
            add(c.engine, rate);
            c.rate.store(rate, std::memory_order_relaxed);
            if (rd(engine + ENGINE_THROTTLE, throttle) && std::isfinite(throttle))
                c.throttle.store(std::clamp(throttle, 0.0f, 1.0f), std::memory_order_relaxed);
        }
        if (rd(car + car_live::SUSPENSION, susp) && susp)
            for (uintptr_t i = 0; i < 4; i++) {
                uintptr_t wheel = 0;
                float spin = 0;
                if (rd(susp + SUSP_WHEELS + i * 8, wheel) && wheel && rd(wheel + WHEEL_SPIN_RATE, spin))
                    add(c.wheel[i], spin);
            }
    }

    static bool put_back(Rig &r)
    {
        bool wrote = false;
        for (auto &b : r.bound) {
            Matrix now{};
            if (b.at && rd(b.at, now) && same(now, b.last))
                wrote = env().write(b.at, &b.rest, sizeof b.rest) || wrote;
        }
        r.bound.clear();
        return wrote;
    }

    static void bind(const Car &c, Rig &r, uint32_t index, uintptr_t table, uint16_t count)
    {
        for (const auto &p : c.parts) {
            Bound b;
            b.part = p;
            std::string why = refused(p);
            if (why.empty()) {
                b.node = env().find_node(table, p.node.c_str());
                if (b.node < 0 || b.node >= count)
                    why = "the car model has no such node";
            }
            uintptr_t at = r.local + uintptr_t(std::max(b.node, 0)) * MATRIX;
            if (why.empty() && (!rd(at, b.rest) || !sane(b.rest)))
                why = "the node is hidden";
            if (why.empty() && !p.axis.empty()) {
                b.axis = {p.axis[0], p.axis[1], p.axis[2]};
                unit(b.axis);
            }
            if (why.empty() && !p.reach.empty()) {
                Matrix wheel{};
                int32_t n = env().find_node(table, ("wheel_" + p.reach).c_str());
                if (n < 0 || n >= count || !rd(r.local + uintptr_t(n) * MATRIX, wheel)) {
                    why = "the car model has no node wheel_" + p.reach;
                } else {
                    b.reach = wheel_index(p.reach);
                    Vec d{};
                    for (int i = 0; i < 3; i++) {
                        b.wheel_rest[i] = wheel.m[i][3];
                        d[i] = double(wheel.m[i][3]) - b.rest.m[i][3];
                    }
                    if (p.axis.empty() && unit(d))
                        b.axis = d;
                }
            }
            if (!why.empty()) {
                say("car " + std::to_string(index) + ": moving part " + p.node + " off: " + why);
                continue;
            }
            b.at = at;
            b.last = b.rest;
            r.bound.push_back(std::move(b));
        }
        if (!r.bound.empty())
            say("car " + std::to_string(index) + ": " + std::to_string(r.bound.size()) + " moving part(s)");
    }

    // Once per car and drawn frame (Car_Chassis_UpdateWheelVisibility: the car's rig). A node the game or another add-on
    // moved, such as a part that came off, is left alone until it is back at its rest pose.
    static void draw(uintptr_t rig)
    {
        uintptr_t car = 0, model = 0, table = 0, local = 0;
        uint8_t id = 0;
        uint16_t count = 0;
        if (!active.load(std::memory_order_relaxed) || !rd(rig + RIG_CAR, car) || !rd(car + car_live::CAR_VEHICLE_ID, id) ||
            id >= MAX_CARS || !cars[id].active.load(std::memory_order_relaxed) || !rd(rig + RIG_MODEL, model) || !model)
            return;
        uintptr_t pose_at = env().pose_of(model);
        if (!rd(pose_at + POSE_LOCAL, local) || !local || !rd(pose_at + POSE_TABLE, table) || !rd(table, count) || !count)
            return;
        Car &c = cars[id];
        std::lock_guard g(c.lock);
        auto it = std::find_if(c.rigs.begin(), c.rigs.end(), [&](const Rig &r) { return r.model == model && r.local == local; });
        if (it == c.rigs.end()) {
            if (c.parts.empty())
                return;
            if (c.rigs.size() == MAX_RIGS)
                c.rigs.erase(c.rigs.begin());
            it = c.rigs.insert(c.rigs.end(), Rig{model, local, true, {}});
        }
        bool wrote = false;
        if (it->dirty) {
            wrote = put_back(*it);
            it->dirty = false;
            if (c.parts.empty()) {
                c.rigs.erase(it);
                c.active = !c.rigs.empty();
                refresh_active();
                if (wrote)
                    env().clear_bits(pose_at + POSE_FLAGS, POSE_COMPOSED);
                return;
            }
            bind(c, *it, id, table, count);
        }
        Motion m;
        m.engine = c.engine.load(std::memory_order_relaxed);
        m.rate = c.rate.load(std::memory_order_relaxed);
        m.throttle = c.throttle.load(std::memory_order_relaxed);
        for (int i = 0; i < 4; i++)
            m.wheel[i] = c.wheel[i].load(std::memory_order_relaxed);
        for (auto &b : it->bound) {
            Matrix now{};
            if (!rd(b.at, now))
                continue;
            if (!same(now, b.last) && !same(now, b.rest)) {
                if (!b.told)
                    say("car " + std::to_string(id) + ": moving part " + b.part.node + " waits: something else moves the node");
                b.told = true;
                continue;
            }
            Vec at{};
            const Vec *wheel = nullptr;
            Matrix hub{};
            if (b.reach >= 0 && rd(rig + RIG_WHEELS + uintptr_t(b.reach) * MATRIX, hub)) {
                double off = 0;
                for (int i = 0; i < 3; i++) {
                    at[i] = hub.m[i][3];
                    off += (at[i] - b.wheel_rest[i]) * (at[i] - b.wheel_rest[i]);
                }
                if (off < double(MAX_WHEEL_TRAVEL) * MAX_WHEEL_TRAVEL)
                    wheel = &at;
            }
            Matrix next = pose(b.part, b.rest, b.axis, b.reach >= 0 ? &b.wheel_rest : nullptr, wheel, m);
            if (!sane(next) || same(next, now) || !env().write(b.at, &next, sizeof next))
                continue;
            b.last = next;
            wrote = true;
        }
        if (wrote)
            env().clear_bits(pose_at + POSE_FLAGS, POSE_COMPOSED);
    }
};

}
