// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The steering wheel shader system (vtable 0x1457fa270, a 0x11a0-byte owner made in Game_GameConfig_AddAllSystems)
// keeps 0xa8-byte per-car records inline from +0x70 with the count at +0x1180, room for 26. Its builder (0x142f42e40)
// walks the vehicle list, (end - begin) / 8 & 0xff, appends a record at the count and increments it with no bound, so
// from 27 vehicles the records run over the count and into the next heap block. The hook sits on the builder's loop
// exit test and keeps the walk at 26 vehicles, so the cars past 25 get no steering wheel shader record; those belong
// to a later growth of that owner.
//
// SWOFTY_CAP_STEERING_WHEEL_CLAMP=1 turns it on (off by default).
namespace steering_wheel_clamp_attach {

constexpr const char *NAME = "steering wheel shader record clamp";
constexpr uint32_t RECORDS = 26;
constexpr uintptr_t RVA = 0x2f42fa7;
constexpr uint8_t BYTES[] = {0x0f, 0xb6, 0xc9, 0x48, 0x39, 0xcf};

std::atomic<bool> reported{};

void clamp_walk(safetyhook::Context &c)
{
    const uint32_t count = uint32_t(c.rcx) & 0xff;
    if (count <= RECORDS)
        return;
    c.rcx = RECORDS;
    if (!reported.exchange(true))
        swofty::log("[cap] %s: a vehicle list of %u, more than the %u records the system holds; the cars past "
                    "record %u get no steering wheel shader record",
                    NAME, count, RECORDS, RECORDS - 1);
}

void install()
{
    char enabled[2]{};
    if (GetEnvironmentVariableA("SWOFTY_CAP_STEERING_WHEEL_CLAMP", enabled, sizeof enabled) != 1 || enabled[0] != '1')
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    const uintptr_t at = image_base() + RVA;
    std::array<cap::hooked::Extent, 1> extent{{{at, static_cast<uint32_t>(sizeof BYTES), 0}}};
    size_t a = 0, b = 0;
    if (!swofty::mem::readable(at, sizeof BYTES) || std::memcmp(reinterpret_cast<const void *>(at), BYTES, sizeof BYTES) ||
        cap::hooked::overlap(std::span(extent), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: site 0x%llx differs or is claimed", NAME, (unsigned long long)at);
        return;
    }
    auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), clamp_walk, safetyhook::MidHook::StartDisabled);
    if (!hook || hook->original_bytes().size() != sizeof BYTES) {
        swofty::log("[cap] %s refused: hook window differs at 0x%llx", NAME, (unsigned long long)at);
        return;
    }
    if (!hook->enable()) {
        // A worker can still be in a disabled hook's trampoline.
        held_ready().push_back(std::move(*hook));
        swofty::log("[cap] %s refused: the hook must enable", NAME);
        return;
    }
    claims().add(NAME, "exact Steam steering wheel shader builder loop bound", extent[0]);
    held_ready().push_back(std::move(*hook));
    swofty::log("[cap] %s attached: the builder keeps the system at %u records", NAME, RECORDS);
}

} // namespace steering_wheel_clamp_attach
