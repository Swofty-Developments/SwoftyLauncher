#pragma once

#include <array>
#include <string>
#include <string_view>

namespace runtime::ai_donor_uri {

inline constexpr std::string_view PREFIX = "eaid://environment_package/tracks/";
inline constexpr std::string_view GT3_AI = "/ai/swy_gt3_vehicle_package/";
inline constexpr std::string_view STOCK_AI = "/ai/f1_2026_vehicle_package/";
inline constexpr std::string_view DB_PATH = "environment_package/tracks/<track_name>";
inline constexpr std::string_view BAKED_TRACK_KEY = "swofty.gt3.track_ai.";
inline constexpr std::array SUFFIXES{
    std::string_view("acpd"),
    std::string_view("brakelinesettings"),
    std::string_view("brpd"),
    std::string_view("copd"),
    std::string_view("crpd"),
    std::string_view("ers_boost_data"),
    std::string_view("ers_use_granular"),
    std::string_view("fuel_burn_granular"),
    std::string_view("thmd"),
    std::string_view("thpd"),
    std::string_view("tyre_wear"),
    std::string_view("vp_chars"),
    std::string_view("vp_times"),
};

struct Uri {
    std::string_view track, asset, filename, suffix;
};

inline bool token(std::string_view text)
{
    if (text.empty())
        return false;
    for (char c : text)
        if (!(c >= 'a' && c <= 'z') && !(c >= '0' && c <= '9') && c != '_')
            return false;
    return true;
}

inline Uri parse(std::string_view text)
{
    if (!text.starts_with(PREFIX))
        return {};
    text.remove_prefix(PREFIX.size());
    auto end_track = text.find('/');
    if (end_track == text.npos)
        return {};
    auto track = text.substr(0, end_track);
    text.remove_prefix(end_track);
    if (!token(track) || !text.starts_with(GT3_AI))
        return {};
    text.remove_prefix(GT3_AI.size());
    auto end_asset = text.find('/');
    if (end_asset == text.npos)
        return {};
    auto asset = text.substr(0, end_asset);
    if (!token(asset) || (asset != "fom_car" && (!asset.starts_with("g3_") || asset.size() != 8)))
        return {};
    text.remove_prefix(end_asset + 1);
    auto dot = text.find('.');
    if (dot == text.npos)
        return {};
    auto filename = text.substr(0, dot), suffix = text.substr(dot + 1);
    if (!token(filename))
        return {};
    for (auto allowed : SUFFIXES)
        if (allowed == suffix)
            return {track, asset, filename, suffix};
    return {};
}

inline std::string redirect(const Uri &uri, std::string_view donor, std::string_view track_path,
                            std::string_view performance_path, std::string_view performance_name)
{
    if (uri.asset.empty() || donor.size() != uri.asset.size() || donor != performance_name ||
        (donor != "mercedes" && donor != "williams" && donor != "fom_car") ||
        (uri.filename != uri.asset && uri.filename != donor))
        return {};
    std::string expected(DB_PATH);
    expected.append(STOCK_AI).append(donor).append("/");
    if (track_path != expected || performance_path != expected)
        return {};
    return std::string(PREFIX).append(uri.track).append(STOCK_AI).append(donor).append("/").append(donor).append(".").append(
        uri.suffix);
}

inline std::string baked_track_key(const Uri &uri)
{
    // GT3 packs do not bake the optional throttle mode table.
    if (uri.asset.empty() || uri.suffix == "thmd")
        return {};
    return std::string(BAKED_TRACK_KEY).append(uri.track);
}

inline std::string baked_resource(const Uri &uri)
{
    return std::string(PREFIX)
        .append(uri.track)
        .append(GT3_AI)
        .append(uri.asset)
        .append("/")
        .append(uri.asset)
        .append(".")
        .append(uri.suffix);
}

}
