#pragma once

#include <swofty_api.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

// What addons asked of the track conditions (track_conditions.cpp, docs/std/systems/track-conditions.md) and how their
// requests combine: the product of the grip scales, the newest rain material.
namespace swofty_core::weather::track_conditions {

inline constexpr uint32_t PARTS = SWOFTY_TRACK_PART_COUNT;
inline constexpr uint32_t ALL_PARTS = (1u << PARTS) - 1;
inline constexpr uint32_t SURFACES = SWOFTY_SURFACE_COUNT;
inline constexpr uint32_t LAYERS = SWOFTY_RAIN_LAYER_COUNT;
inline constexpr uint32_t KINDS = SWOFTY_RAIN_KIND_COUNT;
inline constexpr float GRIP_MIN = 0.1f, GRIP_MAX = 2.0f;
inline constexpr size_t NAME_MAX_LENGTH = 200;

// The game's own rain material names, in the order of the rain system's two tables.
inline std::string stock_material(uint32_t layer, uint32_t kind)
{
    static constexpr const char *KIND[KINDS] = {"dry", "intermediate_wet", "heavy_rain", "storm"};
    return std::string("eaid://vfx_package/rain/materials/rainfall_") + KIND[kind] +
           (layer == SWOFTY_RAIN_LAYER_MID ? "_mid" : "") + ".material";
}

inline bool material_name(std::string_view name)
{
    return name.size() <= NAME_MAX_LENGTH && name.starts_with("eaid://") && name.ends_with(".material") &&
           name.find_first_of(" \\\"'\t\r\n") == std::string_view::npos;
}

// What one session may be given. shared: why it is a shared one (weather::shared_session), "" when it is not.
// Grip stays the game's where laps or results are compared with other players', so it is limited to the modes named here.
struct SessionRules {
    bool open = false, grip = false;
};
inline SessionRules session_rules(std::string_view mode, std::string_view shared)
{
    if (!shared.empty())
        return {};
    for (std::string_view own : {"grand_prix", "split_screen", "driver_career", "my_team", "story"})
        if (mode == own)
            return {true, true};
    return {true, false};
}
inline bool part_open(const SessionRules &rules, uint32_t part)
{
    return part == SWOFTY_TRACK_PART_SURFACE_GRIP ? rules.open && rules.grip : rules.open;
}

// The requests of every addon. Not locked: the caller holds its own lock.
class Requests {
public:
    int grip(std::string_view owner, uint32_t surface, float scale)
    {
        if (owner.empty() || surface >= SURFACES || !std::isfinite(scale) || scale < GRIP_MIN || scale > GRIP_MAX)
            return SWOFTY_ASSET_INVALID;
        of(owner).grip[surface] = scale;
        return SWOFTY_ASSET_OK;
    }

    // An empty name withdraws the owner's material.
    int material(std::string_view owner, uint32_t layer, uint32_t kind, std::string_view name)
    {
        if (owner.empty() || layer >= LAYERS || kind >= KINDS || (!name.empty() && !material_name(name)))
            return SWOFTY_ASSET_INVALID;
        Material &m = of(owner).materials[layer][kind];
        if (m.name != name)
            m = {std::string(name), name.empty() ? 0 : ++sequence_};
        return SWOFTY_ASSET_OK;
    }

    void reset(std::string_view owner)
    {
        std::erase_if(owners_, [&](const Owner &o) { return o.id == owner; });
    }
    void clear() { owners_.clear(); }
    bool empty() const { return owners_.empty(); }

    float grip(uint32_t surface) const
    {
        float v = 1;
        for (const Owner &o : owners_)
            v *= o.grip[surface];
        return std::clamp(v, GRIP_MIN, GRIP_MAX);
    }

    // "" for the game's own.
    std::string material(uint32_t layer, uint32_t kind) const
    {
        const Material *best = nullptr;
        for (const Owner &o : owners_)
            if (const Material &m = o.materials[layer][kind]; !m.name.empty() && (!best || m.sequence > best->sequence))
                best = &m;
        return best ? best->name : std::string();
    }

private:
    struct Material {
        std::string name;
        uint64_t sequence = 0;
    };
    struct Owner {
        std::string id;
        std::array<float, SURFACES> grip;
        std::array<std::array<Material, KINDS>, LAYERS> materials;
    };

    Owner &of(std::string_view id)
    {
        for (Owner &o : owners_)
            if (o.id == id)
                return o;
        Owner o{std::string(id), {}, {}};
        o.grip.fill(1);
        owners_.push_back(std::move(o));
        return owners_.back();
    }

    std::vector<Owner> owners_;
    uint64_t sequence_ = 0;
};

// The requests together with the session they are for: what applies right now. Not locked either.
class Conditions {
public:
    // A session loads: nothing of an earlier one is kept, whether or not its unload was seen.
    void load(const SessionRules &rules)
    {
        requests.clear();
        rules_ = rules;
    }
    void unload() { load({}); }

    bool open(uint32_t part) const { return part_open(rules_, part); }
    float grip(uint32_t surface) const { return open(SWOFTY_TRACK_PART_SURFACE_GRIP) ? requests.grip(surface) : 1; }
    std::string material(uint32_t layer, uint32_t kind) const
    {
        return open(SWOFTY_TRACK_PART_RAIN_MATERIALS) ? requests.material(layer, kind) : std::string();
    }

    Requests requests;

private:
    SessionRules rules_;
};

// A grip factor the game answered for one wheel; one that is not a sane factor is left alone.
inline float scale_grip(float game, float scale) { return std::isfinite(game) && game > 0 && game < 4 ? game * scale : game; }

}
