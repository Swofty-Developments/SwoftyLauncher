// Host unit test for the moving parts of a car.profile (car_parts.hpp) on a fake car model: the record, the turns of the
// engine and the wheels summed per physics step, the throttle turn and slide, the drive shaft that follows its wheel,
// the idle shake, the node put back when the profile goes, a node something else moves left alone, a second model of
// the same car, and the parts that are refused.
// native/test/run_tests.sh car_live builds and runs it.
#include "core/hooks/car_parts.hpp"
#include "core/hooks/car_profile.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace cl = swofty_core::hooks::car_live;
namespace cp = swofty_core::hooks::car_profile;
namespace pt = swofty_core::hooks::car_parts;

static int fails;
static void expect(bool ok, const std::string &what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}
static bool close(double a, double b) { return std::fabs(a - b) < 1e-4; }

struct Tag {};
using Parts = pt::Ops<Tag>;
using swofty::cars::MovingPart;

static const char *NODES[] = {"Scene Root", "safetycell", "topcanopy_bm", "camera_wing",
                              "wheel_bl",   "wheel_br",   "tether_bl",    "tether_br"};
static constexpr int COUNT = 8;
struct Model {
    pt::Matrix local[COUNT];
    alignas(8) uint8_t pose[0x80];
};
static Model models[2];
static uint16_t table[4] = {COUNT};
alignas(16) static uint8_t car[0x600], engine[0x2600], susp[0x200], wheel[4][0x200], rig[0x1000];
static std::vector<std::string> said;

template <class T> static T &at(void *base, size_t off) { return *reinterpret_cast<T *>(static_cast<uint8_t *>(base) + off); }
static uintptr_t addr(const void *p) { return reinterpret_cast<uintptr_t>(p); }
static pt::Matrix place(float x, float y, float z) { return {{{1, 0, 0, x}, {0, 1, 0, y}, {0, 0, 1, z}}}; }

static void stock(Model &m)
{
    for (int i = 0; i < COUNT; i++)
        m.local[i] = place(0, 0, 0);
    m.local[2] = place(0.1f, 0.5f, -0.6f);
    m.local[3] = place(-0.1f, 0.6f, -0.5f);
    m.local[4] = place(0.7f, 0.3f, -1.2f);
    m.local[5] = place(-0.7f, 0.3f, -1.2f);
    m.local[6] = place(0.1f, 0.3f, -1.2f);
    m.local[7] = place(-0.1f, 0.3f, -1.2f);
    memset(m.pose, 0, sizeof m.pose);
    at<uintptr_t>(m.pose, pt::POSE_LOCAL) = addr(m.local);
    at<uintptr_t>(m.pose, pt::POSE_TABLE) = addr(table);
    m.pose[pt::POSE_FLAGS] = 0x83;
}
static void hub(int i, pt::Matrix m) { at<pt::Matrix>(rig, pt::RIG_WHEELS + size_t(i) * pt::MATRIX) = m; }
static void use(Model &m) { at<uintptr_t>(rig, pt::RIG_MODEL) = addr(&m); }
static void draw() { Parts::draw(addr(rig)); }
static void run(float seconds)
{
    for (int i = 0; i < int(seconds * 100 + 0.5f); i++)
        Parts::step(addr(car), 0.01f);
}
static double turned_x(const pt::Matrix &m) { return std::atan2(m.m[2][1], m.m[1][1]); }

static void world()
{
    stock(models[0]);
    stock(models[1]);
    car[cl::CAR_VEHICLE_ID] = 5;
    at<void *>(car, cl::ENGINE) = engine;
    at<void *>(car, cl::SUSPENSION) = susp;
    for (int i = 0; i < 4; i++)
        at<void *>(susp, pt::SUSP_WHEELS + size_t(i) * 8) = wheel[i];
    at<void *>(rig, pt::RIG_CAR) = car;
    use(models[0]);
    hub(0, models[0].local[4]);
    hub(1, models[0].local[5]);
    pt::Env e;
    e.read = [](uintptr_t a, void *out, size_t n) {
        if (a < 0x10000)
            return false;
        memcpy(out, reinterpret_cast<const void *>(a), n);
        return true;
    };
    e.write = [](uintptr_t a, const void *in, size_t n) {
        memcpy(reinterpret_cast<void *>(a), in, n);
        return true;
    };
    e.clear_bits = [](uintptr_t a, uint8_t bits) { *reinterpret_cast<uint8_t *>(a) &= uint8_t(~bits); };
    e.pose_of = [](uintptr_t model) { return addr(reinterpret_cast<Model *>(model)->pose); };
    e.find_node = [](uintptr_t, const char *name) {
        for (int i = 0; i < COUNT; i++)
            if (!strcmp(NODES[i], name))
                return i;
        return -1;
    };
    e.log = [](const std::string &s) { said.push_back(s); };
    Parts::env() = std::move(e);
}

static bool logged(const char *text)
{
    for (const auto &s : said)
        if (s.find(text) != std::string::npos)
            return true;
    return false;
}

int main()
{
    world();
    swofty::json::Value v;
    swofty::cars::Profile p;
    std::string text = R"({"when":["race"],"moving_parts":[
        {"node":"topcanopy_bm","axis":[1,0,0],"engine_spin":0.5},
        {"node":"camera_wing","axis":[0,0,2],"throttle_angle":0.9},
        {"node":"tether_bl","reach":"bl","wheel_spin":1},
        {"node":"tether_br","reach":"br","wheel_spin":1}]})";
    expect(swofty::from_json(text, p) && p.moving_parts.size() == 4 && p.moving_parts[2].reach == "bl" &&
               p.moving_parts[1].throttle_angle == 0.9f && p.extra.if_object() && p.extra.if_object()->empty(),
           "the record reads four moving parts");

    using Live = cl::Ops<Tag>;
    cp::Entry a{"a/one", "a", p}, b{"b/two", "b", {}};
    b.profile.priority = 1;
    b.profile.moving_parts = {MovingPart{.node = "camera_wing", .axis = {0, 0, 1}, .throttle_angle = 0.4f}};
    auto rep = cp::Applier<Live>::evaluate({b, a}, "race", nullptr, cp::Car{5, true, nullptr});
    expect(rep.parts.size() == 4 && rep.parts.back().throttle_angle == 0.4f,
           "a later profile replaces the part of the same node");
    rep = cp::Applier<Live>::evaluate({a}, "practice", nullptr, cp::Car{5, true, nullptr});
    expect(rep.parts.empty(), "a profile that does not match moves nothing");

    at<float>(engine, pt::ENGINE_RATE) = 100;
    run(1);
    draw();
    expect(Parts::cars[5].engine == 0 && models[0].local[2].m[1][1] == 1, "a car without parts is not followed");

    Parts::set(5, p.moving_parts);
    draw();
    expect(logged("car 5: 4 moving part(s)") && close(turned_x(models[0].local[2]), 0), "four parts bind at their rest pose");
    for (int i = 0; i < 2; i++)
        at<float>(wheel[i], pt::WHEEL_SPIN_RATE) = 1;
    at<float>(engine, pt::ENGINE_RATE) = 2;
    at<float>(engine, pt::ENGINE_THROTTLE) = 0.5f;
    models[0].pose[pt::POSE_FLAGS] = 0x83;
    run(1);
    draw();
    expect(close(turned_x(models[0].local[2]), 1), "the pulley turns at half the engine's speed");
    expect(models[0].local[2].m[0][3] == 0.1f && models[0].local[2].m[1][3] == 0.5f, "a turning part keeps its place");
    expect(close(std::atan2(models[0].local[3].m[1][0], models[0].local[3].m[0][0]), 0.45),
           "the throttle rod turns half way at half throttle");
    expect(close(turned_x(models[0].local[6]), 1) && close(turned_x(models[0].local[7]), 1), "both drive shafts roll forward");
    expect(models[0].pose[pt::POSE_FLAGS] == 0x81, "only the composed bit is cleared");
    models[0].pose[pt::POSE_FLAGS] = 0x83;
    draw();
    expect(models[0].pose[pt::POSE_FLAGS] == 0x83, "nothing is written while nothing turned");
    Parts::step(addr(car), 0);
    Parts::step(addr(car), 5);
    draw();
    expect(models[0].pose[pt::POSE_FLAGS] == 0x83, "a step of no time or of seconds is not followed");

    hub(0, place(0.7f, 0.4f, -1.2f));
    draw();
    const pt::Matrix &s = models[0].local[6];
    double end[3];
    for (int i = 0; i < 3; i++)
        end[i] = s.m[i][3] + s.m[i][0] * std::sqrt(0.37);
    expect(close(end[0], 0.7) && close(end[1], 0.4) && close(end[2], -1.2), "the shaft's far end follows its wheel up");
    double det = 0;
    for (int i = 0; i < 3; i++)
        det += s.m[0][i] * (s.m[1][(i + 1) % 3] * s.m[2][(i + 2) % 3] - s.m[1][(i + 2) % 3] * s.m[2][(i + 1) % 3]);
    expect(close(det, 1), "the shaft keeps its size");
    hub(0, place(30, 2, 8));
    draw();
    expect(close(models[0].local[6].m[1][0], 0), "a wheel that came off is not followed");
    hub(0, models[0].local[4]);

    pt::Matrix off = place(3, 0, 0);
    models[0].local[3] = off;
    run(1);
    draw();
    expect(!memcmp(&models[0].local[3], &off, sizeof off) && logged("camera_wing waits"),
           "a node something else moves is left alone");
    models[0].local[3] = place(-0.1f, 0.6f, -0.5f);
    draw();
    expect(models[0].local[3].m[0][0] != 1, "it moves again from its rest pose");

    use(models[1]);
    draw();
    use(models[0]);
    draw();
    use(models[1]);
    draw();
    expect(!memcmp(models[0].local, models[1].local, sizeof models[0].local), "two models of a car show the same");
    Parts::built(5);
    draw();
    expect(models[1].local[2].m[1][1] == 1 && close(turned_x(models[1].local[6]), 0), "a rebuilt car starts from the rest pose");
    run(1);
    draw();
    expect(close(turned_x(models[1].local[2]), 1), "and turns again without an offset");

    Model clean;
    stock(clean);
    Parts::set(5, {});
    draw();
    use(models[0]);
    draw();
    expect(!memcmp(models[0].local, clean.local, sizeof clean.local) && !memcmp(models[1].local, clean.local, sizeof clean.local),
           "without a profile every node is back at its rest pose");
    expect(!Parts::cars[5].active && !Parts::active, "and the car costs nothing");

    said.clear();
    Parts::set(5, {MovingPart{.node = "nose_cone_x", .engine_spin = 1}, MovingPart{.node = "topcanopy_bm", .engine_spin = 90},
                   MovingPart{.node = "camera_wing", .axis = {0, 0}, .engine_spin = 1},
                   MovingPart{.node = "tether_bl", .reach = "rear"}});
    draw();
    expect(logged("no such node") && logged("engine_spin is out of range") && logged("axis takes three") &&
               logged("reach takes") && Parts::cars[5].rigs[0].bound.empty(),
           "a wrong node, value, axis or wheel is refused and named");

    Parts::set(5, {MovingPart{.node = "topcanopy_bm", .axis = {0, 0, 1}, .throttle_slide = 0.04f, .shake_angle = 0.004f}});
    at<float>(engine, pt::ENGINE_THROTTLE) = 1;
    at<float>(engine, pt::ENGINE_RATE) = 100;
    double most = 0, high = 0;
    for (int i = 0; i < 200; i++) {
        run(0.01f);
        draw();
        most = std::max(most, std::fabs(double(models[0].local[2].m[1][0])));
    }
    expect(close(models[0].local[2].m[2][3], -0.56), "a throttle slide moves along its axis");
    at<float>(engine, pt::ENGINE_RATE) = 900;
    for (int i = 0; i < 200; i++) {
        run(0.01f);
        draw();
        high = std::max(high, std::fabs(double(models[0].local[2].m[1][0])));
    }
    expect(most > 0.0035 && most <= 0.0041 && high > 0.0003 && high <= 0.00041,
           "the engine shakes at idle and settles with the revs");
    printf(fails ? "%d checks failed\n" : "all checks passed\n", fails);
    return fails != 0;
}
