// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The marshal zone object keeps one pointer per vehicle at +0x10b8, 27 of them up to the field at +0x1190 (filled for
// ids 0 to 26 by the loop at 0x143580d34). Sess_MarshalZone_UpdateZoneVehicles (0x14357e850) walks the session's
// vehicles and reads the slot of each car's id, so id 27 reads the pointer at +0x1190 and the update dereferences a
// field of that object as a vehicle's zone state. The hook sits on the walk's id load and skips the cars from 27 on to
// the next vehicle, so they stay out of the marshal zones until a plan grows the table to 64. Once the marshal zone plan
// applied (plans_marshal_zone.cpp, the table moved to 64 slots) it lets every car through.
//
// SWOFTY_CAP_MARSHAL_ZONE_CLAMP=1 turns it on (off by default).
namespace marshal_zone_clamp_attach {

constexpr const char *NAME = "marshal zone vehicle clamp";
constexpr uint64_t SLOTS = 27;
constexpr uint64_t VEHICLE_ID = 0x38;

constexpr uint8_t WALK_ID[] = {0x41, 0x0f, 0xb6, 0x4a, 0x38};
constexpr uint8_t WALK_NEXT[] = {0x48, 0x83, 0xc2, 0x08};
constexpr uintptr_t WALK_ID_RVA = 0x357e900;
constexpr uintptr_t WALK_NEXT_RVA = 0x357e8f0;

std::atomic<bool> reported{};

void walk_id(safetyhook::Context &c)
{
    const uint64_t id = *reinterpret_cast<const uint8_t *>(c.r10 + VEHICLE_ID);
    if (id < SLOTS || swofty_core::capacity::marshal_zone::grown())
        return;
    c.rip = image_base() + WALK_NEXT_RVA;
    if (!reported.exchange(true))
        swofty::log("[cap] %s: left vehicle %llu out of the marshal zones (the zone table holds %llu cars; logged once)", NAME,
                    (unsigned long long)id, (unsigned long long)SLOTS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_MARSHAL_ZONE_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {{WALK_NEXT_RVA, WALK_NEXT}};
    const exact_attach::ExactHook hooks[] = {{{WALK_ID_RVA, WALK_ID}, walk_id}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam marshal zone vehicle walk"))
        return;
    swofty::log("[cap] %s attached: the zone update walks the cars below %llu", NAME, (unsigned long long)SLOTS);
}

} // namespace marshal_zone_clamp_attach
