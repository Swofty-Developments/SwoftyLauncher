// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The telemetry producer's final-classification packet builder (Steam 0x142cfb020, sub rsp 0x8d8) zeroes a 0x46e-byte
// 2025-format PacketFinalClassificationData buffer on the stack at [rsp + 0x40..0x4ad] (29-byte header, m_numCars at
// [rsp + 0x5d], and 24 FinalClassificationData slots of 0x2e bytes at [rsp + 0x5e..0x4ad]) before building 22-slot
// compatibility packets at [rsp + 0x4ae]. Unlike its sibling telemetry builders (0x142cfbdb0, 0x142cffc50, 0x142d00a80,
// 0x142d03bf0, 0x142d043a0, 0x142d05170, 0x142d05960), which all clamp vehicle indices to 24 slots, 0x142cfb020 indexes
// [rsp + rbx * 0x2e + 0x5e] by each SessionResult row's raw vehicle id with no upper bound. With 60 classified rows on
// entry to session_results_container, vehicle ids 47..59 write past [rsp + 0x8d8] and overwrite saved registers and the
// return address.
//
// Keeping the full row count in [rsp + 0x38] (up to cap::VEHICLES = 64) lets the loop visit every finishing position so
// cars with vehicle ids 0..23 still populate their UDP slots regardless of where they finished, while clamping m_numCars
// at [rsp + 0x5d] to 24 and advancing rows with vehicle id >= 24 directly to the next row (0x142cfb0b0).
//
// SWOFTY_CAP_TELEMETRY_CLASSIFICATION_CLAMP=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace telemetry_classification_clamp_attach {

constexpr const char *NAME = "telemetry classification clamp";
constexpr const char *ENV = "SWOFTY_CAP_TELEMETRY_CLASSIFICATION_CLAMP";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_TELEMETRY_CLASSIFICATION_CLAMP"));

constexpr uint64_t PACKET_SLOTS = 24;
constexpr uintptr_t NUM_CARS_OFFSET = 0x5d;
constexpr uintptr_t COUNT_STORE_RVA = 0x2cfb080;
constexpr uintptr_t COUNT_TEST_RVA = 0x2cfb089;
constexpr uintptr_t NEXT_ROW_RVA = 0x2cfb0b0;
constexpr uintptr_t ROW_ID_LOAD_RVA = 0x2cfb0ed;
constexpr uintptr_t ROW_ID_CMP_RVA = 0x2cfb0f0;
constexpr uintptr_t ROW_ID_JE_RVA = 0x2cfb0f6;
constexpr uintptr_t SLOT_WRITE_RVA = 0x2cfb2d9;

constexpr uint8_t COUNT_STORE[] = {0x48, 0x89, 0x4c, 0x24, 0x38, 0x88, 0x4c, 0x24, 0x5d};
constexpr uint8_t COUNT_TEST[] = {0xa9, 0xf8, 0x07, 0x00, 0x00};
constexpr uint8_t NEXT_ROW[] = {0x48, 0xff, 0xc7, 0x48, 0x39, 0xef};
constexpr uint8_t ROW_ID_LOAD[] = {0x0f, 0xb6, 0x19};
constexpr uint8_t ROW_ID_CMP[] = {0x81, 0xfb, 0xff, 0x00, 0x00, 0x00};
constexpr uint8_t ROW_ID_JE[] = {0x0f, 0x84, 0xb4, 0x01, 0x00, 0x00};
constexpr uint8_t SLOT_WRITE[] = {0x4c, 0x6b, 0xf3, 0x2e, 0x42, 0x88, 0x4c, 0x34, 0x5e};

std::atomic<bool> said{};

void on_count_test(safetyhook::Context &c)
{
    if (c.rcx > PACKET_SLOTS)
        *reinterpret_cast<uint8_t *>(c.rsp + NUM_CARS_OFFSET) = static_cast<uint8_t>(PACKET_SLOTS);
}

void on_row_id_cmp(safetyhook::Context &c)
{
    const uint64_t id = c.rbx & 0xffu;
    if (id < PACKET_SLOTS)
        return;
    c.rip = image_base() + NEXT_ROW_RVA;
    if (id != 0xffu && !said.exchange(true))
        swofty::log("[cap] %s: vehicle %llu skipped past the 24-slot UDP final classification buffer (logged once)", NAME,
                    (unsigned long long)id);
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    const exact_attach::ExactBytes checks[] = {
        {COUNT_STORE_RVA, COUNT_STORE}, {NEXT_ROW_RVA, NEXT_ROW},     {ROW_ID_LOAD_RVA, ROW_ID_LOAD},
        {ROW_ID_JE_RVA, ROW_ID_JE},     {SLOT_WRITE_RVA, SLOT_WRITE},
    };
    const exact_attach::ExactHook hooks[] = {
        {{COUNT_TEST_RVA, COUNT_TEST}, on_count_test},
        {{ROW_ID_CMP_RVA, ROW_ID_CMP}, on_row_id_cmp},
    };
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam UDP final classification 24-slot clamp"))
        return;
    swofty::log("[cap] %s attached: PacketFinalClassificationData clamps stack writes to %llu UDP slots across up to %u rows",
                NAME, (unsigned long long)PACKET_SLOTS, cap::VEHICLES);
}

} // namespace telemetry_classification_clamp_attach
