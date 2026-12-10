#include "core/guards/guard.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include "core/guards/garage/garage_slots_logic.hpp"
#include "core/boxes/era/time_trial.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

// Garage slot guard (re/db/globals.tsv site_Sess_GarageSlots_GarageLoad, site_Sess_GarageSlots_Done).
//
// Sess_Assign_GarageSlotsByPreference(registry, team_entrants, garage_index, garages, out) reads the team's garage as
// [[garages + 8] + garage_index * 8] with no bound. Sess_Assign_GarageSlotsByTeamOrder passes the team's position in
// the team order list as the index and never compares it with the garage count on that path, so a box with more
// teams than the track world has garages (F1 2010's 12 teams at a 10 garage community world) reads past the garage
// vector and Sess_Set_GarageSlotEntrant faults on the stray pointer (Sess_Assign_GarageSlotsByPreference+0x471).
//
// At site_Sess_GarageSlots_GarageLoad (r12 = garages, [rsp + 0x58] = the garage index) the guard compares the index
// with the vector's length. A team past it leaves the function through its own early exit, so the team gets no
// garage slot, the same as a team the game's unlisted-team loop finds no free garage for. Its cars still race; the
// crew and pit box guards already handle a car without a garage.
//
// SWOFTY_GARAGE_SLOT_GUARD=0 turns it off.

namespace {

namespace mem = swofty::mem;
namespace gs = runtime::garage_slots;

constexpr const char *MIXIN = "swofty_core.dll (garage slot guard)";
constexpr const char *LOAD = "site_Sess_GarageSlots_GarageLoad";
constexpr const char *DONE = "site_Sess_GarageSlots_Done";
constexpr const char *ASSIGN = "Sess_Assign_GarageSlotsByTeamOrder";
constexpr const char *TT_MIXIN = "swofty_core.dll (GT3 Time Trial garage)";
constexpr const char *PROBE_MIXIN = "swofty_core.dll (garage lighting probe guard)";
constexpr const char *PROBE_SLOT = "site_Game_TrackRecord_LoadGarageProbe";
constexpr const char *NO_PROBE = "site_Game_TrackRecord_NoGarageProbe";

uintptr_t done = 0;
uintptr_t no_probe = 0;
gs::Seen seen;
std::atomic<uint64_t> tt_player{};
using Assign = void(void *, void *, void *, void *, void *);
Assign *orig_assign = nullptr;

template <class T> struct GameVector {
    void *allocator;
    T *begin;
    T *end;
    size_t capacity;
};

// Sess_Assign_GarageSlotsByClass builds two temporary vectors for its call: entrant pointers and packed team keys.
// AssignByTeamOrder reads them synchronously. Narrow this one call so ghosts keep their session entries and the
// actual player receives the first logical garage, regardless of the team's position in the picker roster.
void assign(void *out, void *entrants, void *garages, void *order, void *fixed)
{
    const uint64_t player = tt_player.load(std::memory_order_acquire);
    if (!player)
        return orig_assign(out, entrants, garages, order, fixed);
    auto keep_stock = [&](const char *why) {
        swofty::log("[garage] Time Trial: could not narrow garage assignment (%s)", why);
        orig_assign(out, entrants, garages, order, fixed);
    };

    GameVector<const uint8_t *> in{};
    GameVector<uint32_t> teams{};
    GameVector<void *> bays{}, assignments{};
    if (!mem::read(reinterpret_cast<uintptr_t>(entrants), in) ||
        !mem::read(reinterpret_cast<uintptr_t>(order), teams) ||
        !mem::read(reinterpret_cast<uintptr_t>(garages), bays) ||
        !mem::read(reinterpret_cast<uintptr_t>(out), assignments))
        return keep_stock("an assignment vector is unreadable");
    if (assignments.begin != assignments.end)
        return keep_stock("fixed assignments are already present");
    uint64_t bay_count = 0;
    void *first_bay = nullptr;
    if (!gs::count_of(reinterpret_cast<uintptr_t>(bays.begin), reinterpret_cast<uintptr_t>(bays.end), &bay_count) ||
        !bay_count || !mem::read(reinterpret_cast<uintptr_t>(bays.begin), first_bay) || !first_bay)
        return keep_stock("the first garage is unavailable");

    uint64_t count = 0;
    const auto begin = reinterpret_cast<uintptr_t>(in.begin), end = reinterpret_cast<uintptr_t>(in.end);
    if (!gs::count_of(begin, end, &count) || !count || count > 64 ||
        !mem::readable(in.begin, size_t(count) * sizeof(*in.begin)))
        return keep_stock("the eligible entrant range is invalid");

    const uint32_t selected_team = uint32_t(player >> 32), selected_vehicle = uint32_t(player);
    // The game's team and vehicle keys compare kind (low byte) and stat id (high word).
    constexpr uint32_t IDENTITY = 0xffff00ff;
    constexpr size_t TEAM_REF = 0x58, VEHICLE_REF = 0x5c;
    const uint8_t *human = nullptr;
    uint32_t human_team = 0;
    for (uint64_t i = 0; i < count; ++i) {
        const uint8_t *r = in.begin[i];
        if (!r || !mem::readable(r, runtime::era::ENTRANT_RECORD))
            continue;
        uint32_t team = 0, vehicle = 0;
        std::memcpy(&team, r + TEAM_REF, sizeof team);
        std::memcpy(&vehicle, r + VEHICLE_REF, sizeof vehicle);
        if (!(r[runtime::era::ENTRANT_HUMAN_BYTE] & runtime::era::ENTRANT_HUMAN) ||
            ((team ^ selected_team) & IDENTITY) || ((vehicle ^ selected_vehicle) & IDENTITY))
            continue;
        if (human)
            return keep_stock("more than one human entrant matches the selected team and car");
        human = r;
        human_team = team;
    }
    if (!human) {
        swofty::log("[garage] Time Trial: no human entrant with selected team %08x and vehicle %08x among %llu candidates",
                    selected_team, selected_vehicle, (unsigned long long)count);
        return orig_assign(out, entrants, garages, order, fixed);
    }
    // The game's vector capacity is an element count (+0x18). The callee only reads begin and end for both inputs.
    GameVector<const uint8_t *> player_only{in.allocator, &human, &human + 1, 1};
    GameVector<uint32_t> player_team{teams.allocator, &human_team, &human_team + 1, 1};
    orig_assign(out, &player_only, garages, &player_team, fixed);

    // Sess_Assign_GarageSlotsByPreference appends a 0x98-byte copy with the garage pointer and seat.
    constexpr size_t ASSIGNMENT_SIZE = 0x98, ASSIGNMENT_GARAGE = 0x88, ASSIGNMENT_SEAT = 0x90;
    void *assigned_bay = nullptr;
    uint8_t seat = 0xff;
    if (mem::read(reinterpret_cast<uintptr_t>(out), assignments)) {
        const auto row = reinterpret_cast<uintptr_t>(assignments.begin);
        if (row && reinterpret_cast<uintptr_t>(assignments.end) == row + ASSIGNMENT_SIZE) {
            mem::read(row + ASSIGNMENT_GARAGE, assigned_bay);
            mem::read(row + ASSIGNMENT_SEAT, seat);
        }
    }
    if (assigned_bay == first_bay && seat < 2)
        swofty::log("[garage] Time Trial: assigned selected human team %08x and vehicle %08x to garage 0 seat %u",
                    human_team, selected_vehicle, unsigned(seat));
    else
        swofty::log("[garage] Time Trial: selected human team %08x and vehicle %08x did not receive a garage 0 seat",
                    human_team, selected_vehicle);
}

void garage_load(SwoftyContext *c)
{
    uint64_t index = 0, begin = 0, end = 0, count = 0;
    bool known = mem::read(c->rsp + gs::FRAME_INDEX, index) && gs::user_pointer(c->r12) &&
                 mem::read(c->r12 + gs::VEC_BEGIN, begin) && mem::read(c->r12 + gs::VEC_END, end) &&
                 gs::count_of(begin, end, &count);
    if (known && gs::has_garage(index, count))
        return;
    if (!known)
        count = 0;
    if (seen.first(count))
        swofty::log("[garage] slots: a team at position %llu of the team order has no garage, the world has %llu; "
                    "teams past the garage count get no garage slot, their cars still race",
                    (unsigned long long)index, (unsigned long long)count);
    c->rip = done;
}

// The chosen probe set is a separate vector from the world's logical garages. Suzuka
// exposes 12 entries and the 13th GT3 garage has no corresponding baked probe.
void garage_probe(SwoftyContext *c)
{
    uint64_t end = 0, count = 0;
    const uint64_t begin = c->rcx, requested = c->rax;
    auto read_probe_name = [begin](uint64_t index, uintptr_t &name) {
        uintptr_t row = 0;
        return mem::read(begin + index * sizeof(uintptr_t), row) && gs::user_pointer(row) &&
               mem::read(row + 0x10, name);
    };
    if (mem::read(c->r15 + 0x30, end) && gs::count_of(begin, end, &count) && count <= 128) {
        uintptr_t name = 0;
        if (requested < count && read_probe_name(requested, name) && (!name || gs::user_pointer(name)))
            return;
        if (count) {
            for (uint64_t index = 0; index < count; ++index) {
                if (!read_probe_name(index, name) || !gs::user_pointer(name))
                    continue;
                c->rax = index;
                swofty::log("[garage] lighting probe %llu unavailable in a %llu-entry set; using probe %llu",
                            (unsigned long long)requested, (unsigned long long)count, (unsigned long long)index);
                return;
            }
        }
    }
    c->rip = no_probe;
    swofty::log("[garage] lighting probe %llu has no available fallback", (unsigned long long)requested);
}

namespace guards = swofty_core::guards;

guards::SiteGuard guard{guards::CoreSetId::garage_slots,
                        {
                            .set = MIXIN,
                            .name = "[garage] slot guard",
                            .env = "SWOFTY_GARAGE_SLOT_GUARD",
                            .keeps = {{DONE, &done}},
                            .needs = {LOAD, DONE},
                            .mixins = {{LOAD, SWOFTY_MIXIN_SITE, 100, (void *)&garage_load, nullptr}},
                            .armed = "a team past the world's garage count gets no garage slot",
                            .parts = {{
                                          .set = TT_MIXIN,
                                          .name = "[garage] GT3 Time Trial",
                                          .needs = {ASSIGN},
                                          .mixins = {{ASSIGN, SWOFTY_MIXIN_WRAP, 100, (void *)&assign, (void **)&orig_assign}},
                                          .armed = "assigns the selected human to the first GT3 garage",
                                      },
                                      {
                                          .set = PROBE_MIXIN,
                                          .name = "[garage] lighting probes",
                                          .keeps = {{NO_PROBE, &no_probe}},
                                          .needs = {PROBE_SLOT, NO_PROBE},
                                          .mixins = {{PROBE_SLOT, SWOFTY_MIXIN_SITE, 100, (void *)&garage_probe, nullptr}},
                                          .armed = "uses a valid baked probe when a logical garage exceeds the probe set",
                                      }},
                        }};

}

void runtime::garage_slots::set_time_trial_player(uint32_t team, uint32_t vehicle)
{
    tt_player.store((uint64_t(team) << 32) | vehicle, std::memory_order_release);
}
