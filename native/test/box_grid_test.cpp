// Host unit test for the grid rules per box (box_grid_logic.hpp): qualifying scoring (best_lap, best_of, aggregate),
// the 107 % rule, the position base, drivers without a time, and the row pattern layout (design only).
// native/test/run_tests.sh box_grid builds and runs it.
#include <cmath>
#include "core/boxes/box_grid_logic.hpp"

#include <cstdio>
#include <string>
#include <vector>

namespace bg = runtime::box_grid;

static int fails;

static void expect(bool ok, const std::string &what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

static bg::Driver drv(uint32_t key, int32_t pos, std::vector<float> times)
{
    bg::Driver d;
    d.key = key;
    d.game_position = pos;
    d.session_best = std::move(times);
    return d;
}

static bg::Rule rule(bg::Scoring s, bool r107 = false)
{
    bg::Rule r;
    r.qualifying = s;
    r.rule_107 = r107;
    return r;
}

static void scoring_tests()
{
    // Two sessions (Friday, Saturday). The game ranked by Saturday: A, B, C, D (1-based positions).
    std::vector<bg::Driver> d = {
        drv(1, 1, {80.0f, 79.0f}), // A: best 79.0, sum 159.0
        drv(2, 2, {78.5f, 79.5f}), // B: best 78.5, sum 158.0
        drv(3, 3, {81.0f, 79.8f}), // C: best 79.8, sum 160.8
        drv(4, 4, {77.9f, 0.0f}),  // D: Friday only, best 77.9
    };
    auto lap = bg::rank(d, rule(bg::Scoring::best_lap));
    expect(lap.positions == std::vector<int32_t>({1, 2, 3, 4}) && !lap.changed, "best_lap keeps the game's order");

    auto of = bg::rank(d, rule(bg::Scoring::best_of));
    expect(of.positions == std::vector<int32_t>({3, 2, 4, 1}) && of.changed,
           "best_of ranks the best lap of either session (D's Friday lap takes pole)");
    expect(of.pole == 77.9f, "best_of pole is the best lap of the weekend");

    auto agg = bg::rank(d, rule(bg::Scoring::aggregate));
    expect(agg.positions == std::vector<int32_t>({2, 1, 3, 4}),
           "aggregate ranks the sum of two sessions; a driver with one session follows the complete aggregates");
    expect(agg.classes[3] == bg::Class::partial && !agg.aggregate_one_session, "one-session driver is partial");

    std::vector<bg::Driver> one = {drv(1, 0, {80.0f}), drv(2, 1, {79.0f}), drv(3, 2, {81.0f})};
    auto agg1 = bg::rank(one, rule(bg::Scoring::aggregate));
    expect(agg1.aggregate_one_session && agg1.positions == std::vector<int32_t>({1, 0, 2}),
           "aggregate on a one-session weekend ranks by the best lap (0-based positions kept 0-based)");
}

static void rule_107_tests()
{
    // Pole 80.0 -> limit 85.6. E at 86.0 is outside, F has no time.
    std::vector<bg::Driver> d = {
        drv(10, 1, {80.0f}), drv(11, 2, {86.0f}), drv(12, 3, {85.5f}), drv(13, 4, {0.f}), drv(14, 5, {82.0f}),
    };
    auto r = bg::rank(d, rule(bg::Scoring::best_lap, true));
    expect(r.limit > 85.59f && r.limit < 85.61f, "107 % limit is 1.07 x pole");
    expect(r.classes[1] == bg::Class::outside_107 && r.classes[2] == bg::Class::ranked, "86.0 outside, 85.5 inside");
    expect(r.positions == std::vector<int32_t>({1, 4, 2, 5, 3}),
           "best_lap + 107 %: the slow car goes behind every car inside the limit, ahead of the car without a time");

    auto off = bg::rank(d, rule(bg::Scoring::best_lap, false));
    expect(!off.changed && off.limit == 0.f, "rule_107 off changes nothing under best_lap");

    auto of = bg::rank(d, rule(bg::Scoring::best_of, true));
    expect(of.positions == std::vector<int32_t>({1, 4, 3, 5, 2}), "best_of + 107 %: ranked by time, slow car behind");

    std::vector<bg::Driver> none = {drv(1, 1, {0.f}), drv(2, 2, {0.f})};
    auto n = bg::rank(none, rule(bg::Scoring::best_of, true));
    expect(!n.changed && n.pole == 0.f, "no times at all: the game's order stays");

    std::vector<bg::Driver> uncl = {drv(1, 1, {80.f}), drv(2, bg::UNCLASSIFIED, {0.f}), drv(3, bg::UNCLASSIFIED, {79.f})};
    auto u = bg::rank(uncl, rule(bg::Scoring::best_of));
    expect(u.positions == std::vector<int32_t>({2, bg::UNCLASSIFIED, 1}),
           "a driver with a time is classified; one with neither time nor position stays unclassified");
}

static void row_tests()
{
    auto l = bg::row_layout({3, 2}, 8);
    bool ok = l.size() == 8 && l[0].row == 0 && l[0].cars == 3 && l[2].index == 2 && l[3].row == 1 && l[3].cars == 2 &&
              l[5].row == 2 && l[5].cars == 3 && l[7].row == 2 && l[7].index == 2;
    expect(ok, "3-2-3 layout: rows of 3, 2, 3");
    auto t = bg::row_layout({4, 3}, 9);
    expect(t.size() == 9 && t[8].row == 2 && t[8].cars == 2 && t[8].index == 1, "4-3-4: the last row takes what is left");
    expect(bg::row_layout({3, 0}, 6).empty() && bg::row_layout({}, 6).empty(), "a zero or empty pattern lays out nothing");
    expect(bg::row_offset({0, 0, 2}) == -0.5f && bg::row_offset({0, 1, 2}) == 0.5f, "2-wide rows keep the stock offsets");
    expect(bg::row_offset({0, 0, 3}) == -0.8f && bg::row_offset({0, 1, 3}) == 0.f && bg::row_offset({0, 2, 3}) == 0.8f,
           "3-wide rows span 0.8 spacing each side");
    {
        // A straight stock grid along -z: row k at z = -16k, slots at x = -3 (pole side, 4 m ahead) and +3.
        std::vector<bg::Vec3> stock;
        for (int k = 0; k < 11; k++) {
            stock.push_back({-3.f, 1.f, -16.f * k});
            stock.push_back({3.f, 1.f, -16.f * k - 8.f});
        }
        auto p0 = bg::row_position({3, 2}, stock, 0), p2 = bg::row_position({3, 2}, stock, 2);
        auto p3 = bg::row_position({3, 2}, stock, 3), p5 = bg::row_position({3, 2}, stock, 5);
        auto near = [](float a, float b) { return std::fabs(a - b) < 1e-3f; };
        expect(p0 && near(p0->x, -4.8f) && near(p0->z, -4.f) && near(p0->y, 1.f), "3-2-3: pole on the pole side of row 0");
        expect(p2 && near(p2->x, 4.8f) && near(p2->z, -4.f), "3-2-3: third car of row 0 on the far side");
        expect(p3 && near(p3->x, -3.f) && near(p3->z, -20.f), "3-2-3: row 1 holds 2 cars on stock row 1's line");
        expect(p5 && near(p5->x, -4.8f) && near(p5->z, -36.f), "3-2-3: row 2 is 3 wide again");
        expect(!bg::row_position({}, stock, 0) && !bg::row_position({3, 2}, stock, 40),
               "no pattern or a slot past 31 keeps the track's slot");
        std::vector<bg::Vec3> short_grid(stock.begin(), stock.begin() + 4);
        expect(!bg::row_position({3, 2}, short_grid, 5), "a row the stock grid lacks keeps the track's slot");
        std::vector<bg::Vec3> flat(4, bg::Vec3{0.f, 0.f, 0.f});
        expect(!bg::row_position({3, 2}, flat, 0), "a degenerate stock grid keeps the track's slot");
    }
    bg::Rule r;
    r.rows = {3, 2};
    expect(!r.reranks() && bg::describe(r) == "qualifying best_lap, 107 % rule off, rows 3-2",
           "rows alone do not re-rank; describe names them");
    bg::Scoring s;
    expect(bg::parse_scoring("aggregate", s) && s == bg::Scoring::aggregate && !bg::parse_scoring("best", s),
           "parse_scoring takes the three schema values only");
}

static bg::SplineNode line_seg(float d0, float d1, float x0, float y0, float z0, float x1, float y1, float z1)
{
    bg::SplineNode n{};
    n.d0 = d0;
    n.d1 = d1;
    n.len = d1 - d0;
    // P(t) = 0.5 * (c0 + t*c1): c0 = 2*P0, c1 = 2*(P1 - P0).
    n.pos_c[0][0] = 2.f * x0;
    n.pos_c[0][1] = 2.f * y0;
    n.pos_c[0][2] = 2.f * z0;
    n.pos_c[1][0] = 2.f * (x1 - x0);
    n.pos_c[1][1] = 2.f * (y1 - y0);
    n.pos_c[1][2] = 2.f * (z1 - z0);
    const float dx = x1 - x0, dy = y1 - y0, dz = z1 - z0;
    const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (l > 1e-5f) {
        n.tan_c[0][0] = 2.f * dx / l;
        n.tan_c[0][1] = 2.f * dy / l;
        n.tan_c[0][2] = 2.f * dz / l;
    }
    return n;
}

static bg::SplineLane make_oval_track(float straight_len, float radius)
{
    // Closed stadium oval:
    // 1) Main straight of length `straight_len` heading -Z along X = 0 (z from +straight_len/2 down to -straight_len/2),
    //    split across s = 0 near the middle so pole (ahead of s = 0) wraps backwards across s = 0 -> length!
    // 2) Semicircle at -Z of radius `radius` from X = 0 to X = 2*radius
    // 3) Back straight heading +Z along X = 2*radius
    // 4) Entry semicircle at +Z of radius `radius` from X = 2*radius curving onto the main straight at (0, +straight_len/2)
    bg::SplineLane lane{};
    lane.closed = true;
    std::vector<std::array<float, 3>> pts;
    const int n_str = std::max(10, int(straight_len / 10.f));
    const int n_arc = 32;
    const float pi = 3.14159265f;
    // Start s = 0 halfway down the main straight (z = 0), heading -Z to z = -straight_len/2:
    for (int i = 0; i < n_str / 2; ++i) {
        float u = float(i) / float(n_str / 2);
        pts.push_back({0.f, -15.f, -u * 0.5f * straight_len});
    }
    // Turn 1 semicircle around (radius, -straight_len/2) from angle pi to 2*pi:
    for (int i = 0; i < n_arc; ++i) {
        float a = pi + (float(i) / float(n_arc)) * pi;
        pts.push_back({radius + radius * std::cos(a), -15.f, -0.5f * straight_len - radius * std::sin(a)});
    }
    // Back straight heading +Z along x = 2*radius:
    for (int i = 0; i < n_str; ++i) {
        float u = float(i) / float(n_str);
        pts.push_back({2.f * radius, -12.f, -0.5f * straight_len + u * straight_len});
    }
    // Final corner semicircle around (radius, +straight_len/2) from angle 0 to pi, climbing from -12 to -15:
    for (int i = 0; i < n_arc; ++i) {
        float frac = float(i) / float(n_arc);
        float a = frac * pi;
        float y = -12.f + (-3.f) * frac;
        pts.push_back({radius + radius * std::cos(a), y, 0.5f * straight_len + radius * std::sin(a)});
    }
    // Second half of main straight from z = +straight_len/2 back to z = 0 (s -> track.length):
    for (int i = 0; i < n_str / 2; ++i) {
        float u = float(i) / float(n_str / 2);
        pts.push_back({0.f, -15.f, 0.5f * straight_len * (1.f - u)});
    }

    float s = 0.f;
    for (size_t i = 0; i < pts.size(); ++i) {
        const auto &a = pts[i];
        const auto &b = pts[(i + 1) % pts.size()];
        const float dx = b[0] - a[0], dz = b[2] - a[2];
        const float seg = std::sqrt(dx * dx + dz * dz);
        lane.nodes.push_back(line_seg(s, s + seg, a[0], a[1], a[2], b[0], b[1], b[2]));
        s += seg;
    }
    lane.length = s;
    return lane;
}

static std::vector<bg::Mat4> stock_f1_grid_heading_neg_z(float pole_z)
{
    // Stock 22-car F1 grid heading -Z (row2 = (0,0,-1), row0 = (-1,0,0), row1 = (0,1,0)), 8 m per car:
    std::vector<bg::Mat4> out;
    for (int k = 0; k < 22; ++k) {
        bg::Mat4 m{};
        m.m[0] = -1.f;
        m.m[5] = 1.f;
        m.m[10] = -1.f;
        m.m[12] = (k & 1) ? 4.5f : -3.0f; // matches Bahrain's asymmetric -3.0 / +4.5 m offsets
        m.m[13] = -15.f;
        m.m[14] = pole_z + 8.f * float(k);
        m.m[15] = 1.f;
        out.push_back(m);
    }
    return out;
}

static void spline_grid_tests()
{
    // 1. Long straight (Bahrain-like 700 m straight, pole 120 m past s = 0 so 60 cars wrap across s = 0 -> length):
    auto long_track = make_oval_track(700.f, 80.f);
    auto stock_long = stock_f1_grid_heading_neg_z(-120.f);

    expect(!bg::build_spline_grid(long_track, stock_long, 22).has_value(),
           "stock <= 24-car grids stay untouched by default");

    auto p60 = bg::build_spline_grid(long_track, stock_long, 60);
    expect(p60.has_value() && p60->slots.size() == 60, "60-car long-straight spline grid builds 60 slots");
    if (p60) {
        expect(std::fabs(p60->step - 4.5f) < 1e-3f,
               "60-car long-straight grid packs at 4.5 m/car (265.5 m span instead of 472 m)");
        expect(p60->curved_slots == 0, "all 60 slots fit on the long straight with 0 curved slots");
        const auto &pole = p60->slots[0];
        expect(std::fabs(pole.m[12] - (-3.0f)) < 0.05f && std::fabs(pole.m[14] - (-120.f)) < 0.2f &&
                   pole.m[10] < -0.99f && pole.m[0] < -0.99f,
               "slot 0 anchors directly on pole with matching right-handed basis");
        const auto &last = p60->slots[59];
        const float expected_last_z = -120.f + 59.f * 4.5f; // +145.5 m (wraps cleanly across z = 0 / s = 0!)
        expect(std::fabs(last.m[12] - 4.5f) < 0.1f && std::fabs(last.m[14] - expected_last_z) < 0.5f,
               "slot 59 wraps cleanly across the s = 0 lap seam without any gap jump");
    }

    // 2. Short straight (Monaco/Imola-like 180 m straight, pole at z = -60 -> only 150 m behind pole before the final corner):
    auto short_track = make_oval_track(180.f, 60.f);
    auto stock_short = stock_f1_grid_heading_neg_z(-60.f);
    auto ps60 = bg::build_spline_grid(short_track, stock_short, 60);
    expect(ps60.has_value() && ps60->slots.size() == 60, "60-car short-straight spline grid builds 60 slots");
    if (ps60) {
        expect(std::fabs(ps60->step - 4.0f) < 1e-3f, "short-straight grid tightens to 4.0 m/car minimum step");
        expect(ps60->curved_slots > 10, "rear slots follow the spline around the final corner");
        const auto &tail = ps60->slots[59];
        // Rear car is partway around the semicircle (x > 10 m, rotated heading with significant +X/-X component and climbed y > -15):
        const float rot_det = tail.m[0] * (tail.m[5] * tail.m[10] - tail.m[6] * tail.m[9]) -
                              tail.m[1] * (tail.m[4] * tail.m[10] - tail.m[6] * tail.m[8]) +
                              tail.m[2] * (tail.m[4] * tail.m[9] - tail.m[5] * tail.m[8]);
        expect(tail.m[12] > 10.f && std::fabs(tail.m[8]) > 0.25f && tail.m[13] > -14.9f &&
                   std::fabs(rot_det - 1.f) < 1e-2f,
               "corner-placed tail car follows track curve, elevation climb, and keeps an orthonormal right-handed matrix");
    }
}

int main()
{
    scoring_tests();
    rule_107_tests();
    row_tests();
    spline_grid_tests();
    printf("%s\n", fails ? "box_grid_test: FAILED" : "box_grid_test: all passed");
    return fails ? 1 : 0;
}
