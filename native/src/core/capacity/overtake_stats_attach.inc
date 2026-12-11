// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
namespace overtake_stats_attach {

namespace stats = cap::overtake_stats;

constexpr std::array<uintptr_t, 2> SITES{0xe5da2e, 0xe5daf4};
constexpr uint8_t STOCK[] = {0x48, 0x81, 0xfa, 0xff, 0x00, 0x00, 0x00};
constexpr const char *NAME = "extended offline Grand Prix overtake stats guard";
std::atomic<bool> live = false;
std::atomic<bool> reported = false;

// Career_GameValueOvertakes_Evaluate has two current-driver lookups. Each checks rdx == 0xff before both its direct
// row read and call to the vector sum. Returning to that existing path keeps saved totals and result validity.
void bound_live_row(safetyhook::Context &c)
{
    if (!live.load(std::memory_order_acquire) || c.rdx < stats::STOCK_CARS || c.rdx >= stats::NO_VEHICLE)
        return;
    auto entrants = runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed);
    if (entrants <= stats::STOCK_CARS || entrants > cap::VEHICLES ||
        swofty_core::apply::moments::session_mode_track().first != "grand_prix")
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
        const uintptr_t at = image_base() + SITES[i];
        extents[i] = {at, sizeof STOCK, 0};
        size_t a = 0, b = 0;
        if (!swofty::mem::readable(at, sizeof STOCK) || std::memcmp(reinterpret_cast<const void *>(at), STOCK, sizeof STOCK) ||
            cap::hooked::overlap(std::span(extents).subspan(i, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: site 0x%llx differs or is claimed", NAME, (unsigned long long)at);
            return;
        }
    }

    std::array<safetyhook::MidHook, SITES.size()> staged;
    for (size_t i = 0; i < SITES.size(); ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), bound_live_row,
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != sizeof STOCK) {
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
        swofty::log("[cap] %s refused: both hooks must enable", NAME);
        return;
    }
    for (size_t i = 0; i < SITES.size(); ++i) {
        claims().add(NAME, "exact Steam evaluator site", extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    live.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: both live lookup paths checked", NAME);
}

} // namespace overtake_stats_attach
