// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Car_Physics_PostVehicleUpdate (0x144645320) runs Car_Physics_UpdateCarFrame (0x144645690) for every vehicle up to the
// vehicle count, and the frame update reads car index dl's slot at +0x170 of the physics object (stride 0x1f0). The
// object holds 32 slots, so with 32 cars and the safety car at id 32 the update calls through slot 32's vtable, which is
// past the slots (run 20261212-221629-f1, at the end of StateLoadSession). The hook sends the frame update of car 32 and
// up to the function's epilogue, so those cars get no physics frame until a plan gives the object more slots.
//
// SWOFTY_CAP_CAR_PHYSICS_SLOT_CLAMP=1 turns it on (off by default). When the car physics slots plan applied
// (plans_car_physics_slots.cpp, SWOFTY_CAP_CAR_PHYSICS_SLOTS=1) the object holds 64 slots and the clamp stands down.
namespace car_physics_slot_clamp_attach {

constexpr const char *NAME = "car physics slot clamp";
constexpr uint64_t SLOTS = 32;

constexpr uint8_t FRAME_ENTRY[] = {0x48, 0x89, 0xce, 0x0f, 0xb6, 0xc2};
constexpr uint8_t SLOT_STRIDE[] = {0x4c, 0x69, 0xf0, 0xf0, 0x01, 0x00, 0x00};
constexpr uint8_t SLOT_READ[] = {0x4a, 0x8b, 0x84, 0x36, 0x70, 0x01, 0x00, 0x00};
constexpr uint8_t FRAME_DONE[] = {0xc5, 0xf8, 0x28, 0xb4, 0x24, 0x90, 0x00, 0x00, 0x00};
constexpr uintptr_t FRAME_ENTRY_RVA = 0x46456fa;
constexpr uintptr_t SLOT_STRIDE_RVA = 0x4645718;
constexpr uintptr_t SLOT_READ_RVA = 0x464572a;
constexpr uintptr_t FRAME_DONE_RVA = 0x4645f92;

std::atomic<bool> said{};

void frame_entry(safetyhook::Context &c)
{
    const uint64_t car = c.rdx & 0xff;
    if (car < SLOTS)
        return;
    c.rip = image_base() + FRAME_DONE_RVA;
    if (!said.exchange(true))
        swofty::log("[cap] %s: car %llu gets no physics frame (the physics object holds %llu slots; logged once)", NAME,
                    (unsigned long long)car, (unsigned long long)SLOTS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_CAR_PHYSICS_SLOT_CLAMP"))
        return;
    if (cap::applied(cap::car_physics_slots::plan)) {
        swofty::log("[cap] %s stands down: the car physics slots plan holds %u slots", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactBytes checks[] = {
        {SLOT_STRIDE_RVA, SLOT_STRIDE}, {SLOT_READ_RVA, SLOT_READ}, {FRAME_DONE_RVA, FRAME_DONE}};
    const exact_attach::ExactHook hooks[] = {{{FRAME_ENTRY_RVA, FRAME_ENTRY}, frame_entry}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam car physics frame update"))
        return;
    swofty::log("[cap] %s attached: the frame update of cars from %llu on returns at once", NAME, (unsigned long long)SLOTS);
}

} // namespace car_physics_slot_clamp_attach
