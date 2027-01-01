// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Car_RacingVehicles_StepDistanceLOD (0x144646a30, reached from 0x140977b47 through g_Live_RacingVehicles) holds the
// vehicle-table critical section (0x146cea6a8) across its entire body and builds a per-vehicle byte table on its stack at
// [rsp + 0x72] for 0 <= r9 < g_Sess_VehicleCount before storing `lea rax, [rsp + 0x72]` into [rsp + 0x48] for its own
// walk (0x144646c61, 0x144646dc1) and its job callback (0x14476d849, reading [ctx + 0x10]). The function saves callee
// xmm6 at [rsp + 0x90] and xmm7 at [rsp + 0xa0], leaving only 30 bytes (0x90 - 0x72 = 0x1e) before vehicle indices 30..63
// overwrite saved xmm6 and xmm7 and corrupt the caller's registers on return at 0x144646d72.
//
// The three hooks redirect the two byte writes (0x144646b7c and 0x144646bba) and the buffer pointer load (0x144646bf7)
// onto a 64-byte static buffer (serialized by the function's critical section), keeping [rsp + 0x90] and [rsp + 0xa0]
// untouched up to cap::VEHICLES.
//
// SWOFTY_CAP_CAR_DISTANCE_BUFFER=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace car_distance_buffer_attach {

constexpr const char *NAME = "car distance buffer";
constexpr const char *ENV = "SWOFTY_CAP_CAR_DISTANCE_BUFFER";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_CAR_DISTANCE_BUFFER"));

constexpr uintptr_t XMM_SAVE_RVA = 0x4646a3c;
constexpr uintptr_t DEFAULT_STORE_RVA = 0x4646b7c;
constexpr uintptr_t NEAR_STORE_RVA = 0x4646bba;
constexpr uintptr_t PTR_LOAD_RVA = 0x4646bf7;
constexpr uintptr_t PTR_SAVE_RVA = 0x4646bfc;

constexpr uint8_t XMM_SAVE[] = {0xc5, 0xf8, 0x29, 0xbc, 0x24, 0xa0, 0x00, 0x00, 0x00,
                                0xc5, 0xf8, 0x29, 0xb4, 0x24, 0x90, 0x00, 0x00, 0x00};
constexpr uint8_t DEFAULT_STORE[] = {0x42, 0x88, 0x54, 0x0c, 0x72};
constexpr uint8_t NEAR_STORE[] = {0x42, 0x0f, 0x97, 0x44, 0x0c, 0x72};
constexpr uint8_t PTR_LOAD[] = {0x48, 0x8d, 0x44, 0x24, 0x72};
constexpr uint8_t PTR_SAVE[] = {0x48, 0x89, 0x44, 0x24, 0x48};

alignas(64) uint8_t buffer[cap::VEHICLES]{};
std::atomic<bool> said_above_stock{};

void default_store(safetyhook::Context &c)
{
    if (c.r9 < cap::VEHICLES)
        buffer[c.r9] = static_cast<uint8_t>(c.rdx & 0xffu);
    if (c.r9 >= 30 && !said_above_stock.exchange(true))
        swofty::log("[cap] %s: vehicle index %llu routed to the %u-slot distance buffer instead of [rsp+0x72] (logged once)",
                    NAME, (unsigned long long)c.r9, cap::VEHICLES);
    c.rip = image_base() + DEFAULT_STORE_RVA + sizeof DEFAULT_STORE;
}

void near_store(safetyhook::Context &c)
{
    if (c.r9 < cap::VEHICLES)
        buffer[c.r9] = (c.rflags & 0x41u) == 0 ? 1u : 0u;
    c.rip = image_base() + NEAR_STORE_RVA + sizeof NEAR_STORE;
}

void ptr_load(safetyhook::Context &c)
{
    c.rax = reinterpret_cast<uintptr_t>(buffer);
    c.rip = image_base() + PTR_LOAD_RVA + sizeof PTR_LOAD;
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    const exact_attach::ExactBytes checks[] = {{XMM_SAVE_RVA, XMM_SAVE}, {PTR_SAVE_RVA, PTR_SAVE}};
    const exact_attach::ExactHook hooks[] = {
        {{DEFAULT_STORE_RVA, DEFAULT_STORE}, default_store},
        {{NEAR_STORE_RVA, NEAR_STORE}, near_store},
        {{PTR_LOAD_RVA, PTR_LOAD}, ptr_load},
    };
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam car physics distance buffer"))
        return;
    swofty::log("[cap] %s attached: Car_RacingVehicles_StepDistanceLOD uses a %u-slot buffer instead of its 30-byte stack array",
                NAME, cap::VEHICLES);
}

} // namespace car_distance_buffer_attach
