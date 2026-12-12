// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Game_TrackSurface_UpdateWheelRecords (0x1437cef50) walks every car of the live vehicle table and keeps, per car, four
// wheel records of 0x1c bytes at +0x24 (stride 0x70) and a surface pointer by car id at +0xe28. Both arrays hold 32
// cars (the pointers end at +0xf28, where the system's own fields start), so with 32 cars and the safety car the
// update reads car 32's surface pointer from +0xf28, null, and faults (run 20261212-224412-f1, +0x954), and would write
// car 32's wheel records over the pointers. The hook on the loop's bound keeps the walk, and the pass after it that
// takes the same count, at 32 cars, so the cars from 32 on get no wheel records until a plan grows the arrays.
// Game_TrackInformationGameSystem_VSlot11 (0x1437cd090) fills the surface pointers for every car of the table, so car
// 32's pointer would land on the field at +0xf28; the hook on that store skips it for the cars from 32 on.
//
// SWOFTY_CAP_TRACK_SURFACE_CARS_CLAMP=1 turns it on (off by default). When the track surface plan applied
// (plans_track_surface.cpp, SWOFTY_CAP_TRACK_SURFACE=1) the arrays hold VEHICLES cars and the clamp stands down.
namespace track_surface_cars_clamp_attach {

constexpr const char *NAME = "track surface cars clamp";
constexpr uint64_t CARS = 32;

constexpr uint8_t WALK_BOUND[] = {0x0f, 0xb6, 0xc1, 0x49, 0x39, 0xc6};
constexpr uint8_t CAR_READ[] = {0x4e, 0x8b, 0x24, 0xf3, 0x4d, 0x85, 0xe4};
constexpr uint8_t SURFACE_READ[] = {0x48, 0x8b, 0x8c, 0xce, 0x28, 0x0e, 0x00, 0x00};
constexpr uint8_t WHEEL_STRIDE[] = {0x49, 0x6b, 0xc6, 0x70};
constexpr uint8_t WALK_DONE[] = {0x80, 0x7e, 0x20, 0x00, 0x0f, 0x84, 0xe6, 0x01};
constexpr uintptr_t WALK_BOUND_RVA = 0x37cf71a;
constexpr uintptr_t CAR_READ_RVA = 0x37cf726;
constexpr uintptr_t SURFACE_READ_RVA = 0x37cf7a5;
constexpr uintptr_t WHEEL_STRIDE_RVA = 0x37cf944;
constexpr uintptr_t WALK_DONE_RVA = 0x37cfb54;
constexpr uint8_t POINTER_STORE[] = {0x4a, 0x89, 0x84, 0xf6, 0x28, 0x0e, 0x00, 0x00};
constexpr uint8_t POINTER_FETCH[] = {0x48, 0x8b, 0x49, 0x08, 0x48, 0x89, 0xfa};
constexpr uint8_t POINTER_NEXT[] = {0x49, 0xff, 0xc6, 0x0f, 0xb6, 0xc8, 0x48, 0x83, 0xc3, 0x08};
constexpr uintptr_t POINTER_STORE_RVA = 0x37ce8b4;
constexpr uintptr_t POINTER_FETCH_RVA = 0x37ce8a8;
constexpr uintptr_t POINTER_NEXT_RVA = 0x37ce880;
constexpr uintptr_t POINTER_DONE_RVA = 0x37ce8bc;

std::atomic<bool> said{};
std::atomic<bool> said_pointer{};

void walk_bound(safetyhook::Context &c)
{
    const uint64_t cars = c.rcx & 0xff;
    if (cars <= CARS)
        return;
    c.rcx = (c.rcx & ~0xffull) | CARS;
    if (!said.exchange(true))
        swofty::log("[cap] %s: %llu cars, the track surface holds %llu; the cars from %llu get no wheel records (logged "
                    "once)",
                    NAME, (unsigned long long)cars, (unsigned long long)CARS, (unsigned long long)CARS);
}

void pointer_store(safetyhook::Context &c)
{
    if (c.r14 < CARS)
        return;
    c.rip = image_base() + POINTER_DONE_RVA;
    if (!said_pointer.exchange(true))
        swofty::log("[cap] %s: car %llu keeps no surface pointer (the track surface holds %llu; logged once)", NAME,
                    (unsigned long long)c.r14, (unsigned long long)CARS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_TRACK_SURFACE_CARS_CLAMP"))
        return;
    if (cap::applied(cap::track_surface::plan)) {
        swofty::log("[cap] %s stands down: the track surface plan holds %u cars", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{CAR_READ_RVA, CAR_READ},           {SURFACE_READ_RVA, SURFACE_READ},
                                               {WHEEL_STRIDE_RVA, WHEEL_STRIDE},   {WALK_DONE_RVA, WALK_DONE},
                                               {POINTER_FETCH_RVA, POINTER_FETCH}, {POINTER_NEXT_RVA, POINTER_NEXT}};
    const exact_attach::ExactHook hooks[] = {{{WALK_BOUND_RVA, WALK_BOUND}, walk_bound},
                                             {{POINTER_STORE_RVA, POINTER_STORE}, pointer_store}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam track surface wheel record walk"))
        return;
    swofty::log("[cap] %s attached: the wheel record walk stops at %llu cars, the surface pointer fill skips the cars past them",
                NAME, (unsigned long long)CARS);
}

} // namespace track_surface_cars_clamp_attach
