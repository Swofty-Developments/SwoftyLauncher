#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace runtime::race_strategy_plan {

constexpr int LOG_FIRST = 10;

constexpr uint64_t PLAN_TABLE = 0x128;
constexpr int PLAN_COUNT = 8;
constexpr int SELECTABLE = 2;
constexpr uint64_t PLAN_STINTS_BEGIN = 0x8;
constexpr uint64_t PLAN_STINTS_END = 0x10;
constexpr uint64_t WORKING_BEGIN = 0xd0;
constexpr uint64_t SELECTED = 0x178;
constexpr uint64_t CAR_INDEX = 0xc4;

constexpr uint64_t SESSION_VIEW = 0x10;
constexpr uint64_t VEHICLE_SYSTEM = 0xd8;
constexpr uint64_t VEHICLE_TABLE = 0x28;
constexpr uint64_t VEHICLE_TABLE_END = 0x30;
constexpr uint64_t VEHICLE_COMPONENT = 0x10;

constexpr uint64_t STINT_AGE_STORE_LEN = 7;
constexpr uint64_t STINT_WEAR_STORE_LEN = 5;

constexpr uint64_t FRAME_LOCALS = 0x28;
constexpr int FRAME_SAVED = 8;

using Read = bool(uint64_t address, void *out, size_t n, void *ctx);
using Write = bool(uint64_t address, const void *in, size_t n, void *ctx);

struct Regs {
    uint64_t rax = 0, rbx = 0, rbp = 0, rdi = 0, rsi = 0, rsp = 0, r12 = 0, r13 = 0, r14 = 0, r15 = 0, rip = 0;
};

struct Selection {
    int32_t a = 0, b = 0, c = 0;
};

inline int slot_of(const Selection &s) { return s.a * 4 + s.b * 2 + s.c; }

inline bool valid(const Selection &s) { return s.a >= 0 && s.a < 2 && s.b >= 0 && s.b < 2 && s.c >= 0 && s.c < 2; }

inline Selection game_selection(int a) { return {a, 0, 0}; }

struct Plans {
    uint64_t begin[PLAN_COUNT] = {};
    uint64_t end[PLAN_COUNT] = {};
    uint64_t at[PLAN_COUNT] = {};
};

inline bool has_stints(const Plans &p, int slot) { return p.begin[slot] != p.end[slot]; }

inline int selectable_with_stints(const Plans &p)
{
    int n = 0;
    for (int a = 0; a < SELECTABLE; a++)
        n += has_stints(p, a * 4);
    return n;
}

inline int first_selectable_with_stints(const Plans &p)
{
    for (int a = 0; a < SELECTABLE; a++)
        if (has_stints(p, a * 4))
            return a;
    return -1;
}

inline bool writes_null(uint64_t working_begin, uint64_t plan_begin, uint64_t plan_end)
{
    return working_begin == 0 && plan_begin == plan_end;
}

inline bool read_u64(uint64_t address, Read *read, void *ctx, uint64_t &out)
{
    out = 0;
    return read(address, &out, sizeof out, ctx);
}

inline bool car_resolves(uint64_t strategy, Read *read, void *ctx)
{
    uint8_t car = 0;
    uint64_t view = 0, system = 0, begin = 0, end = 0, entry = 0, component = 0, probe = 0;
    if (!read(strategy + CAR_INDEX, &car, sizeof car, ctx) || !read_u64(strategy + SESSION_VIEW, read, ctx, view) || !view ||
        !read_u64(view + VEHICLE_SYSTEM, read, ctx, system) || !system || !read_u64(system + VEHICLE_TABLE, read, ctx, begin) ||
        !read_u64(system + VEHICLE_TABLE_END, read, ctx, end))
        return false;
    if (!begin || end < begin || car >= (end - begin) / 8)
        return false;
    return read_u64(begin + car * 8ull, read, ctx, entry) && entry && read_u64(entry + VEHICLE_COMPONENT, read, ctx, component) &&
           component && read_u64(component, read, ctx, probe);
}

inline bool read_plans(uint64_t strategy, Read *read, void *ctx, Plans &plans)
{
    for (int i = 0; i < PLAN_COUNT; i++) {
        uint64_t plan = 0;
        if (!read_u64(strategy + PLAN_TABLE + i * 8ull, read, ctx, plan))
            return false;
        plans.at[i] = plan;
        if (!plan)
            continue;
        if (!read_u64(plan + PLAN_STINTS_BEGIN, read, ctx, plans.begin[i]) ||
            !read_u64(plan + PLAN_STINTS_END, read, ctx, plans.end[i]))
            return false;
    }
    return true;
}

inline bool unwind(Regs &r, Read *read, void *ctx)
{
    uint64_t frame[FRAME_SAVED + 1] = {};
    if (!read(r.rsp + FRAME_LOCALS, frame, sizeof frame, ctx))
        return false;
    r.rbx = frame[0];
    r.rbp = frame[1];
    r.rdi = frame[2];
    r.rsi = frame[3];
    r.r12 = frame[4];
    r.r13 = frame[5];
    r.r14 = frame[6];
    r.r15 = frame[7];
    r.rip = frame[8];
    r.rsp += FRAME_LOCALS + sizeof frame;
    r.rax = 0;
    return true;
}

enum class Action : uint8_t { none, substituted, left_empty, unwound };

struct Outcome {
    Action action = Action::none;
    uint8_t car = 0;
    int selected = -1;
    int with = 0;
};

inline Outcome on_plan_loaded(Regs &r, uint64_t *empty_plan, Read *read, Write *write, void *ctx)
{
    Outcome out;
    uint64_t working = 0, begin = 0, end = 0;
    if (!read_u64(r.rsi + WORKING_BEGIN, read, ctx, working))
        return out;
    if (r.r13 && (!read_u64(r.r13 + PLAN_STINTS_BEGIN, read, ctx, begin) || !read_u64(r.r13 + PLAN_STINTS_END, read, ctx, end)))
        return out;
    if (!writes_null(working, begin, end))
        return out;

    Selection chosen;
    read(r.rsi + SELECTED, &chosen, sizeof chosen, ctx);
    read(r.rsi + CAR_INDEX, &out.car, sizeof out.car, ctx);
    out.selected = valid(chosen) ? slot_of(chosen) : -1;

    if (!car_resolves(r.rsi, read, ctx)) {
        out.action = unwind(r, read, ctx) ? Action::unwound : Action::none;
        return out;
    }

    Plans plans;
    int a = -1;
    if (read_plans(r.rsi, read, ctx, plans)) {
        out.with = selectable_with_stints(plans);
        a = first_selectable_with_stints(plans);
    }
    if (a >= 0) {
        Selection to = game_selection(a);
        if (write(r.rsi + SELECTED, &to, sizeof to, ctx)) {
            r.r13 = plans.at[a * 4];
            out.action = Action::substituted;
            return out;
        }
    }
    if (!r.r13)
        r.r13 = reinterpret_cast<uint64_t>(empty_plan);
    out.action = Action::left_empty;
    return out;
}

inline bool on_stint_store(Regs &r, uint64_t site, uint64_t length)
{
    if (r.rax != 0)
        return false;
    r.rip = site + length;
    return true;
}

}
