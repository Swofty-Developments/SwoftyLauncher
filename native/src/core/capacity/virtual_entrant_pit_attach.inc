// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Virtual session entrant pit steps (virtual_entrant_pit_logic.hpp). In
// Game_VirtualSessionEntrant_SetNumPartialLapsAccordingToProgress each pit lane step loads the entrant's id (+0xb24) and
// bounds it to 26 (`cmp id, 0x1a; ja`):
//   0x142f74400: the car state read [[[entrant + 8] + 0x48] + 0x68 + id * 0x10], whose status (+4) 1, 2 or 0xe picks
//     the in-pit, leaving and placing branches; past 26 it goes on to the next entrant (0x142f74177).
//   0x142f74d15 and 0x142f75993: Game_PitLane_EnterLimitZone(pit, id) when the inline local peer check passes (the
//     body of Game_Session_IsVehicleOwnedByLocalPeer for ids up to 31 on [pit + 0x278]).
//   0x142f75ad5: Game_PitLane_ExitLimitZone(pit, id), after the unbounded Game_PitLane_VehicleExiting.
// Each hook sits on the id load. An id up to 26 runs the game's code. An id from 27 up to VEHICLES - 1 reads its car
// state from the pit system plan's appended pairs and enters the status branches as the game does, asks the game's
// Game_Session_IsVehicleOwnedByLocalPeer (which answers for ids past 31 from the session's network mode) before
// entering the limit zone, and calls ExitLimitZone. A car state the pair extension does not hold sends the entrant on
// as the bound did.
//
// SWOFTY_CAP_VIRTUAL_ENTRANT_PIT=1 turns it on (off by default), on the exact Steam 1.0.145 image, once the pit system
// and pit manager plans applied.
namespace virtual_entrant_pit_attach {

namespace ve = cap::virtual_entrant_pit;

constexpr const char *NAME = "virtual entrant pit steps";

constexpr uint8_t STATUS_ID[] = {0x0f, 0xb6, 0x97, 0x24, 0x0b, 0x00, 0x00};
constexpr uint8_t STATUS_READ[] = {0x48, 0x83, 0xfa, 0x1a, 0x4c, 0x8d, 0x2d, 0x66, 0x0a, 0xcf, 0x03, 0x0f, 0x87,
                                   0x5f, 0xfd, 0xff, 0xff, 0x48, 0x8b, 0x4f, 0x08, 0x4c, 0x8b, 0x41, 0x48, 0x49,
                                   0x89, 0xd1, 0x49, 0xc1, 0xe1, 0x04, 0x4f, 0x8b, 0x44, 0x08, 0x68};
constexpr uint8_t STATUS_USE[] = {0x41, 0x8b, 0x68, 0x04};
constexpr uint8_t NEXT_ENTRANT[] = {0x48, 0x81, 0xc7, 0xa0, 0x0b, 0x00, 0x00};
constexpr uint8_t ENTER_ID[] = {0x44, 0x0f, 0xb6, 0xa7, 0x24, 0x0b, 0x00, 0x00};
constexpr uint8_t ENTER_A[] = {
    0x49, 0x83, 0xfc, 0x1a, 0x77, 0x5b, 0x48, 0x8b, 0x47, 0x08, 0x4c, 0x8b, 0x68, 0x48, 0x49, 0x8b, 0x85, 0x78, 0x02, 0x00,
    0x00, 0x48, 0x8b, 0x40, 0x30, 0x48, 0x8b, 0x80, 0x88, 0x00, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x3c, 0x48, 0x8b, 0x80,
    0x60, 0x02, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x30, 0x48, 0x8b, 0x80, 0x88, 0x0f, 0x00, 0x00, 0x42, 0x0f, 0xb6, 0x9c,
    0x60, 0x01, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x40, 0x40, 0x48, 0x8b, 0x88, 0xd8, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x01, 0xff,
    0x50, 0x18, 0x38, 0xc3, 0x75, 0x0b, 0x4c, 0x89, 0xe9, 0x44, 0x89, 0xe2, 0xe8, 0x52, 0xdb, 0x55, 0x00};
constexpr uint8_t ENTER_B[] = {
    0x49, 0x83, 0xfc, 0x1a, 0x77, 0x60, 0x48, 0x8b, 0x47, 0x08, 0x4c, 0x8b, 0x68, 0x48, 0x49, 0x8b, 0x85, 0x78, 0x02, 0x00, 0x00,
    0x48, 0x8b, 0x40, 0x30, 0x48, 0x8b, 0x80, 0x88, 0x00, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x41, 0x48, 0x8b, 0x80, 0x60, 0x02,
    0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x35, 0x48, 0x8b, 0x80, 0x88, 0x0f, 0x00, 0x00, 0x42, 0x0f, 0xb6, 0x9c, 0x60, 0x01, 0x01,
    0x00, 0x00, 0x48, 0x8b, 0x40, 0x40, 0x48, 0x8b, 0x88, 0xd8, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x01, 0xff, 0x50, 0x18, 0x38, 0xc3,
    0x48, 0x8b, 0x5c, 0x24, 0x48, 0x75, 0x0b, 0x4c, 0x89, 0xe9, 0x44, 0x89, 0xe2, 0xe8, 0xcf, 0xce, 0x55, 0x00};
constexpr uint8_t EXIT_ID[] = {0x0f, 0xb6, 0x97, 0x24, 0x0b, 0x00, 0x00};
constexpr uint8_t EXIT_CALL[] = {0x80, 0xfa, 0x1a, 0x77, 0x14, 0x48, 0x8b, 0x47, 0x08,
                                 0x48, 0x8b, 0x48, 0x48, 0xe8, 0x52, 0xd2, 0x55, 0x00};
constexpr uint8_t OWNED_BY_LOCAL_PEER[] = {0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x41, 0x30, 0x48, 0x8b, 0x80,
                                           0x88, 0x00, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x3b, 0x48, 0x8b, 0x80,
                                           0x60, 0x02, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x2f, 0x48, 0x8b, 0x80,
                                           0x88, 0x0f, 0x00, 0x00, 0x80, 0xfa, 0x1f, 0x77, 0x27};
constexpr uint8_t ENTER_LIMIT_ZONE[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57};
constexpr uintptr_t STATUS_ID_RVA = 0x2f74400, STATUS_READ_RVA = 0x2f74407, STATUS_USE_RVA = 0x2f7442c;
constexpr uintptr_t NEXT_ENTRANT_RVA = 0x2f74177;
constexpr uintptr_t ENTER_A_ID_RVA = 0x2f74d15, ENTER_A_RVA = 0x2f74d1d, ENTER_A_DONE_RVA = 0x2f74d7e;
constexpr uintptr_t ENTER_B_ID_RVA = 0x2f75993, ENTER_B_RVA = 0x2f7599b, ENTER_B_DONE_RVA = 0x2f75a01;
constexpr uintptr_t EXIT_ID_RVA = 0x2f75ad5, EXIT_CALL_RVA = 0x2f75adc, EXIT_CALL_PATH_RVA = 0x2f75ae1;
constexpr uintptr_t OWNED_BY_LOCAL_PEER_RVA = 0xfa1f0, ENTER_LIMIT_ZONE_RVA = 0x34d28d0;
constexpr uintptr_t STATUS_TABLE_RVA = 0x6c64e78;

constexpr uint64_t ENTRANT_ID = 0xb24;
constexpr uint64_t ENTRANT_SESSION = 0x8;
constexpr uint64_t SESSION_PIT = 0x48;
constexpr uint64_t PIT_PEERS = 0x278;

using OwnedByLocalPeer = bool (*)(uint64_t peers, uint8_t id);
using EnterLimitZone = void (*)(uint64_t pit, uint32_t id);

std::atomic<bool> status_reported{}, missing_reported{}, enter_reported{}, exit_reported{};

uint8_t entrant_id(const safetyhook::Context &c) { return *reinterpret_cast<const uint8_t *>(c.rdi + ENTRANT_ID); }

uint64_t session_of(const safetyhook::Context &c) { return *reinterpret_cast<const uint64_t *>(c.rdi + ENTRANT_SESSION); }

uint64_t pit_of(uint64_t session) { return session ? *reinterpret_cast<const uint64_t *>(session + SESSION_PIT) : 0; }

void status_read(safetyhook::Context &c)
{
    const uint8_t id = entrant_id(c);
    if (id < ve::STOCK_ENTRANTS)
        return;
    const uintptr_t base = image_base();
    c.rdx = id;
    c.r13 = base + STATUS_TABLE_RVA;
    const uint64_t session = session_of(c);
    const uint64_t pit = pit_of(session);
    const uint64_t state = pit && ve::extended(id) ? *reinterpret_cast<const uint64_t *>(pit + ve::state_slot(id)) : 0;
    if (!state) {
        c.rip = base + NEXT_ENTRANT_RVA;
        if (!missing_reported.exchange(true))
            swofty::log("[cap] %s: entrant %u has no pit lane car state, skipped as before (logged once)", NAME, id);
        return;
    }
    c.rcx = session;
    c.r8 = state;
    c.r9 = uint64_t(id) << 4;
    c.rip = base + STATUS_USE_RVA;
    if (!status_reported.exchange(true))
        swofty::log("[cap] %s: entrant %u read its pit lane car state from the pair extension (logged once)", NAME, id);
}

void enter_zone(safetyhook::Context &c, uintptr_t done_rva)
{
    const uint8_t id = entrant_id(c);
    if (id < ve::STOCK_ENTRANTS)
        return;
    const uintptr_t base = image_base();
    c.r12 = id;
    c.rip = base + done_rva;
    const uint64_t pit = pit_of(session_of(c));
    if (!pit || !ve::extended(id))
        return;
    const auto peers = *reinterpret_cast<const uint64_t *>(pit + PIT_PEERS);
    if (!reinterpret_cast<OwnedByLocalPeer>(base + OWNED_BY_LOCAL_PEER_RVA)(peers, id))
        return;
    reinterpret_cast<EnterLimitZone>(base + ENTER_LIMIT_ZONE_RVA)(pit, id);
    if (!enter_reported.exchange(true))
        swofty::log("[cap] %s: entrant %u entered the pit limit zone (logged once)", NAME, id);
}

void enter_a(safetyhook::Context &c) { enter_zone(c, ENTER_A_DONE_RVA); }

void enter_b(safetyhook::Context &c) { enter_zone(c, ENTER_B_DONE_RVA); }

void exit_zone(safetyhook::Context &c)
{
    const uint8_t id = entrant_id(c);
    if (id < ve::STOCK_ENTRANTS || !ve::extended(id))
        return;
    c.rdx = id;
    c.rip = image_base() + EXIT_CALL_PATH_RVA;
    if (!exit_reported.exchange(true))
        swofty::log("[cap] %s: entrant %u exits the pit limit zone (logged once)", NAME, id);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_VIRTUAL_ENTRANT_PIT"))
        return;
    if (!cap::applied(cap::pit::system_plan) || !cap::applied(cap::pit::manager_plan)) {
        swofty::log("[cap] %s not attached: it needs the pit system and pit manager plans applied (SWOFTY_CAP_PIT_SYSTEM=1, "
                    "SWOFTY_CAP_PIT_MANAGER=1)",
                    NAME);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{STATUS_READ_RVA, STATUS_READ},
                                               {STATUS_USE_RVA, STATUS_USE},
                                               {NEXT_ENTRANT_RVA, NEXT_ENTRANT},
                                               {ENTER_A_RVA, ENTER_A},
                                               {ENTER_B_RVA, ENTER_B},
                                               {EXIT_CALL_RVA, EXIT_CALL},
                                               {OWNED_BY_LOCAL_PEER_RVA, OWNED_BY_LOCAL_PEER},
                                               {ENTER_LIMIT_ZONE_RVA, ENTER_LIMIT_ZONE}};
    const exact_attach::ExactHook hooks[] = {{{STATUS_ID_RVA, STATUS_ID}, status_read},
                                             {{ENTER_A_ID_RVA, ENTER_ID}, enter_a},
                                             {{ENTER_B_ID_RVA, ENTER_ID}, enter_b},
                                             {{EXIT_ID_RVA, EXIT_ID}, exit_zone}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam virtual entrant pit steps"))
        return;
    swofty::log("[cap] %s attached: entrants up to id %u take the pit lane car state, limit zone enter and exit steps, the "
                "stock %u up to id %u",
                NAME, cap::VEHICLES - 1, ve::STOCK_ENTRANTS, ve::STOCK_ENTRANTS - 1);
}

} // namespace virtual_entrant_pit_attach
