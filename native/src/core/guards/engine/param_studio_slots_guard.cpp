#include "core/capacity/placement_requests.hpp"
#include "core/capacity/relocate.hpp"
#include "core/capacity/vehicle_table.hpp"
#include "core/guards/guard.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include "core/guards/engine/param_studio_slots_logic.hpp"

#include <swofty/mixin.hpp>

#include <cstdint>

// Parameter studio slot guard (re/bindings/game/site_Game_ParameterStudioSystem_VehicleSlotIndex.json and
// site_Game_ParameterStudioSystem_VehicleLoopNext.json).
//
// The ParameterStudioSystem (0x52b0 bytes, made in Game_GameConfig_AddAllSystems) keeps one slot of 0x290 bytes per
// car for its lights and flames nodes, 32 of them at +0xa0..+0x52a0. Every frame
// Game_ParameterStudioSystem_UpdateVehicles_QueueRenderRecords walks every car of the vehicle table and indexes the
// slots by the car's id (car+0xe8): it reads the slot's lights node, flags and floats and writes a float back. It also
// reads a 4x4 matrix from the slot of the car's position in the table (r14, +0x210 or +0x250 of that slot). A car whose
// id is 32 or more reads and writes past the slots and past the system, and a car at position 32 or more reads its
// matrix from past them.
//
// At site_Game_ParameterStudioSystem_VehicleSlotIndex (the multiply of the id by the slot size, r12 the position) the
// guard sends such a car to site_Game_ParameterStudioSystem_VehicleLoopNext, the loop's next car, which is where the
// game sends a car whose slot has no lights node. Such a car queues no light or flame records. A car whose id and
// position are both under 32 runs the game's code unchanged.
//
// On the Steam image the parameter studio slots plan (core/capacity/param_studio_slots_attach.inc) grows the slots to
// VEHICLES and takes the same site; once it attached the guard stands down. Without it, the guard arms on Steam only
// for a process that can load more than 32 cars: the vehicle table plan applied and one of the big grid switches is
// on (the offline Grand Prix entry past 26, the GT3 placement past 32 slots, or the slots plan's own switch when the
// plan did not attach). The vehicle table plan applies by default, so stock Steam sessions (Time Trial, rooms, careers
// and Grands Prix of 26 or fewer) keep the game's code without the guard's hook.
//
// SWOFTY_PARAM_STUDIO_SLOT_GUARD=0 turns it off.

namespace {

namespace cap = swofty_core::capacity;
namespace guards = swofty_core::guards;
namespace ps = runtime::param_studio_slots;

constexpr const char *MIXIN = "swofty_core.dll (parameter studio slot guard)";
constexpr const char *SITE = "site_Game_ParameterStudioSystem_VehicleSlotIndex";
constexpr const char *NEXT = "site_Game_ParameterStudioSystem_VehicleLoopNext";
constexpr int LOG_FIRST = 4;

uintptr_t next_car = 0;
guards::LogFirst<LOG_FIRST> skipped{"skips"};

void slot_index(SwoftyContext *c)
{
    uint32_t id = uint8_t(c->rax);
    uint64_t position = c->r12;
    if (ps::runs(id, position))
        return;
    c->rip = next_car;
    if (auto line = skipped.note())
        swofty::log("[vfx] parameter studio: car id %u at table position %llu has no vehicle slot (the game keeps %u); "
                    "its lights and flames are not queued%s",
                    id, (unsigned long long)position, ps::GAME_SLOTS, line.tail);
}

class SlotGuard final : public guards::SiteGuard {
public:
    using guards::SiteGuard::SiteGuard;

protected:
    bool admit() override
    {
        if (ps::plan_attached.load(std::memory_order_acquire)) {
            swofty::log("[vfx] parameter studio slot guard stands down: the parameter studio slots plan grows the studio to "
                        "%u slots",
                        ps::SLOTS);
            return false;
        }
        if (runtime::build_exe_sha() != cap::placement::STEAM_SHA)
            return true;
        const char *why = nullptr;
        if (!cap::applied(cap::vehicle_table_plan))
            why = "the vehicle table plan did not apply";
        else if (!runtime::env_switch::on("SWOFTY_CAP_OFFLINE_GP_COMPONENTS") && !cap::placement_requested() &&
                 !runtime::env_switch::on("SWOFTY_CAP_PARAM_STUDIO_SLOTS"))
            why = "SWOFTY_CAP_OFFLINE_GP_COMPONENTS, SWOFTY_CAP_GT3_PLACEMENT and SWOFTY_CAP_PARAM_STUDIO_SLOTS are off";
        if (!why)
            return true;
        swofty::log("[vfx] parameter studio slot guard stands down: no car passes the game's %u slots on the Steam image "
                    "(%s)",
                    ps::GAME_SLOTS, why);
        return false;
    }
};

SlotGuard guard{guards::CoreSetId::param_studio_slots,
                {
                    .set = MIXIN,
                    .name = "[vfx] parameter studio slot guard",
                    .env = "SWOFTY_PARAM_STUDIO_SLOT_GUARD",
                    .keeps = {{NEXT, &next_car}},
                    .needs = {SITE, NEXT},
                    .mixins = {{SITE, SWOFTY_MIXIN_SITE, 100, (void *)&slot_index, nullptr}},
                    .armed = "a car whose id or table position is 32 or more skips the parameter studio's "
                             "vehicle slots instead of reading and writing past them",
                }};

}
