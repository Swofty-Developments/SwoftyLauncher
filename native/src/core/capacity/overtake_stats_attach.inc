// Included by relocate.cpp after exact_attach.inc, to share the code-first Steam image and existing relocation-claim ledger.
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
    if (!exact_attach::switched_on("SWOFTY_CAP_GT3_OVERTAKE_GUARD"))
        return;
    std::array<exact_attach::ExactHook, SITES.size()> hooks{};
    for (size_t i = 0; i < SITES.size(); ++i)
        hooks[i] = {{SITES[i].rva, SITES[i].bytes}, SITES[i].callback};
    if (!exact_attach::attach(NAME, {}, hooks, "exact Steam overtake site"))
        return;
    live.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: both live lookup paths checked and live scanner guarded", NAME);
}

} // namespace overtake_stats_attach
