// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The particle system's car registration (inside 0x14462aa00) puts each car at slot = count (+0x5d8) with no bound,
// under the system's lock: the car at +0x5e0[slot], its emitter at +0xd148[slot] and a byte at +0xd490 + slot, then
// per-slot state up to `inc [rbx+0x5d8]` and the unlock. Its per-frame update (Render_Particles_OnVehicleEvent,
// 0x1446402a0) walks the slots below the count, expecting slot i to hold car id i, and its vehicle event pass reads
// +0x6b0[event car id] with no bound. Every one of those per-car arrays holds 26 (+0x5e0 and +0x6b0 are 0xd0 apart,
// +0xd4ac and +0xd514 0x68 apart, and the reset clears count * 0x100 from +0x6fc8 up to +0x89c8), so from 27 cars
// car 26's slot lands on the next array. The no-renderer path ([rbx+0x350] zero) also counts the car and clears the
// slots below the count.
//
// The hooks keep the system at 26 slots: a registration that finds 26 cars counted skips to the unlock, the no-renderer
// path with 26 counted skips to the same continuation, and the event pass reads a null slot for car ids past 25, so the
// cars from 26 on get no particles until a plan grows the arrays.
//
// SWOFTY_CAP_PARTICLE_CARS_CLAMP=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace particle_cars_clamp_attach {

constexpr const char *NAME = "particle cars clamp";
constexpr uint32_t SLOTS = 26;
constexpr uint32_t COUNT = 0x5d8;

constexpr uint8_t REGISTER_COUNT[] = {0x44, 0x8b, 0xb3, 0xd8, 0x05, 0x00, 0x00};
constexpr uint8_t BARE_COUNT[] = {0x8b, 0x8b, 0xd8, 0x05, 0x00, 0x00};
constexpr uint8_t EVENT_READ[] = {0x4a, 0x8b, 0x84, 0xf6, 0xb0, 0x06, 0x00, 0x00};
constexpr uint8_t REGISTER_STORE[] = {0x4a, 0x89, 0x84, 0xf3, 0xe0, 0x05, 0x00, 0x00};
constexpr uint8_t REGISTER_DONE[] = {0xff, 0x83, 0xd8, 0x05, 0x00, 0x00, 0x48, 0x8b, 0x8b, 0x68, 0x47, 0x02, 0x00};
constexpr uint8_t CONTINUE[] = {0x49, 0x8b, 0x44, 0x24, 0x58};
constexpr uint8_t EVENT_NULL[] = {0x48, 0x85, 0xc0, 0x0f, 0x84, 0x32, 0x01, 0x00, 0x00};
constexpr uintptr_t REGISTER_COUNT_RVA = 0x462cef3;
constexpr uintptr_t BARE_COUNT_RVA = 0x462d19b;
constexpr uintptr_t EVENT_READ_RVA = 0x4640a8d;
constexpr uintptr_t REGISTER_STORE_RVA = 0x462cf26;
constexpr uintptr_t REGISTER_DONE_RVA = 0x462d850;
constexpr uintptr_t UNLOCK_RVA = 0x462d856;
constexpr uintptr_t CONTINUE_RVA = 0x462d863;
constexpr uintptr_t EVENT_NULL_RVA = 0x4640a95;

std::atomic<bool> said_register{}, said_bare{}, said_event{};

uint32_t counted(uint64_t system) { return *reinterpret_cast<const uint32_t *>(system + COUNT); }

void register_count(safetyhook::Context &c)
{
    if (counted(c.rbx) < SLOTS)
        return;
    c.rip = image_base() + UNLOCK_RVA;
    if (!said_register.exchange(true))
        swofty::log("[cap] %s: the particle system holds %u cars; the cars from %u get no particles (logged once)", NAME, SLOTS,
                    SLOTS);
}

void bare_count(safetyhook::Context &c)
{
    if (counted(c.rbx) < SLOTS)
        return;
    c.rip = image_base() + CONTINUE_RVA;
    if (!said_bare.exchange(true))
        swofty::log("[cap] %s: no renderer, the count stops at %u cars (logged once)", NAME, SLOTS);
}

void event_read(safetyhook::Context &c)
{
    if (c.r14 < SLOTS)
        return;
    c.rax = 0;
    c.rip = image_base() + EVENT_NULL_RVA;
    if (!said_event.exchange(true))
        swofty::log("[cap] %s: a vehicle event for car %llu reads no particle slot (logged once)", NAME,
                    (unsigned long long)c.r14);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_PARTICLE_CARS_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {{REGISTER_STORE_RVA, REGISTER_STORE},
                                               {REGISTER_DONE_RVA, REGISTER_DONE},
                                               {CONTINUE_RVA, CONTINUE},
                                               {EVENT_NULL_RVA, EVENT_NULL}};
    const exact_attach::ExactHook hooks[] = {{{REGISTER_COUNT_RVA, REGISTER_COUNT}, register_count},
                                             {{BARE_COUNT_RVA, BARE_COUNT}, bare_count},
                                             {{EVENT_READ_RVA, EVENT_READ}, event_read}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam particle car slots"))
        return;
    swofty::log("[cap] %s attached: the particle system stops at %u cars", NAME, SLOTS);
}

} // namespace particle_cars_clamp_attach
