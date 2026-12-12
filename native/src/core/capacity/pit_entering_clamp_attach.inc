// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Game_PitLane_VehicleEnteringInternal (0x1434cfc30) hands a pit lane message to the manager's listener through the
// thunk at 0x1434c6800. Its .trace body (0x14feb9cf0) fills a type 0x26 message's +0x20 from the manager's per-vehicle
// row, `mov rcx, [manager + id * 16 + 0x68]` then `[rcx + 0x20]`, and forwards the message. The manager keeps 27 such
// rows, so once the pit manager plan lets vehicles from 27 on into the pit lane functions, the safety car's row (id 28
// in a 28-car field) reads past them as null (run 20261212-214246-f1, at session ready). The hook leaves a type 0x26
// message of a vehicle from 27 on unforwarded, as the stock bounds did, until the pit manager plan moves that row.
//
// SWOFTY_CAP_PIT_ENTERING_CLAMP=1 turns it on (off by default).
namespace pit_entering_clamp_attach {

constexpr const char *NAME = "pit lane entering clamp";
constexpr uint64_t ROWS = 27;
constexpr uintptr_t MESSAGE_VEHICLE = 0x10;

constexpr uint8_t TYPE_CHECK[] = {0x83, 0x7a, 0x0c, 0x26, 0x0f, 0x85, 0xd7, 0x00, 0x00, 0x00};
constexpr uint8_t VEHICLE_READ[] = {0x0f, 0xb6, 0x46, 0x10, 0x48, 0x89, 0xc1};
constexpr uint8_t ROW_READ[] = {0x48, 0xc1, 0xe1, 0x04, 0x48, 0x8b, 0x4c, 0x0f, 0x68, 0x48, 0x8b, 0x49, 0x20};
constexpr uint8_t DONE[] = {0x90, 0x48, 0x83, 0xc4, 0x48, 0x5b, 0x5d, 0x5f, 0x5e, 0xc3};
constexpr uintptr_t TYPE_CHECK_RVA = 0xfeb9d2b;
constexpr uintptr_t VEHICLE_READ_RVA = 0xfeb9d35;
constexpr uintptr_t ROW_READ_RVA = 0xfeb9d3c;
constexpr uintptr_t DONE_RVA = 0xfeb9e2b;

std::atomic<bool> said{};

void vehicle_read(safetyhook::Context &c)
{
    const uint64_t id = *reinterpret_cast<const uint8_t *>(c.rsi + MESSAGE_VEHICLE);
    if (id < ROWS)
        return;
    c.rip = image_base() + DONE_RVA;
    if (!said.exchange(true))
        swofty::log("[cap] %s: left vehicle %llu's pit lane entering message unforwarded (the manager rows hold %llu; "
                    "logged once)",
                    NAME, (unsigned long long)id, (unsigned long long)ROWS);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_PIT_ENTERING_CLAMP"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {TYPE_CHECK_RVA, TYPE_CHECK}, {ROW_READ_RVA, ROW_READ}, {DONE_RVA, DONE}};
    const exact_attach::ExactHook hooks[] = {{{VEHICLE_READ_RVA, VEHICLE_READ}, vehicle_read}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam pit lane entering message"))
        return;
    swofty::log("[cap] %s attached: the entering message of a vehicle from %llu on is not forwarded", NAME,
                (unsigned long long)ROWS);
}

} // namespace pit_entering_clamp_attach
