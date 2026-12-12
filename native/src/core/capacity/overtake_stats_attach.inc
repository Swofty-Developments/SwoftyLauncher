// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
namespace overtake_stats_attach {

namespace stats = cap::overtake_stats;

constexpr const char *NAME = "extended offline Grand Prix overtake stats guard";
std::atomic<bool> live = false;
std::atomic<bool> reported = false;

int64_t extended_gp_entrants()
{
    if (!live.load(std::memory_order_acquire))
        return 0;
    const auto entrants = runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed);
    if (!stats::extended_offline_gp(true, entrants))
        return 0;
    return swofty_core::apply::moments::session_mode_track().first == "grand_prix" ? entrants : 0;
}

// Career_GameValueOvertakes_Evaluate has two current-driver lookups. Each checks rdx == 0xff before both its direct
// row read and call to the vector sum. Returning to that existing path keeps saved totals and result validity.
void bound_live_row(safetyhook::Context &c)
{
    if (c.rdx < stats::STOCK_CARS || c.rdx >= stats::NO_VEHICLE)
        return;
    const auto entrants = extended_gp_entrants();
    if (!entrants)
        return;
    uintptr_t overtake = 0, begin = 0, end = 0;
    if (swofty::mem::read(c.rdi + 0x80, overtake) && overtake) {
        if (!swofty::mem::read(overtake + 0x48, begin) || !swofty::mem::read(overtake + 0x50, end))
            begin = end = 0;
    }
    const uint8_t id = uint8_t(c.rdx);
    c.rdx = stats::live_vehicle(true, entrants, id, begin, end);
    if (c.rdx == stats::NO_VEHICLE && !reported.exchange(true))
        swofty::log("[cap] OvertakeLog: offline GP high-slot live stats omitted (first missing vehicle %u, %lld racers)",
                    unsigned(id), (long long)entrants);
}

// The first eligibility branch in ScanPassedVehicles already advances to the next entrant when ZF is set.
void skip_untracked_ego(safetyhook::Context &c)
{
    constexpr uintptr_t ZERO_FLAG = 1 << 6;
    if (c.rflags & ZERO_FLAG)
        return;
    uint8_t id = stats::NO_VEHICLE;
    if (swofty::mem::read(c.rdi + 0x38, id) && stats::skip_scan_vehicle(id) && extended_gp_entrants())
        c.rflags |= ZERO_FLAG;
}

// The game maps 0xff to an empty contribution. Passing larger IDs into its 32-bit shift aliases lower IDs.
void bound_opponent_mask(safetyhook::Context &c)
{
    if (c.rcx >= stats::MASK_CARS && c.rcx < stats::NO_VEHICLE && extended_gp_entrants())
        c.rcx = stats::mask_vehicle(uint8_t(c.rcx));
}

constexpr uint8_t CHECK_VEHICLE[] = {0x48, 0x81, 0xfa, 0xff, 0x00, 0x00, 0x00};
constexpr uint8_t SCAN_ELIGIBILITY[] = {0x74, 0xea, 0x48, 0x8b, 0x8e, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t BUILD_MASK[] = {0xba, 0x01, 0x00, 0x00, 0x00};
struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn callback;
};
constexpr std::array<Site, 4> SITES{{
    {0xe5da2e, CHECK_VEHICLE, bound_live_row},
    {0xe5daf4, CHECK_VEHICLE, bound_live_row},
    {0x337af34, SCAN_ELIGIBILITY, skip_untracked_ego},
    {0x337affa, BUILD_MASK, bound_opponent_mask},
}};

void install()
{
    char enabled[2]{};
    if (GetEnvironmentVariableA("SWOFTY_CAP_GT3_OVERTAKE_GUARD", enabled, sizeof enabled) != 1 || enabled[0] != '1')
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    std::array<cap::hooked::Extent, SITES.size()> extents{};
    for (size_t i = 0; i < SITES.size(); ++i) {
        const auto &site = SITES[i];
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
    for (size_t i = 0; i < SITES.size(); ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), SITES[i].callback,
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != SITES[i].bytes.size()) {
            swofty::log("[cap] %s refused: hook window differs at 0x%llx", NAME, (unsigned long long)extents[i].at);
            return;
        }
        staged[i] = std::move(*hook);
    }
    bool enabled_all = true;
    for (auto &hook : staged)
        if (!hook.enable()) {
            enabled_all = false;
            break;
        }
    if (!enabled_all) {
        for (auto &hook : staged)
            (void)hook.disable();
        // A worker can still be in a disabled hook's trampoline.
        for (auto &hook : staged)
            held_ready().push_back(std::move(hook));
        swofty::log("[cap] %s refused: all four hooks must enable", NAME);
        return;
    }
    for (size_t i = 0; i < SITES.size(); ++i) {
        claims().add(NAME, "exact Steam overtake site", extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    live.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: both live lookup paths checked and live scanner guarded", NAME);
}

} // namespace overtake_stats_attach
