// Host unit test for the track conditions' requests (core/weather/track_conditions_logic.hpp): what is refused, how the
// requests of several addons combine, and what is left after a withdrawal, a reset and a session unload. Then the SDK's
// calls (swofty/systems/track_conditions.hpp) over a table.
#include "core/weather/track_conditions_logic.hpp"

#include <swofty/systems/track_conditions.hpp>

#include <bit>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>

namespace tc = swofty_core::weather::track_conditions;
namespace sdk = swofty::track_conditions;

static int fails;

static void expect(bool ok, const std::string &what)
{
    printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

static bool close(float a, float b) { return std::fabs(a - b) < 1e-5f; }

static void test_grip()
{
    tc::Requests r;
    expect(r.grip(SWOFTY_SURFACE_GRASS) == 1, "no request: the game's grip");
    expect(r.grip("a", SWOFTY_SURFACE_TARMAC, 0.85f) == SWOFTY_ASSET_OK &&
               r.grip("b", SWOFTY_SURFACE_TARMAC, 0.5f) == SWOFTY_ASSET_OK && close(r.grip(SWOFTY_SURFACE_TARMAC), 0.425f) &&
               r.grip(SWOFTY_SURFACE_GRASS) == 1,
           "two owners' scales multiply, on their surface alone");
    expect(r.grip("b", SWOFTY_SURFACE_TARMAC, 1) == SWOFTY_ASSET_OK && close(r.grip(SWOFTY_SURFACE_TARMAC), 0.85f),
           "a new scale replaces the owner's");
    r.grip("a", SWOFTY_SURFACE_ROCK, 0.2f);
    r.grip("b", SWOFTY_SURFACE_ROCK, 0.2f);
    expect(close(r.grip(SWOFTY_SURFACE_ROCK), tc::GRIP_MIN), "the product is held to the range");
    expect(r.grip("a", SWOFTY_SURFACE_COUNT, 1) == SWOFTY_ASSET_INVALID &&
               r.grip("a", SWOFTY_SURFACE_TARMAC, 0) == SWOFTY_ASSET_INVALID &&
               r.grip("a", SWOFTY_SURFACE_TARMAC, 3) == SWOFTY_ASSET_INVALID &&
               r.grip("a", SWOFTY_SURFACE_TARMAC, INFINITY) == SWOFTY_ASSET_INVALID,
           "an unknown surface or a scale out of range is refused");
    expect(close(tc::scale_grip(0.9f, 0.5f), 0.45f) && tc::scale_grip(0, 0.5f) == 0 && tc::scale_grip(50, 0.5f) == 50 &&
               std::isnan(tc::scale_grip(NAN, 0.5f)),
           "only a sane grip factor is scaled");
}

static void test_materials()
{
    tc::Requests r;
    const std::string snow = "eaid://vfx_package/rain/materials/snowfall_storm.material";
    const std::string ash = "eaid://mod/ash.material";
    expect(tc::stock_material(SWOFTY_RAIN_LAYER_NEAR, SWOFTY_RAIN_KIND_STORM) ==
                   "eaid://vfx_package/rain/materials/rainfall_storm.material" &&
               tc::stock_material(SWOFTY_RAIN_LAYER_MID, SWOFTY_RAIN_KIND_INTERMEDIATE_WET) ==
                   "eaid://vfx_package/rain/materials/rainfall_intermediate_wet_mid.material",
           "the game's material names");
    expect(r.material(0, 3).empty(), "no request: the game's material");
    r.material("a", 0, 3, snow);
    r.material("b", 0, 3, ash);
    expect(r.material(0, 3) == ash && r.material(1, 3).empty(), "the newest request counts, for its layer and kind");
    r.material("a", 0, 3, snow);
    expect(r.material(0, 3) == ash, "asking for the same again does not make it newer");
    r.material("b", 0, 3, "");
    expect(r.material(0, 3) == snow, "an empty name withdraws it and the older one is back");
    expect(r.material("a", 0, 3, "rain.material") == SWOFTY_ASSET_INVALID &&
               r.material("a", 0, 3, "eaid://x.mesh") == SWOFTY_ASSET_INVALID &&
               r.material("a", 0, 3, "eaid://a b.material") == SWOFTY_ASSET_INVALID &&
               r.material("a", 0, 3, "eaid://" + std::string(300, 'x') + ".material") == SWOFTY_ASSET_INVALID &&
               r.material("a", 2, 0, snow) == SWOFTY_ASSET_INVALID && r.material("a", 0, 4, snow) == SWOFTY_ASSET_INVALID &&
               r.material(0, 3) == snow,
           "a name that is no material, or an unknown layer or kind, is refused");
}

static void test_reset()
{
    tc::Requests r;
    r.grip("a", SWOFTY_SURFACE_TARMAC, 0.5f);
    r.grip("b", SWOFTY_SURFACE_GRASS, 0.25f);
    r.reset("nobody");
    r.reset("a");
    expect(close(r.grip(SWOFTY_SURFACE_GRASS), 0.25f) && r.grip(SWOFTY_SURFACE_TARMAC) == 1,
           "reset takes one owner's requests back");
    r.clear();
    expect(r.empty() && r.grip(SWOFTY_SURFACE_GRASS) == 1, "clear drops them all");
}

static void test_session()
{
    auto rules = [](const char *mode, const char *shared = "") { return tc::session_rules(mode, shared); };
    for (const char *mode : {"grand_prix", "split_screen", "driver_career", "my_team", "story"})
        expect(rules(mode).open && rules(mode).grip, std::string(mode) + ": every part");
    for (const char *mode : {"time_trial", "f1_world", "a_new_mode"})
        expect(rules(mode).open && !rules(mode).grip, std::string(mode) + ": the grip stays the game's");
    expect(!rules("grand_prix", "this game is in a room").open && !rules("grand_prix", "this game is in a room").grip,
           "a shared session: no part");

    const std::string snow = "eaid://vfx_package/rain/materials/snowfall_storm.material";
    auto ask = [&](tc::Conditions &c) {
        c.requests.grip("a", SWOFTY_SURFACE_TARMAC, 0.5f);
        c.requests.material("a", 0, 3, snow);
    };
    auto stock = [](const tc::Conditions &c) { return c.grip(SWOFTY_SURFACE_TARMAC) == 1 && c.material(0, 3).empty(); };
    tc::Conditions c;
    expect(!c.open(SWOFTY_TRACK_PART_RAIN_MATERIALS) && !c.open(SWOFTY_TRACK_PART_SURFACE_GRIP), "no session: no part");
    c.load(rules("grand_prix"));
    ask(c);
    expect(close(c.grip(SWOFTY_SURFACE_TARMAC), 0.5f) && c.material(0, 3) == snow, "a Grand Prix: every request applies");
    c.load(rules("grand_prix", "an online career"));
    expect(stock(c) && c.requests.empty(), "a shared session right after it, no unload seen: nothing is left");
    ask(c);
    expect(stock(c) && !c.open(SWOFTY_TRACK_PART_RAIN_MATERIALS), "and nothing applies in it");
    for (const char *mode : {"time_trial", "f1_world"}) {
        c.load(rules("grand_prix"));
        ask(c);
        c.load(rules(mode));
        expect(stock(c), std::string(mode) + " right after a Grand Prix: nothing is left");
        ask(c);
        expect(!c.open(SWOFTY_TRACK_PART_SURFACE_GRIP) && c.grip(SWOFTY_SURFACE_TARMAC) == 1,
               std::string(mode) + ": a grip scale is refused and the scale is 1");
        expect(c.open(SWOFTY_TRACK_PART_RAIN_MATERIALS) && c.material(0, 3) == snow,
               std::string(mode) + ": the rain materials can still change");
    }
    c.unload();
    expect(stock(c) && !c.open(SWOFTY_TRACK_PART_RAIN_MATERIALS), "an unload: nothing is left");
}

static std::string g_call;
static int g_answer;

static int note(const std::string &s)
{
    g_call = s;
    return g_answer;
}

static void test_sdk()
{
    expect(sdk::use("me", {sdk::Part::rain_materials}) == sdk::Result::unavailable &&
               sdk::state(sdk::Part::rain_materials) == sdk::Result::unavailable,
           "without a core every call is unavailable");
    static constexpr SwoftyTrackOps ops{
        SWOFTY_TRACK_OPS_VERSION,
        [] { return 1; },
        [](uint32_t p) { return note("state " + std::to_string(p)); },
        [](const char *o, uint32_t m) { return note(std::string(o) + " use " + std::to_string(m)); },
        [](const char *o, uint32_t l, uint32_t k, const char *n) {
            return note(std::string(o) + " rain " + std::to_string(l) + std::to_string(k) + " " + n);
        },
        [](const char *o, uint32_t s, float v) {
            return note(std::string(o) + " grip " + std::to_string(s) + " " + std::to_string(int(v * 100)));
        },
        [](const char *o) { return note(std::string(o) + " reset"); }};
    sdk::set_table(&ops);
    expect(sdk::use("me", {sdk::Part::rain_materials, sdk::Part::surface_grip}) == sdk::Result::ok && g_call == "me use 3",
           "use passes the parts as a mask");
    expect(sdk::set_rain_material("me", sdk::RainLayer::mid_range, sdk::RainKind::heavy_rain, "x") == sdk::Result::ok &&
               g_call == "me rain 12 x",
           "a rain material passes layer, kind and name");
    expect(sdk::set_grip("me", sdk::Surface::grass, 0.5f) == sdk::Result::ok && g_call == "me grip 7 50",
           "a grip scale passes its surface");
    expect(sdk::reset("me") == sdk::Result::ok && g_call == "me reset", "reset passes the owner");
    g_answer = SWOFTY_ASSET_LATE;
    expect(sdk::state(sdk::Part::rain_materials) == sdk::Result::late && g_call == "state 0", "late is passed on");
    g_answer = SWOFTY_ASSET_INVALID;
    expect(sdk::set_grip("me", sdk::Surface::ridged, 9) == sdk::Result::invalid, "invalid is passed on");
    sdk::set_table(nullptr);
}

int main()
{
    test_grip();
    test_materials();
    test_reset();
    test_session();
    test_sdk();
    printf("%s\n", fails ? "track_conditions: FAILED" : "track_conditions: all passed");
    return fails ? 1 : 0;
}
