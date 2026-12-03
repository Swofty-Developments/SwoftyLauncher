#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>

// An adopted team's identity in the My Team setup (identity.cpp), apart from the game so the host test can run it.
// Colours: the setup record holds three colour triples, each primary, secondary, tertiary as R, G, B, A bytes; the
// team colour editor writes the team triple at +0x14 (and the livery triple at +0x2c when the livery follows the team),
// its second slot the livery triple at +0x2c, and the team wear triple sits between them at +0x20
// (Career_MyTeamColour_ApplyEditedColour 0x14225d7a0, InitDefault 0x142268640 fills all three from
// entrants.teams.default_my_team_colours). The game database keeps a team's colours as signed 0xAABBGGRR integers
// (ferrari_26 primary 0xff2d00e8 is #E8002D), so an integer's little-endian bytes are the record's R, G, B, A.
// Badge: the render badge asks its texture loader for the emblem ("customisation.cstm_badge_large.emblem" + the
// emblem's name) and the emblem's style mask ("...emblem_style" + "<emblem>_style_<style>" or "emblem_style_blank");
// for an adopted team the emblem layer shows the team's logo slice instead and the style mask is the blank one.
namespace career::my_team::identity_logic {

inline constexpr uintptr_t REC_TEAM_COLOURS = 0x14, REC_WEAR_COLOURS = 0x20, REC_LIVERY_COLOURS = 0x2c, REC_COLOURS_END = 0x38;

inline uint32_t rgba(int64_t abgr) { return uint32_t(abgr); }

struct Colours {
    int64_t team[3] = {};
    int64_t wear[3] = {};
    bool wear_valid = false;
};

inline void seed(uint8_t *rec, const Colours &c)
{
    for (int i = 0; i < 3; i++) {
        uint32_t t = rgba(c.team[i]), w = rgba(c.wear_valid ? c.wear[i] : c.team[i]);
        std::memcpy(rec + REC_TEAM_COLOURS + 4 * i, &t, sizeof t);
        std::memcpy(rec + REC_WEAR_COLOURS + 4 * i, &w, sizeof w);
        std::memcpy(rec + REC_LIVERY_COLOURS + 4 * i, &t, sizeof t);
    }
}

inline constexpr std::string_view EMBLEM = "customisation.cstm_badge_large.emblem",
                                  EMBLEM_STYLE = "customisation.cstm_badge_large.emblem_style",
                                  BLANK_STYLE = "emblem_style_blank";

inline std::string logo(const std::string &label) { return "#overrides.teams.driver_select_team_logos." + label; }

enum class Swap { none, logo, blank_style };

inline Swap swap(std::string_view atlas, bool adopted)
{
    if (!adopted)
        return Swap::none;
    if (atlas == EMBLEM)
        return Swap::logo;
    if (atlas == EMBLEM_STYLE)
        return Swap::blank_style;
    return Swap::none;
}

}
