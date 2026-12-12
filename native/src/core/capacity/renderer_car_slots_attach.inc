// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Renderer car slots (renderer_car_slots_logic.hpp). Game_GameModule_OnSessionEnter (0x14080c84d) clamps the vehicle
// count to 27 and stores Ne_Entity_FindComponent(car entity's components, effects component type) for each of those
// cars into the renderer module's slots at +0xd78. Game_GameRendererModule_Slot58 clamps the same count to 27
// (0x140173d87), reserves that many parameter studio vehicle instances, and walks the slots (0x140173e0d), running a
// car's effects only when its slot holds a component: a car from 27 on has no wipers, wheel and tyre instance updates
// or wheel parameter records.
//
// Three hooks: after the fill (0x14080c8a6, also reached with no renderer or no cars) the core finds the component of
// each car from 27 up to the parameter studio's vehicle slots and keeps it in a side table for that renderer; Slot58's
// clamp takes the count up to the same limit, so the instance pools and the walk cover those cars; the walk's slot load
// takes a car from 27 on from the side table. A session of 27 cars or fewer runs the game's code unchanged.
//
// SWOFTY_CAP_RENDERER_CAR_SLOTS=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace renderer_car_slots_attach {

namespace rs = cap::renderer_car_slots;

constexpr const char *NAME = "renderer car slots";

constexpr uint8_t FILL_COUNT[] = {0x0f, 0xb6, 0x0d, 0x88, 0xde, 0x4d, 0x06, 0x80, 0xf9, 0x1b, 0xb8,
                                  0x1b, 0x00, 0x00, 0x00, 0x0f, 0x42, 0xc1, 0x84, 0xc0, 0x74, 0x43};
constexpr uint8_t FILL_LOOP[] = {0x48, 0x81, 0xc3, 0x78, 0x0d, 0x00, 0x00, 0x44, 0x0f, 0xb6, 0xf0, 0x4c, 0x8d, 0x3d,
                                 0x6b, 0xde, 0x4d, 0x06, 0x45, 0x31, 0xe4, 0x48, 0x8d, 0x3d, 0x49, 0x64, 0x87, 0x05,
                                 0x90, 0x49, 0x8b, 0x07, 0x48, 0x8b, 0x80, 0xe0, 0x00, 0x00, 0x00, 0x48, 0x8b, 0x48,
                                 0x08, 0x48, 0x89, 0xfa, 0xe8, 0xfa, 0x10, 0x79, 0x03, 0x4a, 0x89, 0x04, 0xe3, 0x49,
                                 0xff, 0xc4, 0x49, 0x83, 0xc7, 0x08, 0x4d, 0x39, 0xe6, 0x75, 0xda};
constexpr uint8_t FILL_DONE[] = {0x48, 0x8b, 0xbe, 0x40, 0x01, 0x00, 0x00};
constexpr uint8_t WALK_COUNT_READ[] = {0x0f, 0xb6, 0x0d, 0x55, 0x69, 0xb7, 0x06};
constexpr uint8_t WALK_COUNT[] = {0x80, 0xf9, 0x1b, 0xb8, 0x1b, 0x00, 0x00, 0x00};
constexpr uint8_t WALK_COUNT_PICK[] = {0x0f, 0x42, 0xc1};
constexpr uint8_t WALK_RESERVE[] = {0x84, 0xc0, 0x0f, 0x84, 0x47, 0x04, 0x00, 0x00, 0x0f, 0xb6, 0xf8, 0x49, 0x8b, 0x4f,
                                    0x68, 0x89, 0xfa, 0xe8, 0xc8, 0x8a, 0x43, 0x04, 0x84, 0xc0, 0x0f, 0x84, 0x31, 0x04,
                                    0x00, 0x00, 0x48, 0x89, 0x74, 0x24, 0x70, 0x89, 0xf8, 0x48, 0x89, 0x44, 0x24, 0x58};
constexpr uint8_t WALK_NEXT[] = {0x48, 0xff, 0xc3, 0x48, 0x3b, 0x5c, 0x24, 0x58, 0x0f, 0x84, 0xa4, 0x03, 0x00, 0x00};
constexpr uint8_t WALK_SLOT[] = {0x4d, 0x8b, 0xb4, 0xdf, 0x78, 0x0d, 0x00, 0x00};
constexpr uint8_t WALK_SLOT_TEST[] = {0x4d, 0x85, 0xf6, 0x74, 0xe5};
constexpr uintptr_t FILL_COUNT_RVA = 0x80c84d, FILL_LOOP_RVA = 0x80c863, FILL_DONE_RVA = 0x80c8a6;
constexpr uintptr_t WALK_COUNT_READ_RVA = 0x173d80, WALK_COUNT_RVA = 0x173d87, WALK_COUNT_PICK_RVA = 0x173d8f,
                    WALK_RESERVE_RVA = 0x173d92;
constexpr uintptr_t WALK_NEXT_RVA = 0x173dff, WALK_SLOT_RVA = 0x173e0d, WALK_SLOT_TEST_RVA = 0x173e15;

constexpr uintptr_t VEHICLE_COUNT_RVA = 0x6cea6dc, VEHICLE_TABLE_RVA = 0x6cea6e0;
constexpr uintptr_t FIND_COMPONENT_RVA = 0x3f9d990, EFFECTS_COMPONENT_RVA = 0x6082cc8;
constexpr uint64_t MODULE_RENDERER = 0xf8;
constexpr uint64_t CAR_ENTITY = 0xe0;
constexpr uint64_t ENTITY_COMPONENTS = 0x8;

using FindComponent = uint64_t (*)(uint64_t components, uint64_t type);

constinit rs::Extras extras;
std::atomic<bool> filled_reported{}, walk_reported{};

uint64_t component_of(uint64_t car, uintptr_t base)
{
    if (!car)
        return 0;
    const auto entity = *reinterpret_cast<const uint64_t *>(car + CAR_ENTITY);
    if (!entity)
        return 0;
    const auto components = *reinterpret_cast<const uint64_t *>(entity + ENTITY_COMPONENTS);
    const auto find = reinterpret_cast<FindComponent>(base + FIND_COMPONENT_RVA);
    return find(components, base + EFFECTS_COMPONENT_RVA);
}

void fill_done(safetyhook::Context &c)
{
    const uintptr_t base = image_base();
    const auto renderer = *reinterpret_cast<const uint64_t *>(c.rsi + MODULE_RENDERER);
    extras.reset(renderer);
    if (!renderer)
        return;
    const size_t cars = *reinterpret_cast<const uint8_t *>(base + VEHICLE_COUNT_RVA);
    const size_t slots = rs::cars_for(cars);
    const auto *table = reinterpret_cast<const uint64_t *>(base + VEHICLE_TABLE_RVA);
    size_t found = 0;
    for (size_t index = rs::STOCK_SLOTS; index < slots; index++) {
        const uint64_t component = component_of(table[index], base);
        extras.set(index, component);
        found += component != 0;
    }
    if (slots > rs::STOCK_SLOTS && !filled_reported.exchange(true))
        swofty::log("[cap] %s: %zu of the %zu cars past the renderer's %zu slots have an effects component (logged once)", NAME,
                    found, slots - rs::STOCK_SLOTS, rs::STOCK_SLOTS);
}

void walk_count(safetyhook::Context &c)
{
    const size_t cars = uint8_t(c.rcx);
    const size_t walked = rs::cars_for(cars);
    c.rax = walked;
    c.rip = image_base() + WALK_RESERVE_RVA;
    if (cars > rs::STOCK_SLOTS && !walk_reported.exchange(true))
        swofty::log("[cap] %s: per-car effects for %zu of %zu cars, the parameter studio keeps %zu vehicle slots (logged "
                    "once)",
                    NAME, walked, cars, rs::RECORD_SLOTS);
}

void walk_slot(safetyhook::Context &c)
{
    if (c.rbx < rs::STOCK_SLOTS)
        return;
    c.r14 = extras.get(c.r15, c.rbx);
    c.rip = image_base() + WALK_SLOT_TEST_RVA;
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_RENDERER_CAR_SLOTS"))
        return;
    const exact_attach::ExactBytes checks[] = {{FILL_COUNT_RVA, FILL_COUNT},           {FILL_LOOP_RVA, FILL_LOOP},
                                               {WALK_COUNT_READ_RVA, WALK_COUNT_READ}, {WALK_COUNT_PICK_RVA, WALK_COUNT_PICK},
                                               {WALK_RESERVE_RVA, WALK_RESERVE},       {WALK_NEXT_RVA, WALK_NEXT},
                                               {WALK_SLOT_TEST_RVA, WALK_SLOT_TEST}};
    const exact_attach::ExactHook hooks[] = {{{FILL_DONE_RVA, FILL_DONE}, fill_done},
                                             {{WALK_COUNT_RVA, WALK_COUNT}, walk_count},
                                             {{WALK_SLOT_RVA, WALK_SLOT}, walk_slot}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam renderer car slots"))
        return;
    swofty::log("[cap] %s attached: per-car effects for up to %zu cars, the slots past the renderer's %zu kept beside it", NAME,
                rs::LIMIT, rs::STOCK_SLOTS);
}

} // namespace renderer_car_slots_attach
