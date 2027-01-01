// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Game_TrackInformationSystem_Update (0x1447986b0) copies the vehicle table into the system once a session runs: the
// count to +0x44, a car pointer per car at +0x50, a sort index per car at +0x150 and four wheel indices per car at
// +0x1d0. Each array holds 32 cars, and the count comes from the live vehicle count, so with 32 cars and the safety
// car the pointer of car 32 lands on the sort indices and Game_TrackInformationSystem_UpdateCarWheelSamples sorts
// with an index of 0x49550f00 (run 20261212-223837-f1, +0xacd). The hook on the count store keeps the count at 32, so
// the cars from 32 on get no track information until a plan grows the system's car arrays.
//
// SWOFTY_CAP_TRACK_INFO_CARS_CLAMP=1 turns it on (off by default).
namespace track_info_cars_clamp_attach {

constexpr const char *NAME = "track information cars clamp";
constexpr uint64_t CARS = 32;

constexpr uint8_t COUNT_STORE[] = {0x89, 0x47, 0x44, 0xc7, 0x47, 0x48, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t CAR_COPY[] = {0x4c, 0x8b, 0x0a, 0x4e, 0x89, 0x4c, 0x47, 0x50, 0x42, 0x89, 0x8c, 0x07, 0x50, 0x01, 0x00, 0x00};
constexpr uint8_t WHEEL_INDEX[] = {0x46, 0x89, 0x84, 0x87, 0xd0, 0x01, 0x00, 0x00};
constexpr uint8_t SORT_READ[] = {0x46, 0x8b, 0x84, 0xa6, 0x54, 0x01, 0x00, 0x00};
constexpr uintptr_t COUNT_STORE_RVA = 0x4798762;
constexpr uintptr_t CAR_COPY_RVA = 0x4798790;
constexpr uintptr_t WHEEL_INDEX_RVA = 0x47987a0;
constexpr uintptr_t SORT_READ_RVA = 0x479d33b;

std::atomic<bool> said{};

void count_store(safetyhook::Context &c)
{
    const uint64_t cars = c.rax & 0xffffffff;
    if (cars <= CARS)
        return;
    c.rax = CARS;
    if (!said.exchange(true))
        swofty::log("[cap] %s: %llu cars, the track information system holds %llu; the cars from %llu get none (logged "
                    "once)",
                    NAME, (unsigned long long)cars, (unsigned long long)CARS, (unsigned long long)CARS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_TRACK_INFO_CARS_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {CAR_COPY_RVA, CAR_COPY}, {WHEEL_INDEX_RVA, WHEEL_INDEX}, {SORT_READ_RVA, SORT_READ}};
    const exact_attach::ExactHook hooks[] = {{{COUNT_STORE_RVA, COUNT_STORE}, count_store}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam track information car copy"))
        return;
    swofty::log("[cap] %s attached: the system's car count stops at %llu", NAME, (unsigned long long)CARS);
}

} // namespace track_info_cars_clamp_attach
