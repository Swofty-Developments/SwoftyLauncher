#include "core/runtime/build.hpp"
#include "core/runtime/build_proof.hpp"
#include "core/apply/moments.hpp"
#include "core/runtime/loader/core_sets.hpp"
#include "core/runtime/runtime.hpp"
#include "core/runtime/stage.hpp"
#include "core/weather/chain.hpp"
#include "core/weather/track_conditions_logic.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <atomic>
#include <bit>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

// Track conditions (SwoftyCoreTrackOps, docs/std/systems/track-conditions.md), two parts an addon asks for while it
// loads; a part nobody asked for installs nothing.
//  - rain materials: the rain system looks up the materials it draws by name every frame, from two tables of four names.
//  - surface grip: the two grip factors (+0x20, +0x24) Car_Surface_SampleAt answers for a wheel, by the surface's type.
// Each part has its own layout proof and its own mixin set. Requests are dropped and the game's values put back as a
// session loads and again as it unloads. Nothing is applied in a shared session, and no grip in Time Trial or F1 World.

namespace {

namespace tc = swofty_core::weather::track_conditions;
namespace bp = runtime::build_proof;
namespace mem = swofty::mem;

constexpr uintptr_t RAIN_NAMES = 0x10, RAIN_LAYER = 0x80, RAIN_COUNTS = 0x75c98;
constexpr uintptr_t SURFACE_TYPE = 0x78, SAMPLE_GRIP = 0x20;

constexpr const char *RAIN_INIT = "Game_RainfallSystem_Initialise", *HASH_NAME = "Ne_HashedName_FromString";
constexpr const char *GRIP_VT = "vt_Car_VehicleEnvironment";
constexpr const char *const RAIN_BINDINGS[] = {RAIN_INIT, HASH_NAME};
constexpr const char *const GRIP_BINDINGS[] = {GRIP_VT};

constexpr bp::Proof RAIN_LAYOUT{"the rain system's material tables (+0x10, +0x90)", bp::bit(bp::Build::steam_1_0_145)};
constexpr bp::Proof GRIP_LAYOUT{"the wheel surface sample (+0x20, +0x24) and the surface type (+0x78)",
                                bp::bit(bp::Build::kb) | bp::bit(bp::Build::steam_1_0_145)};
constexpr bp::Gate GATES[tc::PARTS] = {{"[track] rain materials", &RAIN_LAYOUT, RAIN_BINDINGS},
                                       {"[track] surface grip", &GRIP_LAYOUT, GRIP_BINDINGS}};
constexpr const char *SETS[tc::PARTS] = {"track conditions: rain materials", "track conditions: surface grip"};

struct HashedName {
    uint64_t key;
    const char *text;
};

using RainInit = uintptr_t(void *, void *, void *, void *);
using HashName = void *(HashedName *, const char *);
using SampleAt = uintptr_t(void *, uint8_t *, void *, void **, void *, uintptr_t, uintptr_t);

RainInit *rain_orig = nullptr;
SampleAt *grip_orig = nullptr;
HashName *hash_name = nullptr;

std::atomic<uint32_t> g_wanted{0}, g_live{0};
uint32_t g_offered = 0, g_settled = 0; // the commit pass alone

// The requests and the rain system's names, under g_lock. Made on first use and never destroyed: the game's threads may
// outlive the core's static objects.
struct State {
    tc::Conditions conditions;
    uint8_t *rain = nullptr; // the rain system stock and now belong to
    HashedName stock[tc::LAYERS][tc::KINDS] = {};
    std::string now[tc::LAYERS][tc::KINDS];
    bool rain_read = false, rain_bad = false;
};
std::mutex g_lock;
State &state()
{
    static State &s = *new State;
    return s;
}
std::atomic<bool> g_changed{false};

// What the hooks read; 0 while nothing applies.
std::atomic<bool> g_grip_on{false};
std::atomic<float> g_grip[tc::SURFACES];

std::atomic<uint8_t *> g_rain{nullptr};

constexpr bool has(uint32_t mask, uint32_t part) { return mask >> part & 1; }

uintptr_t rain_initialise(void *self, void *a2, void *a3, void *a4)
{
    g_rain.store(static_cast<uint8_t *>(self), std::memory_order_release);
    return rain_orig(self, a2, a3, a4);
}

uintptr_t sample_at(void *env, uint8_t *out, void *contact, void **surface, void *wheel, uintptr_t vehicle, uintptr_t index)
{
    uintptr_t r = grip_orig(env, out, contact, surface, wheel, vehicle, index);
    if (!g_grip_on.load(std::memory_order_relaxed) || !out || !surface)
        return r;
    auto *record = static_cast<const uint8_t *>(*surface);
    if (!record || !mem::readable(record + SURFACE_TYPE, sizeof(uint32_t)))
        return r;
    uint32_t type;
    std::memcpy(&type, record + SURFACE_TYPE, sizeof type);
    if (type >= tc::SURFACES)
        return r;
    float scale = g_grip[type].load(std::memory_order_relaxed);
    auto *grip = reinterpret_cast<float *>(out + SAMPLE_GRIP);
    grip[0] = tc::scale_grip(grip[0], scale);
    grip[1] = tc::scale_grip(grip[1], scale);
    return r;
}

HashedName hashed(const std::string &text)
{
    HashedName n{};
    hash_name(&n, text.c_str());
    return n;
}

HashedName *rain_entry(uint8_t *rain, uint32_t layer, uint32_t kind)
{
    return reinterpret_cast<HashedName *>(rain + RAIN_NAMES + layer * RAIN_LAYER) + kind;
}

// Whether the rain system's tables hold exactly the game's own eight names; keeps them to put back.
bool rain_ready(State &st)
{
    uint8_t *rain = g_rain.load(std::memory_order_acquire);
    if (rain != st.rain) { // another one: it starts with the game's names
        st.rain = rain;
        st.rain_read = st.rain_bad = false;
        for (auto &layer : st.now)
            for (std::string &name : layer)
                name.clear();
    }
    if (!rain || st.rain_bad)
        return false;
    if (st.rain_read)
        return true;
    bool ok = mem::readable(rain + RAIN_NAMES, tc::LAYERS * RAIN_LAYER) && mem::readable(rain + RAIN_COUNTS, 8);
    if (ok) {
        uint32_t counts[2];
        std::memcpy(counts, rain + RAIN_COUNTS, sizeof counts);
        if (!counts[0] && !counts[1])
            return false; // not filled yet
        ok = counts[0] == tc::KINDS && counts[1] == tc::KINDS;
    }
    for (uint32_t l = 0; ok && l < tc::LAYERS; l++)
        for (uint32_t k = 0; ok && k < tc::KINDS; k++) {
            st.stock[l][k] = *rain_entry(rain, l, k);
            ok = st.stock[l][k].key && st.stock[l][k].key == hashed(tc::stock_material(l, k)).key;
        }
    st.rain_read = ok;
    st.rain_bad = !ok;
    if (!ok)
        swofty::log("[track] rain materials off: the rain system's tables do not hold the game's eight materials");
    return ok;
}

// Under g_lock, on the flow thread.
void apply_rain(State &st)
{
    if (!has(g_live, SWOFTY_TRACK_PART_RAIN_MATERIALS) || !rain_ready(st))
        return;
    unsigned changed = 0, own = 0;
    for (uint32_t l = 0; l < tc::LAYERS; l++)
        for (uint32_t k = 0; k < tc::KINDS; k++) {
            std::string want = st.conditions.material(l, k);
            own += !want.empty();
            if (want == st.now[l][k])
                continue;
            HashedName n = want.empty() ? st.stock[l][k] : hashed(want);
            auto *e = reinterpret_cast<volatile HashedName *>(rain_entry(st.rain, l, k));
            e->text = n.text;
            e->key = n.key; // the lookup goes by the key
            st.now[l][k] = std::move(want);
            changed++;
        }
    if (changed)
        swofty::log("[track] rain materials: %u of %u are an addon's", own, tc::LAYERS * tc::KINDS);
}

// Brings what the hooks read in line with the requests. On the flow thread.
void apply()
{
    std::lock_guard<std::mutex> g(g_lock);
    State &st = state();
    g_changed.store(false, std::memory_order_relaxed);
    if (has(g_live, SWOFTY_TRACK_PART_SURFACE_GRIP)) {
        bool scaled = false, moved = false;
        for (uint32_t s = 0; s < tc::SURFACES; s++) {
            float v = st.conditions.grip(s);
            moved |= g_grip[s].exchange(v, std::memory_order_relaxed) != v;
            scaled |= v != 1;
        }
        g_grip_on.store(scaled, std::memory_order_relaxed);
        if (moved)
            swofty::log("[track] surface grip %s (tarmac x%.2f, grass x%.2f)", scaled ? "scaled" : "is the game's",
                        double(g_grip[SWOFTY_SURFACE_TARMAC].load()), double(g_grip[SWOFTY_SURFACE_GRASS].load()));
    }
    apply_rain(st);
    if (!st.rain_read && !st.rain_bad && has(g_live, SWOFTY_TRACK_PART_RAIN_MATERIALS) && !st.conditions.requests.empty())
        g_changed.store(true, std::memory_order_relaxed); // the rain system is not filled yet
}

// Under g_lock.
int part_state_locked(uint32_t part)
{
    if (part >= tc::PARTS)
        return SWOFTY_ASSET_INVALID;
    if (!has(g_live.load(std::memory_order_relaxed), part))
        return SWOFTY_ASSET_UNAVAILABLE;
    return state().conditions.open(part) ? SWOFTY_ASSET_OK : SWOFTY_ASSET_LATE;
}

int part_state(uint32_t part)
{
    std::lock_guard<std::mutex> g(g_lock);
    return part_state_locked(part);
}

// A request outside a session would be dropped with the next unload at the latest, so it is refused as late.
template <class Ask> int request(uint32_t part, const char *owner, Ask &&ask)
{
    if (!owner)
        return SWOFTY_ASSET_INVALID;
    std::lock_guard<std::mutex> g(g_lock);
    if (int s = part_state_locked(part); s != SWOFTY_ASSET_OK)
        return s;
    int r = ask(state().conditions.requests, std::string_view(owner));
    if (r == SWOFTY_ASSET_OK)
        g_changed.store(true, std::memory_order_relaxed);
    return r;
}

int op_available() { return g_live.load(std::memory_order_relaxed) != 0; }

int op_use(const char *owner, uint32_t parts)
{
    if (!owner || !*owner || !parts || parts & ~tc::ALL_PARTS)
        return SWOFTY_ASSET_INVALID;
    uint32_t had = g_wanted.fetch_or(parts);
    if (parts & ~had)
        swofty::log("[track] %s asks for:%s%s", owner, has(parts, SWOFTY_TRACK_PART_RAIN_MATERIALS) ? " rain materials" : "",
                    has(parts, SWOFTY_TRACK_PART_SURFACE_GRIP) ? " surface grip" : "");
    return SWOFTY_ASSET_OK;
}

int op_rain_material(const char *owner, uint32_t layer, uint32_t kind, const char *name)
{
    return request(SWOFTY_TRACK_PART_RAIN_MATERIALS, owner,
                   [&](tc::Requests &r, std::string_view o) { return r.material(o, layer, kind, name ? name : ""); });
}

int op_surface_grip(const char *owner, uint32_t surface, float scale)
{
    return request(SWOFTY_TRACK_PART_SURFACE_GRIP, owner,
                   [&](tc::Requests &r, std::string_view o) { return r.grip(o, surface, scale); });
}

int op_reset(const char *owner)
{
    if (!owner)
        return SWOFTY_ASSET_INVALID;
    std::lock_guard<std::mutex> g(g_lock);
    state().conditions.requests.reset(owner);
    g_changed.store(true, std::memory_order_relaxed);
    return SWOFTY_ASSET_OK;
}

constexpr SwoftyTrackOps g_track_ops{SWOFTY_TRACK_OPS_VERSION, op_available,    part_state, op_use,
                                     op_rain_material,         op_surface_grip, op_reset};

// An addon asks while it loads, after the first offer of the core sets; the commit pass offers them again for that, and
// once more after the addons of the window stage, so each part is offered on the first pass after someone asked.
std::vector<runtime::CoreMixins> track_mixins()
{
    std::vector<runtime::CoreMixins> out;
    if (!runtime::addons_loaded() || !runtime::code_ready())
        return out;
    uint32_t fresh = g_wanted.load() & ~g_offered;
    for (uint32_t p = 0; p < tc::PARTS; p++) {
        if (!has(fresh, p))
            continue;
        g_offered |= 1u << p;
        if (!runtime::holds(GATES[p])) {
            g_settled |= 1u << p;
            continue;
        }
        if (p == SWOFTY_TRACK_PART_RAIN_MATERIALS) {
            hash_name = reinterpret_cast<HashName *>(swofty::api->resolve(HASH_NAME));
            out.push_back({SETS[p], {{RAIN_INIT, SWOFTY_MIXIN_WRAP, 100, (void *)&rain_initialise, (void **)&rain_orig}}});
        } else {
            for (std::atomic<float> &v : g_grip)
                v.store(1, std::memory_order_relaxed);
            out.push_back(
                {SETS[p],
                 {{GRIP_VT, SWOFTY_MIXIN_WITH_ARG(SWOFTY_MIXIN_VTABLE, 5), 100, (void *)&sample_at, (void **)&grip_orig}}});
        }
    }
    return out;
}

void track_commit()
{
    for (uint32_t p = 0; p < tc::PARTS; p++) {
        if (!has(g_offered & ~g_settled, p))
            continue;
        g_settled |= 1u << p;
        bool live = runtime::core_mixins_active(SETS[p]);
        if (live)
            g_live.fetch_or(1u << p);
        swofty::log("%s %s", GATES[p].feature, live ? "armed" : "did not install (see the [core] lines)");
    }
}

// Drops every request, puts the game's values back and opens the parts the session may be given.
void start_over(const tc::SessionRules &rules)
{
    {
        std::lock_guard<std::mutex> g(g_lock);
        state().conditions.load(rules);
    }
    apply();
}

runtime::loader::FunctionSet track_core_set{runtime::loader::CoreSetId::track_conditions, track_mixins, track_commit};

}

namespace runtime {

void track_conditions_flow(uint32_t to, const char *name)
{
    if (to != 1 || !name || !g_live.load(std::memory_order_relaxed))
        return;
    if (!std::strcmp(name, "StateLoadSession")) {
        std::string mode = swofty_core::apply::moments::current_mode("the track conditions");
        const char *shared = swofty_core::weather::shared_session(mode, online_career_in_room());
        if (*shared)
            swofty::log("[track] %s: the track conditions stay the game's", shared);
        tc::SessionRules rules = tc::session_rules(mode, shared);
        if (rules.open && !rules.grip && has(g_live, SWOFTY_TRACK_PART_SURFACE_GRIP))
            swofty::log("[track] %s: the surface grip stays the game's", mode.c_str());
        start_over(rules);
    } else if (!std::strcmp(name, "StateUnloadSession")) {
        start_over({});
    }
}

void track_conditions_tick()
{
    if (g_changed.load(std::memory_order_relaxed))
        apply();
}

}

extern "C" __declspec(dllexport) const SwoftyTrackOps *SwoftyCoreTrackOps(void) { return &g_track_ops; }
