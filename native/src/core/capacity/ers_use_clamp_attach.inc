// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The ERS use data system keeps two per-car tables inline in its children: 0x30-byte entries from +0x30 with the count
// at +0x540 (vtable 0x1457931e0, builders in slots 8 and 10), and 0x10-byte entries from +0x28 with the count at +0x1d8.
// Each holds 27 entries and its builder sets the count from the vehicle list, (end - begin) / 8 & 0xff, then fills the
// entries up to the count. With 28 cars and the safety car, entry 27 lands on the count and the byte loop index wraps
// forever on session enter. The hooks sit on the count stores and clamp the count to 27, so the cars past 26 get no ERS
// use entry; the entries past 26 belong to a later extension of those children. When the ERS use data plan applied
// (plans_ers_use_data.cpp), the 0x30-byte builders run as ports over extended entries and their thunks no longer reach
// the bodies these hooks sit in, so only the 0x10-byte table's store is clamped.
//
// SWOFTY_CAP_ERS_USE_CLAMP=1 turns it on (off by default).
namespace ers_use_clamp_attach {

constexpr const char *NAME = "ERS use data count clamp";
constexpr uint32_t ENTRIES = 27;
// The 0x10-byte table's builder (Steam 0x14c9cf560) appends one more entry after its fill, the first of the list at
// +0x1e8 (+0x170 to +0x1c8: entry `count` gets it, then the count goes up by one). Clamped to 27, that append writes
// entry 27, the count and the vehicle list pointer at +0x1e0; clamped to 26 it takes the last entry.
constexpr std::array<uint32_t, 3> LIMIT{ENTRIES, ENTRIES, ENTRIES - 1};

std::array<std::atomic<bool>, 3> reported{};

template <size_t SITE> void clamp_count(safetyhook::Context &c)
{
    const uint32_t count = uint32_t(c.rcx);
    if (count <= LIMIT[SITE])
        return;
    c.rcx = LIMIT[SITE];
    if (!reported[SITE].exchange(true))
        swofty::log("[cap] %s: a vehicle list of %u at site %zu, more than the %u entries the builder may fill; the cars "
                    "past entry %u get no ERS use entry",
                    NAME, count, SITE, LIMIT[SITE], LIMIT[SITE] - 1);
}

constexpr uint8_t STORE_WIDE[] = {0x89, 0x8e, 0x40, 0x05, 0x00, 0x00};
constexpr uint8_t STORE_NARROW[] = {0x89, 0x8e, 0xd8, 0x01, 0x00, 0x00};
struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn callback;
    bool grown_by_plan;
};
constexpr std::array<Site, 3> SITES{{
    {0xcc2685f, STORE_WIDE, clamp_count<0>, true},
    {0xcc283ff, STORE_WIDE, clamp_count<1>, true},
    {0xc9cf5d2, STORE_NARROW, clamp_count<2>, false},
}};

void install()
{
    char enabled[2]{};
    if (GetEnvironmentVariableA("SWOFTY_CAP_ERS_USE_CLAMP", enabled, sizeof enabled) != 1 || enabled[0] != '1')
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    const bool grown = cap::applied(cap::ers_use_data::plan);
    std::array<const Site *, SITES.size()> chosen{};
    size_t n = 0;
    for (const Site &site : SITES)
        if (!grown || !site.grown_by_plan)
            chosen[n++] = &site;
    std::array<cap::hooked::Extent, SITES.size()> extents{};
    for (size_t i = 0; i < n; ++i) {
        const auto &site = *chosen[i];
        const uintptr_t at = image_base() + site.rva;
        extents[i] = {at, static_cast<uint32_t>(site.bytes.size()), 0};
        size_t a = 0, b = 0;
        if (!swofty::mem::readable(at, site.bytes.size()) ||
            std::memcmp(reinterpret_cast<const void *>(at), site.bytes.data(), site.bytes.size()) ||
            cap::hooked::overlap(std::span(extents).subspan(i, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: site 0x%llx differs or is claimed", NAME, (unsigned long long)at);
            return;
        }
    }

    std::array<safetyhook::MidHook, SITES.size()> staged;
    for (size_t i = 0; i < n; ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), chosen[i]->callback,
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != chosen[i]->bytes.size()) {
            swofty::log("[cap] %s refused: hook window differs at 0x%llx", NAME, (unsigned long long)extents[i].at);
            return;
        }
        staged[i] = std::move(*hook);
    }
    bool enabled_all = true;
    for (size_t i = 0; i < n; ++i)
        if (!staged[i].enable()) {
            enabled_all = false;
            break;
        }
    if (!enabled_all) {
        for (size_t i = 0; i < n; ++i)
            (void)staged[i].disable();
        // A worker can still be in a disabled hook's trampoline.
        for (size_t i = 0; i < n; ++i)
            held_ready().push_back(std::move(staged[i]));
        swofty::log("[cap] %s refused: all %zu hooks must enable", NAME, n);
        return;
    }
    for (size_t i = 0; i < n; ++i) {
        claims().add(NAME, "exact Steam ERS use count store", extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    if (grown)
        swofty::log("[cap] %s attached: the ERS use data plan extends the 0x30-byte tables, so only the 0x10-byte "
                    "table's builder keeps its fill at 26 and its append at 27",
                    NAME);
    else
        swofty::log("[cap] %s attached: the 0x30-byte tables' builders keep their counts at 27, the 0x10-byte table's "
                    "its fill at 26 and its append at 27",
                    NAME);
}

} // namespace ers_use_clamp_attach
