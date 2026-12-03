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
// Badge: Game_RenderBadgeViewModel_SetupBadgeData (0x141d77e70) finds the career's badge record with
// Ent_Get_Badge_Thunk([vm+0x308], &stat) (0x14246d820: kind = the key's low byte (< 3), index = its high 16 bits, list
// [entrants+0x3b8+kind*0x10] with begin +8, end +0x10, 16-byte entries holding the record at +8; the record keeps its
// key at +0x160) and hands the record's emblem colours (+0xc0, +0xc4, +0xc8) and background colours (+0x118, +0x11c,
// +0x120) to the badge's layers, as R, G, B, A bytes like the setup record (the stock emblem red reads ff5447ef). For an
// adopted team the background takes the team's three colours and the emblem the secondary, tertiary and primary: the
// emblem's first colour is its larger half and its second the other half, which would vanish into a primary background.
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

inline constexpr uintptr_t VM_ENTRANTS = 0x308, ENTRANTS_BADGES = 0x3b8, BADGE_LIST_STRIDE = 0x10, BADGE_ENTRY = 0x10,
                           BADGE_EMBLEM_COLOURS = 0xc0, BADGE_BG_COLOURS = 0x118, BADGE_KEY = 0x160, BADGE_RECORD_END = 0x164;

struct BadgeSlot {
    uint32_t kind = 0, index = 0;
    bool valid = false;
};

inline BadgeSlot badge_slot(uint32_t stat)
{
    BadgeSlot s;
    s.kind = stat & 0xffu;
    s.index = stat >> 16;
    s.valid = s.kind < 3 && s.index != 0x3fffu;
    return s;
}

struct BadgeColours {
    uint32_t bg[3] = {};
    uint32_t emblem[3] = {};
};

inline BadgeColours badge_colours(const Colours &c)
{
    BadgeColours b;
    for (int i = 0; i < 3; i++)
        b.bg[i] = rgba(c.team[i]);
    b.emblem[0] = rgba(c.team[1]);
    b.emblem[1] = rgba(c.team[2]);
    b.emblem[2] = rgba(c.team[0]);
    return b;
}

}
