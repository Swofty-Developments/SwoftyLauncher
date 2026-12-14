#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

// Pure spline-following standing-grid layout for fields past the stock 24-car F1 grid.
// Anchors to the track's authored front grid markers (pole, P2 and the opening rows) on the live main-track spline,
// packs rows behind pole so 60-car GT3 grids do not stretch half a kilometre at F1's 16 m column pitch, and follows
// the 3D spline tangent and elevation around corners when a track's main straight is shorter than the field.

namespace runtime::box_grid {

struct Mat4 {
    float m[16] = {
        1.f, 0.f, 0.f, 0.f, //
        0.f, 1.f, 0.f, 0.f, //
        0.f, 0.f, 1.f, 0.f, //
        0.f, 0.f, 0.f, 1.f,
    };
};

struct SplineNode {
    float d0 = 0.f;
    float d1 = 0.f;
    float len = 0.f;
    float pos_c[4][3]{};
    float tan_c[4][3]{};
};

struct SplineLane {
    std::vector<SplineNode> nodes;
    float length = 0.f;
    bool closed = true;
};

struct SplineSample {
    float px = 0.f, py = 0.f, pz = 0.f;
    float tx = 0.f, ty = 0.f, tz = 1.f;
    float s = 0.f;
};

struct SplineGridPlan {
    std::vector<Mat4> slots;
    float track_length = 0.f;
    float straight_room = 0.f;
    float step = 0.f;
    float s_pole = 0.f;
    float s_last = 0.f;
    size_t curved_slots = 0;
};

inline constexpr size_t SPLINE_GRID_STOCK_MAX = 24;
inline constexpr size_t SPLINE_GRID_MAX_CARS = 64;
inline constexpr float SPLINE_GRID_DEFAULT_STEP = 4.5f; // 9.0 m per column (~265.5 m for 60 cars)
inline constexpr float SPLINE_GRID_MIN_STEP = 4.0f;     // 8.0 m per column (~236.0 m for 60 cars)
inline constexpr float SPLINE_GRID_TURN_RAD = 0.17453293f; // 10 deg
inline constexpr float SPLINE_GRID_CORNER_MARGIN = 10.f;

inline float wrap_spline_dist(float s, float length)
{
    if (!(length > 0.f) || !std::isfinite(s))
        return 0.f;
    float r = std::fmod(s, length);
    if (r < 0.f)
        r += length;
    if (r >= length || r < 0.f)
        r = 0.f;
    return r;
}

inline float signed_spline_delta(float a, float b, float length)
{
    float d = wrap_spline_dist(a - b, length);
    if (d > 0.5f * length)
        d -= length;
    return d;
}

inline SplineSample eval_spline_node(const SplineNode &n, float t, float s)
{
    const float t2 = t * t;
    const float t3 = t2 * t;
    SplineSample out{};
    out.s = s;
    out.px = 0.5f * (n.pos_c[0][0] + t * n.pos_c[1][0] + t2 * n.pos_c[2][0] + t3 * n.pos_c[3][0]);
    out.py = 0.5f * (n.pos_c[0][1] + t * n.pos_c[1][1] + t2 * n.pos_c[2][1] + t3 * n.pos_c[3][1]);
    out.pz = 0.5f * (n.pos_c[0][2] + t * n.pos_c[1][2] + t2 * n.pos_c[2][2] + t3 * n.pos_c[3][2]);

    float tx = 0.5f * (n.tan_c[0][0] + t * n.tan_c[1][0] + t2 * n.tan_c[2][0] + t3 * n.tan_c[3][0]);
    float ty = 0.5f * (n.tan_c[0][1] + t * n.tan_c[1][1] + t2 * n.tan_c[2][1] + t3 * n.tan_c[3][1]);
    float tz = 0.5f * (n.tan_c[0][2] + t * n.tan_c[1][2] + t2 * n.tan_c[2][2] + t3 * n.tan_c[3][2]);
    float tl = std::sqrt(tx * tx + ty * ty + tz * tz);
    if (!(tl > 1e-5f)) {
        // Fallback to derivative of position cubic when tangent coeffs are zeroed in synthetic tests.
        tx = 0.5f * (n.pos_c[1][0] + 2.f * t * n.pos_c[2][0] + 3.f * t2 * n.pos_c[3][0]);
        ty = 0.5f * (n.pos_c[1][1] + 2.f * t * n.pos_c[2][1] + 3.f * t2 * n.pos_c[3][1]);
        tz = 0.5f * (n.pos_c[1][2] + 2.f * t * n.pos_c[2][2] + 3.f * t2 * n.pos_c[3][2]);
        tl = std::sqrt(tx * tx + ty * ty + tz * tz);
    }
    if (tl > 1e-5f) {
        out.tx = tx / tl;
        out.ty = ty / tl;
        out.tz = tz / tl;
    }
    return out;
}

inline SplineSample eval_spline_at(const SplineLane &lane, float dist)
{
    if (lane.nodes.empty() || !(lane.length > 0.f))
        return {};
    const float s = lane.closed ? wrap_spline_dist(dist, lane.length) : std::clamp(dist, 0.f, lane.length);
    auto it = std::lower_bound(lane.nodes.begin(), lane.nodes.end(), s,
                               [](const SplineNode &n, float d) { return n.d1 < d; });
    if (it == lane.nodes.end())
        it = std::prev(lane.nodes.end());
    if (s < it->d0 && it != lane.nodes.begin()) {
        auto prev = std::prev(it);
        if (s <= prev->d1)
            it = prev;
    }
    const float denom = it->len > 1e-5f ? it->len : (it->d1 - it->d0);
    const float t = denom > 1e-5f ? std::clamp((s - it->d0) / denom, 0.f, 1.f) : 0.f;
    return eval_spline_node(*it, t, s);
}

struct SplineProjection {
    SplineSample sample{};
    float dist_xz = 1e30f;
};

inline SplineProjection project_spline_xz(const SplineLane &lane, float x, float z)
{
    SplineProjection best{};
    if (lane.nodes.empty() || !(lane.length > 0.f))
        return best;

    struct Cand {
        size_t idx = 0;
        float d2 = 1e30f;
    };
    std::array<Cand, 4> top{};
    for (size_t i = 0; i < lane.nodes.size(); ++i) {
        const auto &n = lane.nodes[i];
        float node_best = 1e30f;
        for (float t : {0.f, 0.5f, 1.f}) {
            const auto p = eval_spline_node(n, t, n.d0);
            const float dx = p.px - x, dz = p.pz - z;
            node_best = std::min(node_best, dx * dx + dz * dz);
        }
        if (node_best < top.back().d2) {
            top.back() = {i, node_best};
            std::sort(top.begin(), top.end(), [](const Cand &a, const Cand &b) { return a.d2 < b.d2; });
        }
    }

    const size_t limit = std::min(top.size(), lane.nodes.size());
    float best_d2 = 1e30f;
    for (size_t k = 0; k < limit; ++k) {
        if (!(top[k].d2 < 1e29f))
            break;
        const auto &n = lane.nodes[top[k].idx];
        const float span = n.len > 1e-5f ? n.len : std::max(0.f, n.d1 - n.d0);
        float lo = 0.f, hi = 1.f;
        // Narrow around the best of 9 samples first so S-bends inside one segment pick the true minimum.
        float coarse_t = 0.5f, coarse_d2 = 1e30f;
        for (int j = 0; j <= 8; ++j) {
            const float t = float(j) * 0.125f;
            const auto p = eval_spline_node(n, t, n.d0 + t * span);
            const float d2 = (p.px - x) * (p.px - x) + (p.pz - z) * (p.pz - z);
            if (d2 < coarse_d2) {
                coarse_d2 = d2;
                coarse_t = t;
            }
        }
        lo = std::max(0.f, coarse_t - 0.15f);
        hi = std::min(1.f, coarse_t + 0.15f);
        for (int iter = 0; iter < 14; ++iter) {
            const float m1 = lo + (hi - lo) / 3.f;
            const float m2 = hi - (hi - lo) / 3.f;
            const auto p1 = eval_spline_node(n, m1, n.d0 + m1 * span);
            const auto p2 = eval_spline_node(n, m2, n.d0 + m2 * span);
            const float d1 = (p1.px - x) * (p1.px - x) + (p1.pz - z) * (p1.pz - z);
            const float d2 = (p2.px - x) * (p2.px - x) + (p2.pz - z) * (p2.pz - z);
            if (d1 <= d2)
                hi = m2;
            else
                lo = m1;
        }
        const float t = 0.5f * (lo + hi);
        const auto s = eval_spline_node(n, t, wrap_spline_dist(n.d0 + t * span, lane.length));
        const float d2 = (s.px - x) * (s.px - x) + (s.pz - z) * (s.pz - z);
        if (d2 < best_d2) {
            best_d2 = d2;
            best.sample = s;
            best.dist_xz = std::sqrt(d2);
        }
    }
    return best;
}

struct SplineBasis {
    float rx = 1.f, ry = 0.f, rz = 0.f;
    float ux = 0.f, uy = 1.f, uz = 0.f;
    float fx = 0.f, fy = 0.f, fz = 1.f;
};

inline SplineBasis make_spline_basis(const SplineSample &s, float travel, float right_sign)
{
    float fx = s.tx * travel;
    float fy = std::clamp(s.ty * travel, -0.45f, 0.45f);
    float fz = s.tz * travel;
    const float fl = std::sqrt(fx * fx + fy * fy + fz * fz);
    if (fl > 1e-5f) {
        fx /= fl;
        fy /= fl;
        fz /= fl;
    } else {
        fx = 0.f;
        fy = 0.f;
        fz = 1.f;
    }
    float rx = right_sign * fz;
    float rz = -right_sign * fx;
    const float rl = std::sqrt(rx * rx + rz * rz);
    if (rl > 1e-5f) {
        rx /= rl;
        rz /= rl;
    } else {
        rx = 1.f;
        rz = 0.f;
    }
    // up = right_sign * (fwd x right), keeping up.y > 0 regardless of right_sign.
    float ux = right_sign * (-fy * rz);
    float uy = right_sign * (fz * rx - fx * rz);
    float uz = right_sign * (fy * rx);
    const float ul = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (ul > 1e-5f) {
        ux /= ul;
        uy /= ul;
        uz /= ul;
    } else {
        ux = 0.f;
        uy = 1.f;
        uz = 0.f;
    }
    return {rx, 0.f, rz, ux, uy, uz, fx, fy, fz};
}

inline float angle_xz(float ax, float az, float bx, float bz)
{
    const float al = std::sqrt(ax * ax + az * az);
    const float bl = std::sqrt(bx * bx + bz * bz);
    if (!(al > 1e-5f) || !(bl > 1e-5f))
        return 0.f;
    const float c = std::clamp((ax * bx + az * bz) / (al * bl), -1.f, 1.f);
    return std::acos(c);
}

inline std::optional<SplineGridPlan> build_spline_grid(const SplineLane &lane, const std::vector<Mat4> &stock_markers,
                                                       size_t total_cars, bool allow_stock_counts = false)
{
    if ((!allow_stock_counts && total_cars <= SPLINE_GRID_STOCK_MAX) || total_cars < 2 ||
        total_cars > SPLINE_GRID_MAX_CARS)
        return std::nullopt;
    if (!lane.closed || lane.nodes.empty() || !(lane.length >= 200.f && lane.length <= 50000.f) ||
        stock_markers.size() < 4)
        return std::nullopt;

    const auto &m0 = stock_markers[0];
    const auto &m2 = stock_markers[2];
    const auto p0 = project_spline_xz(lane, m0.m[12], m0.m[14]);
    const auto p2 = project_spline_xz(lane, m2.m[12], m2.m[14]);
    if (!(p0.dist_xz <= 35.f) || !(p2.dist_xz <= 35.f))
        return std::nullopt;

    const float dot_fwd = m0.m[8] * p0.sample.tx + m0.m[10] * p0.sample.tz;
    const float ds02 = signed_spline_delta(p0.sample.s, p2.sample.s, lane.length);
    const float travel = std::fabs(dot_fwd) > 0.1f ? (dot_fwd >= 0.f ? 1.f : -1.f) : (ds02 >= 0.f ? 1.f : -1.f);
    if (!(ds02 * travel > 1.0f))
        return std::nullopt;

    const float fx0 = p0.sample.tx * travel, fz0 = p0.sample.tz * travel;
    const float right_sign = (m0.m[0] * fz0 - m0.m[2] * fx0) >= 0.f ? 1.f : -1.f;
    const auto pole_basis = make_spline_basis(p0.sample, travel, right_sign);

    float lat_sum[2]{}, dy_sum[2]{};
    int count[2]{};
    const size_t sample_slots = std::min<size_t>(stock_markers.size(), 8);
    for (size_t k = 0; k < sample_slots; ++k) {
        const auto &mk = stock_markers[k];
        if (!std::isfinite(mk.m[12]) || !std::isfinite(mk.m[13]) || !std::isfinite(mk.m[14]))
            continue;
        const auto pk = project_spline_xz(lane, mk.m[12], mk.m[14]);
        if (!(pk.dist_xz <= 35.f))
            continue;
        const auto bk = make_spline_basis(pk.sample, travel, right_sign);
        const float dx = mk.m[12] - pk.sample.px;
        const float dz = mk.m[14] - pk.sample.pz;
        const size_t col = k & 1;
        lat_sum[col] += dx * bk.rx + dz * bk.rz;
        dy_sum[col] += mk.m[13] - pk.sample.py;
        count[col]++;
    }
    if (count[0] == 0 || count[1] == 0)
        return std::nullopt;

    const float lat[2] = {lat_sum[0] / float(count[0]), lat_sum[1] / float(count[1])};
    const float dy[2] = {dy_sum[0] / float(count[0]), dy_sum[1] / float(count[1])};
    if (!(std::fabs(lat[0] - lat[1]) >= 2.0f) || std::fabs(lat[0]) > 25.f || std::fabs(lat[1]) > 25.f)
        return std::nullopt;

    // Measure straight asphalt room behind pole before the track turns > 10 deg.
    float reached = 0.f;
    const float max_walk = 0.5f * lane.length;
    for (float d = 2.f; d <= max_walk; d += 2.f) {
        const auto sd = eval_spline_at(lane, p0.sample.s - travel * d);
        if (angle_xz(pole_basis.fx, pole_basis.fz, sd.tx * travel, sd.tz * travel) > SPLINE_GRID_TURN_RAD)
            break;
        reached = d;
    }
    const float straight_room = std::max(0.f, reached - SPLINE_GRID_CORNER_MARGIN);

    const float intervals = float(total_cars - 1);
    float step = SPLINE_GRID_DEFAULT_STEP;
    if (straight_room < intervals * SPLINE_GRID_DEFAULT_STEP) {
        if (straight_room >= intervals * SPLINE_GRID_MIN_STEP)
            step = straight_room / intervals;
        else
            step = SPLINE_GRID_MIN_STEP;
    }

    const float corner_half_sep = std::clamp(0.5f * std::fabs(lat[0] - lat[1]), 2.5f, 3.0f);
    const float corner_lat[2] = {lat[0] >= lat[1] ? corner_half_sep : -corner_half_sep,
                                 lat[0] >= lat[1] ? -corner_half_sep : corner_half_sep};

    SplineGridPlan plan{};
    plan.track_length = lane.length;
    plan.straight_room = straight_room;
    plan.step = step;
    plan.s_pole = p0.sample.s;
    plan.slots.resize(total_cars);

    for (size_t i = 0; i < total_cars; ++i) {
        const float s_i = wrap_spline_dist(p0.sample.s - travel * float(i) * step, lane.length);
        if (i + 1 == total_cars)
            plan.s_last = s_i;
        const auto si = eval_spline_at(lane, s_i);
        const auto bi = make_spline_basis(si, travel, right_sign);
        const float turn = angle_xz(pole_basis.fx, pole_basis.fz, bi.fx, bi.fz);
        if (turn > SPLINE_GRID_TURN_RAD)
            ++plan.curved_slots;

        // Smoothly recenter the two columns onto the track centreline as the grid enters a bend (5..15 deg).
        constexpr float BLEND_LO = 0.08726646f; // 5 deg
        constexpr float BLEND_HI = 0.26179939f; // 15 deg
        const float u_raw = std::clamp((turn - BLEND_LO) / (BLEND_HI - BLEND_LO), 0.f, 1.f);
        const float u = u_raw * u_raw * (3.f - 2.f * u_raw);
        const size_t col = i & 1;
        const float lat_eff = lat[col] + u * (corner_lat[col] - lat[col]);

        Mat4 mat{};
        mat.m[0] = bi.rx;
        mat.m[1] = bi.ry;
        mat.m[2] = bi.rz;
        mat.m[3] = 0.f;
        mat.m[4] = bi.ux;
        mat.m[5] = bi.uy;
        mat.m[6] = bi.uz;
        mat.m[7] = 0.f;
        mat.m[8] = bi.fx;
        mat.m[9] = bi.fy;
        mat.m[10] = bi.fz;
        mat.m[11] = 0.f;
        mat.m[12] = si.px + bi.rx * lat_eff;
        mat.m[13] = si.py + dy[col];
        mat.m[14] = si.pz + bi.rz * lat_eff;
        mat.m[15] = 1.f;
        plan.slots[i] = mat;
    }

    return plan;
}

} // namespace runtime::box_grid
