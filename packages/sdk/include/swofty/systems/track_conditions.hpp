// SPDX-License-Identifier: MIT
#pragma once
#include <atomic>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <swofty_api.h>

#if defined(_WIN32)
#include <windows.h>
#endif

// Track conditions: what the rain is drawn with and how much grip each kind of
// surface gives, for the running session (swofty_api.h, SwoftyTrackOps). Ask
// for the parts with use() in SWOFTY_ON_LOAD, then make requests once a session
// loads; the core drops them as it unloads, and anything left as the next one
// loads. owner is the addon's id. Every call is safe from any thread.
// Experimental.

namespace swofty::track_conditions {

enum class Result { ok, late, unavailable, invalid };

enum class Part : uint32_t {
  rain_materials = SWOFTY_TRACK_PART_RAIN_MATERIALS,
  surface_grip = SWOFTY_TRACK_PART_SURFACE_GRIP
};

enum class RainLayer : uint32_t {
  near_range = SWOFTY_RAIN_LAYER_NEAR,
  mid_range = SWOFTY_RAIN_LAYER_MID
};

enum class RainKind : uint32_t {
  dry = SWOFTY_RAIN_KIND_DRY,
  intermediate_wet = SWOFTY_RAIN_KIND_INTERMEDIATE_WET,
  heavy_rain = SWOFTY_RAIN_KIND_HEAVY_RAIN,
  storm = SWOFTY_RAIN_KIND_STORM
};

enum class Surface : uint32_t {
  tarmac = SWOFTY_SURFACE_TARMAC,
  rumble_strip = SWOFTY_SURFACE_RUMBLE_STRIP,
  concrete = SWOFTY_SURFACE_CONCRETE,
  rock = SWOFTY_SURFACE_ROCK,
  gravel = SWOFTY_SURFACE_GRAVEL,
  mud = SWOFTY_SURFACE_MUD,
  sand = SWOFTY_SURFACE_SAND,
  grass = SWOFTY_SURFACE_GRASS,
  water = SWOFTY_SURFACE_WATER,
  cobblestone = SWOFTY_SURFACE_COBBLESTONE,
  metal = SWOFTY_SURFACE_METAL,
  ridged = SWOFTY_SURFACE_RIDGED
};

namespace detail {

inline std::atomic<const SwoftyTrackOps *> &override_table() {
  static std::atomic<const SwoftyTrackOps *> t{nullptr};
  return t;
}

inline const SwoftyTrackOps *table() {
  if (auto t = override_table().load())
    return t;
#if defined(_WIN32)
  static std::atomic<const SwoftyTrackOps *> found{nullptr};
  if (auto t = found.load())
    return t;
  HMODULE core = GetModuleHandleW(L"swofty_core.dll");
  auto get = core ? reinterpret_cast<SwoftyCoreTrackOpsFn>(
                        GetProcAddress(core, "SwoftyCoreTrackOps"))
                  : nullptr;
  const SwoftyTrackOps *t = get ? get() : nullptr;
  found = t;
  return t;
#else
  return nullptr;
#endif
}

constexpr Result result(int r) {
  switch (r) {
  case SWOFTY_ASSET_OK:
    return Result::ok;
  case SWOFTY_ASSET_LATE:
    return Result::late;
  case SWOFTY_ASSET_INVALID:
    return Result::invalid;
  default:
    return Result::unavailable;
  }
}

} // namespace detail

inline void set_table(const SwoftyTrackOps *t) { detail::override_table() = t; }

// Asks for the parts the addon will use, in SWOFTY_ON_LOAD. The game is hooked
// only for parts an addon asked for. Result::unavailable on a core without
// track conditions.
inline Result use(std::string_view owner, std::initializer_list<Part> parts) {
  auto t = detail::table();
  if (!t)
    return Result::unavailable;
  uint32_t mask = 0;
  for (Part p : parts)
    mask |= 1u << uint32_t(p);
  return detail::result(t->use(std::string(owner).c_str(), mask));
}

// Result::ok when requests are taken now, Result::late when the part is on but
// no session it may change is running (none loaded, a shared one, or, for the
// grip, Time Trial or an F1 World event), and
// Result::unavailable when nobody asked for it or this game build is not known.
inline Result state(Part p) {
  auto t = detail::table();
  return t ? detail::result(t->state(uint32_t(p))) : Result::unavailable;
}

// The material the rain is drawn with, by its full resource name
// ("eaid://.../x.material"); an empty name withdraws it. The addon ships the
// material in an archive the game has loaded.
inline Result set_rain_material(std::string_view owner, RainLayer layer,
                                RainKind kind, std::string_view material) {
  auto t = detail::table();
  return t ? detail::result(t->rain_material(
                 std::string(owner).c_str(), uint32_t(layer), uint32_t(kind),
                 std::string(material).c_str()))
           : Result::unavailable;
}

// Multiplies the grip every car's tyres get from a kind of surface, 0.1 to 2; 1
// is the game's. Result::late in Time Trial and F1 World events, where the grip
// stays the game's.
inline Result set_grip(std::string_view owner, Surface surface, float scale) {
  auto t = detail::table();
  return t ? detail::result(t->surface_grip(std::string(owner).c_str(),
                                            uint32_t(surface), scale))
           : Result::unavailable;
}

// Withdraws everything the owner asked for.
inline Result reset(std::string_view owner) {
  auto t = detail::table();
  return t ? detail::result(t->reset(std::string(owner).c_str()))
           : Result::unavailable;
}

} // namespace swofty::track_conditions
