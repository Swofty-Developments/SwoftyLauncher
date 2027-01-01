// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Game_ParameterStudioSystem_UpdateVehicles_QueueRenderRecords (0x1445ab6c0) walks every car of the vehicle table and
// indexes the parameter studio's 32 slots of 0x290 bytes (+0xa0..+0x52a0) by the car's id (car+0xe8), and reads a
// matrix from the slot of the car's position (r14). The parameter studio slot guard skips the cars past the slots, but
// its sites resolve only on the builds its bindings name, so on the Steam image the guard is off ("this build does not
// resolve") and with 32 cars the safety car (id 32) reads its lights node from +0x52a0 and faults (run
// 20261212-223301-f1, +0x239). The hook on the slot multiply sends a car whose id or position is 32 or more to the
// loop's next car, as the guard does, so those cars queue no light or flame records until a plan grows the slots. It
// stands down when the parameter studio slots plan (param_studio_slots_attach.inc) attached.
//
// SWOFTY_CAP_PARAM_STUDIO_SLOT_CLAMP=1 turns it on (off by default).
namespace param_studio_slot_clamp_attach {

constexpr const char *NAME = "parameter studio slot clamp";
constexpr uint64_t SLOTS = 32;

constexpr uint8_t LOOP_NEXT[] = {0x49, 0xff, 0xc4, 0x49, 0x81, 0xc6, 0x90, 0x02, 0x00, 0x00, 0x49, 0x83, 0xc7, 0x08};
constexpr uint8_t ID_READ[] = {0x41, 0x0f, 0xb6, 0x85, 0xe8, 0x00, 0x00, 0x00};
constexpr uint8_t SLOT_INDEX[] = {0x48, 0x69, 0xe8, 0x90, 0x02, 0x00, 0x00};
constexpr uint8_t SLOT_TEST[] = {0x48, 0x83, 0xbc, 0x2e, 0xa8, 0x00, 0x00, 0x00, 0x00};
constexpr uintptr_t LOOP_NEXT_RVA = 0x45ab7f0;
constexpr uintptr_t ID_READ_RVA = 0x45ab818;
constexpr uintptr_t SLOT_INDEX_RVA = 0x45ab820;
constexpr uintptr_t SLOT_TEST_RVA = 0x45ab827;

std::atomic<bool> said{};

void slot_index(safetyhook::Context &c)
{
    const uint64_t id = c.rax & 0xff;
    if (id < SLOTS && c.r12 < SLOTS)
        return;
    c.rip = image_base() + LOOP_NEXT_RVA;
    if (!said.exchange(true))
        swofty::log("[cap] %s: car id %llu at position %llu queues no parameter studio records (the studio holds %llu slots; "
                    "logged once)",
                    NAME, (unsigned long long)id, (unsigned long long)c.r12, (unsigned long long)SLOTS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_PARAM_STUDIO_SLOT_CLAMP"))
        return;
    if (runtime::param_studio_slots::plan_attached.load(std::memory_order_acquire)) {
        swofty::log("[cap] %s stands down: the parameter studio slots plan grows the studio to %u slots", NAME,
                    runtime::param_studio_slots::SLOTS);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{LOOP_NEXT_RVA, LOOP_NEXT}, {ID_READ_RVA, ID_READ}, {SLOT_TEST_RVA, SLOT_TEST}};
    const exact_attach::ExactHook hooks[] = {{{SLOT_INDEX_RVA, SLOT_INDEX}, slot_index}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam parameter studio vehicle loop"))
        return;
    swofty::log("[cap] %s attached: cars whose id or position is %llu or more take the loop's next car", NAME,
                (unsigned long long)SLOTS);
}

} // namespace param_studio_slot_clamp_attach
