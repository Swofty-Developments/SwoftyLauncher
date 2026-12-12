#pragma once

#include "core/capacity/relocate_logic.hpp"

#include <cstdint>

// The pit lane's capacity plans (plans_pit.cpp; lanes/pit.md "Raise design" and lanes/sixty-pit.md in the GT3 repo).
// The PitLaneSystem (0x320 bytes, made by Game_GameConfig_AddAllSystems) keeps 27 {allocator, car state} pairs at +0x60
// and one garage state word per team garage at +0x210; its PitLaneMovementManager (0xca0 bytes, made in
// Game_PitLane_Ctor, kept at system +0x48) keeps 13 box records of 0x90 bytes at +0x40, 13 box handles at +0x790, a
// spline cache of 24 seats at +0x7f8 and 27 {allocator, vehicle record} pairs at +0x930. Both plans keep the 27 stock
// pairs where they are and append the pairs of vehicles 27 and up past the owner's stock bytes (an extension), so
// every reader of the stock pairs keeps its layout. The garage states and the box arrays keep their stock size.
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
// Game_GameConfig_AddAllSystems allocates the system through [rax+0x18] this far past its size site (mov edx, 0x320),
// then calls Game_PitLane_Ctor on it this far past.
inline constexpr uint32_t SYSTEM_ALLOCATOR_CALL = 0x0b;
inline constexpr uint32_t SYSTEM_CONSTRUCTOR_CALL = 0x1c;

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

extern const Plan system_plan;
extern const Plan manager_plan;
// pit_lane.cpp: whether each plan's hooks went on, and the plans' owner_ready, which remember the grown owner for them.
bool system_hooks_ready();
void system_owner_ready(void *owner, uint32_t size);
bool manager_hooks_ready();
void manager_owner_ready(void *owner, uint32_t size);

}
