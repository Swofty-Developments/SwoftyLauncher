#pragma once

#include "core/capacity/relocate_logic.hpp"

#include <cstdint>

// The pit lane's capacity plans (plans_pit.cpp; lanes/pit.md "Raise design" and lanes/sixty-pit.md in the GT3 repo).
// The PitLaneSystem (0x320 bytes, made by Game_GameConfig_AddAllSystems) keeps 27 {allocator, car state} pairs at +0x60
// and one garage state word per team garage at +0x210; its PitLaneMovementManager (0xca0 bytes, made in
// Game_PitLane_Ctor, kept at system +0x48) keeps 13 box records of 0x90 bytes at +0x40, 13 box handles at +0x790, a
// spline cache of 24 seats at +0x7f8 and 27 {allocator, vehicle record} pairs at +0x930. The system plan moves its
// arrays past the owner's old end at their full size (VEHICLES pairs, BOXES garage states); it is not listed. The
// manager plan keeps the 27 stock record pairs in place and appends the pairs of vehicles 27 and up (an extension).
namespace swofty_core::capacity::pit {

inline constexpr uint32_t STOCK_VEHICLES = 27;
inline constexpr uint32_t BOXES = VEHICLES / 2 + 1;
inline constexpr uint32_t SAFETY_CAR_BOX = VEHICLES / 2;
inline constexpr uint32_t SEATS = 2 * BOXES;

inline constexpr uint32_t SYSTEM_SIZE = 0x320;
inline constexpr uint32_t SYSTEM_PAIRS_OLD = 0x60;
inline constexpr uint32_t SYSTEM_GARAGE_OLD = 0x210;
inline constexpr uint32_t SYSTEM_GARAGE_END_OLD = 0x248;

inline constexpr uint32_t MANAGER_SIZE = 0xca0;
inline constexpr uint32_t MANAGER_BOXES_OLD = 0x40;
inline constexpr uint32_t MANAGER_HANDLES_OLD = 0x790;
inline constexpr uint32_t MANAGER_SPLINES_OLD = 0x7f8;
inline constexpr uint32_t MANAGER_SPLINES_END_OLD = 0x8b8;
inline constexpr uint32_t MANAGER_PAIRS_OLD = 0x930;
inline constexpr uint32_t MANAGER_PAIRS_END_OLD = 0xae0;
inline constexpr uint32_t MANAGER_SYSTEM = 0xae8;
inline constexpr uint32_t BOX_RECORD = 0x90;
inline constexpr uint32_t PAIR = 0x10;
// Game_PitLane_Ctor allocates the manager through [rax+0x18] this far past its size site (mov edx, 0xca0).
inline constexpr uint32_t MANAGER_ALLOCATOR_CALL = 0x0e;

// Diagnostic only. The unbounded stock lookup would interpret these manager fields as record pointers. Return
// zero for normal pairs or IDs whose calculated slot lies outside the allocation; callers never probe those.
constexpr uint32_t stock_manager_header_alias(uint32_t id)
{
    constexpr uint32_t first = MANAGER_PAIRS_OLD + 8;
    constexpr uint32_t last = (MANAGER_SIZE - first - 8) / PAIR;
    return id >= STOCK_VEHICLES && id <= last ? first + id * PAIR : 0;
}

static_assert(stock_manager_header_alias(27) == MANAGER_SYSTEM);

// The manager plan's extension: the record pairs of vehicles 27 to VEHICLES - 1, past the manager's stock bytes.
inline constexpr Extension MANAGER_RECORDS{
    .name = "vehicle records", .base = MANAGER_PAIRS_OLD, .stride = PAIR, .cap = STOCK_VEHICLES};

// Where layout() puts each move: past the owner's 16-aligned end, in order, each keeping its offset mod 16.
constexpr uint32_t place(uint32_t cursor, uint32_t from) { return cursor + ((from - cursor) & 15); }

inline constexpr uint32_t SYS_PAIRS = place(SYSTEM_SIZE, SYSTEM_PAIRS_OLD);
inline constexpr uint32_t SYS_GARAGE = place(SYS_PAIRS + VEHICLES * PAIR, SYSTEM_GARAGE_OLD);
inline constexpr uint32_t MGR_BOXES = place(MANAGER_SIZE, MANAGER_BOXES_OLD);
inline constexpr uint32_t MGR_HANDLES = place(MGR_BOXES + BOXES * BOX_RECORD, MANAGER_HANDLES_OLD);
inline constexpr uint32_t MGR_SPLINES = place(MGR_HANDLES + BOXES * 8, MANAGER_SPLINES_OLD);
inline constexpr uint32_t MGR_PAIRS = place(MGR_SPLINES + SEATS * 8, MANAGER_PAIRS_OLD);

static_assert(SYS_PAIRS == 0x320 && SYS_GARAGE == 0x720, "the system layout the accessor rows were checked against");
static_assert(MGR_BOXES == 0xca0 && MGR_HANDLES == 0x1f30 && MGR_SPLINES == 0x2038 && MGR_PAIRS == 0x2250,
              "the manager layout the accessor rows were checked against");

extern const Plan system_plan;
extern const Plan manager_plan;
// pit_lane.cpp: whether the manager plan's release hook went on, and the plan's owner_ready, which remembers the grown
// manager for that hook.
bool manager_hooks_ready();
void manager_owner_ready(void *owner, uint32_t size);
// QA lifecycle probe. Only the owner allocation grows. Native high-slot consumers are still a separate prerequisite.
extern const Plan pair_owner_probe;

}
