// Included by relocate.cpp to share the exact Steam image check and the relocation claim ledger. Two bounds guards for
// a grid past 26 cars in an offline Grand Prix (capacity/session_bounds_logic.hpp), each behind its own switch:
//
// SWOFTY_CAP_GT3_SPEED_TRAP_GUARD=1: Hud_SpeedTrap_OnSpeedRecorded fills a stack row per car and sorts them to show the
// player's trap place, which writes past its frame's locals once the list holds 27 cars. Past 26 the guard takes the
// place from the same speeds itself (Sess_LapTimes_GetCarData + 0x9c90, the same key and order as the game's sort)
// and resumes at the game's found path with the place in r9, or at its not-found path.
//
// SWOFTY_CAP_GT3_EXTRA_TIME_GUARD=1: the six extra time setups (the race's .trace body, the one-shot qualifying, F1CG
// and F1AMP rulesets and SessionRulesetInterface slots 75 and 118) set bit 1 of every participant's ruleset flag byte
// by position, and Sess_OneShotQualifyingRuleset_Update sets it by id up to 26. The ruleset declares 26 entries, so
// the guard skips each store from entry 26 on and the bytes past the array keep their values.
//
// Both leave every list of 26 or fewer cars to the game, and both need the exact Steam image.
namespace session_bounds_attach {

namespace sb = cap::session_bounds;

struct ExactBytes {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
};

struct ExactHook {
    ExactBytes window;
    safetyhook::MidHookFn callback;
};

int64_t extended_gp_entrants()
{
    const auto entrants = runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed);
    if (!sb::extended_grid(entrants))
        return 0;
    return swofty_core::apply::moments::session_mode_track().first == "grand_prix" ? entrants : 0;
}

bool switched_on(const char *env)
{
    char enabled[2]{};
    return GetEnvironmentVariableA(env, enabled, sizeof enabled) == 1 && enabled[0] == '1';
}

bool matches(const ExactBytes &b)
{
    const uintptr_t at = image_base() + b.rva;
    return swofty::mem::readable(at, b.bytes.size()) &&
           !std::memcmp(reinterpret_cast<const void *>(at), b.bytes.data(), b.bytes.size());
}

bool attach(const char *name, std::span<const ExactBytes> checks, std::span<const ExactHook> hooks)
{
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", name);
        return false;
    }
    for (const ExactBytes &b : checks)
        if (!matches(b)) {
            swofty::log("[cap] %s refused: the code at 0x%llx differs", name, (unsigned long long)(image_base() + b.rva));
            return false;
        }
    std::vector<cap::hooked::Extent> extents(hooks.size());
    for (size_t i = 0; i < hooks.size(); ++i) {
        const ExactBytes &w = hooks[i].window;
        extents[i] = {image_base() + w.rva, static_cast<uint32_t>(w.bytes.size()), 0};
        size_t a = 0, b = 0;
        if (!matches(w) || cap::hooked::overlap(std::span(extents).subspan(i, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: site 0x%llx differs or is claimed", name, (unsigned long long)extents[i].at);
            return false;
        }
    }
    std::vector<safetyhook::MidHook> staged;
    for (size_t i = 0; i < hooks.size(); ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), hooks[i].callback,
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != hooks[i].window.bytes.size()) {
            swofty::log("[cap] %s refused: hook window differs at 0x%llx", name, (unsigned long long)extents[i].at);
            return false;
        }
        staged.push_back(std::move(*hook));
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
        swofty::log("[cap] %s refused: not every hook enabled", name);
        return false;
    }
    for (size_t i = 0; i < staged.size(); ++i) {
        claims().add(name, "exact Steam site", extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    return true;
}

namespace speed_trap {

constexpr const char *NAME = "extended offline Grand Prix speed trap guard";
constexpr const char *ENV = "SWOFTY_CAP_GT3_SPEED_TRAP_GUARD";
constexpr uintptr_t CAR_DATA = 0x2f0ed80;
constexpr uintptr_t FOUND = 0x15273d7;
constexpr uintptr_t MISSING = 0x152748f;
constexpr uintptr_t LAP_TIMES = 0x2f0;
constexpr uintptr_t PLAYER_RECORD = 0x268;
constexpr uintptr_t PLAYER_ID = 0xd;
constexpr uintptr_t SPEED_ROW = 0x9c90;

// From the list's count (rax) through the found path's inc r9d: the count, the row loop, the sort and the id search.
constexpr uint8_t RANKING[] = {
    0x48, 0x8b, 0x86, 0xf8, 0x02, 0x00, 0x00, 0x48, 0x8b, 0x48, 0x30, 0x48, 0x2b, 0x48, 0x28, 0x48, 0x89, 0xc8, 0x48, 0xc1,
    0xe8, 0x03, 0xf7, 0xc1, 0xf8, 0x07, 0x00, 0x00, 0x0f, 0x84, 0x83, 0x00, 0x00, 0x00, 0x0f, 0xb6, 0xd8, 0x45, 0x31, 0xf6,
    0x66, 0x0f, 0x1f, 0x84, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46, 0x89, 0x74, 0xb4, 0x70, 0x48, 0x8b, 0x8e, 0xf0, 0x02, 0x00,
    0x00, 0x44, 0x89, 0xf2, 0xe8, 0x2c, 0x7a, 0x9e, 0x01, 0xc5, 0xf8, 0x10, 0x80, 0x90, 0x9c, 0x00, 0x00, 0xc5, 0xf8, 0x11,
    0x07, 0x49, 0xff, 0xc6, 0x48, 0x83, 0xc7, 0x10, 0x4c, 0x39, 0xf3, 0x75, 0xd4, 0x48, 0x8d, 0x14, 0x9c, 0x48, 0x83, 0xc2,
    0x70, 0x48, 0x8d, 0x4c, 0x24, 0x70, 0x4c, 0x8d, 0x8c, 0x24, 0xe0, 0x00, 0x00, 0x00, 0x49, 0x89, 0xd8, 0xe8, 0x67, 0x18,
    0x0f, 0x00, 0x48, 0x8b, 0x86, 0x68, 0x02, 0x00, 0x00, 0x0f, 0xb6, 0x40, 0x0d, 0x45, 0x31, 0xc9, 0x66, 0x0f, 0x1f, 0x84,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0x39, 0x44, 0x8c, 0x70, 0x74, 0x30, 0x49, 0xff, 0xc1, 0x4c, 0x39, 0xcb, 0x75, 0xf1,
    0xe9, 0xdb, 0x00, 0x00, 0x00, 0x44, 0x0f, 0xb6, 0xc0, 0x4a, 0x8d, 0x14, 0x84, 0x48, 0x83, 0xc2, 0x70, 0x48, 0x8d, 0x4c,
    0x24, 0x70, 0x4c, 0x8d, 0x8c, 0x24, 0xe0, 0x00, 0x00, 0x00, 0xe8, 0x1e, 0x18, 0x0f, 0x00, 0xe9, 0xb8, 0x00, 0x00, 0x00,
    0x41, 0xff, 0xc1};
// The not-found path's first store and Sess_LapTimes_GetCarData's entry (push rsi; sub rsp, 0x20; movzx r8d, dl).
constexpr uint8_t NOT_FOUND[] = {0xc7, 0x84, 0x24, 0xe0, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00};
constexpr uint8_t GET_CAR_DATA[] = {0x56, 0x48, 0x83, 0xec, 0x20, 0x44, 0x0f, 0xb6, 0xc2};
// movzx ebx, al; xor r14d, r14d: the row loop's head, with the car count in al.
constexpr uint8_t LOOP_HEAD[] = {0x0f, 0xb6, 0xd8, 0x45, 0x31, 0xf6};

using CarData = const uint8_t *(*)(uintptr_t, uint32_t);
std::atomic<bool> live = false;
std::atomic<bool> said = false;

void rank(safetyhook::Context &c)
{
    const auto cars = static_cast<uint8_t>(c.rax);
    if (!sb::speed_trap_overflows(cars) || !extended_gp_entrants())
        return;
    const uint64_t base = image_base();
    c.rip = base + MISSING;
    uintptr_t laps = 0, record = 0;
    uint8_t player = 0xff;
    if (!swofty::mem::read(c.rsi + LAP_TIMES, laps) || !laps || !swofty::mem::read(c.rsi + PLAYER_RECORD, record) ||
        !record || !swofty::mem::read(record + PLAYER_ID, player))
        return;
    const auto car_data = reinterpret_cast<CarData>(base + CAR_DATA);
    std::array<float, 255> speeds{};
    for (uint32_t i = 0; i < cars; i++) {
        const auto row = reinterpret_cast<uintptr_t>(car_data(laps, i)) + SPEED_ROW;
        uint32_t first = 0, third = 0;
        if (row == SPEED_ROW || !swofty::mem::read(row, first) || !swofty::mem::read(row + 8, third))
            return;
        speeds[i] = sb::speed_key(first, third);
    }
    const std::optional<uint32_t> place = sb::speed_trap_place(std::span(speeds.data(), cars), player);
    if (place) {
        c.r9 = *place;
        c.rip = base + FOUND;
    }
    if (!said.exchange(true))
        swofty::log("[cap] speed trap: ranked vehicle %u's trap speed among %u cars without the game's 26-row buffer (%s)",
                    unsigned(player), unsigned(cars), place ? "found" : "not in the list");
}

void install()
{
    if (!switched_on(ENV))
        return;
    const ExactBytes checks[] = {{0x152730f, RANKING}, {MISSING, NOT_FOUND}, {CAR_DATA, GET_CAR_DATA}};
    const ExactHook hooks[] = {{{0x1527331, LOOP_HEAD}, rank}};
    if (!attach(NAME, checks, hooks))
        return;
    live.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: a speed trap list past 26 cars is ranked by the core", NAME);
}

} // namespace speed_trap

namespace extra_time {

constexpr const char *NAME = "extended offline Grand Prix extra time guard";
constexpr const char *ENV = "SWOFTY_CAP_GT3_EXTRA_TIME_GUARD";
// lea rcx, [rcx + rcx*2]; or byte ptr [rsi + rcx*8 + 0x18], 2: the store, with the participant's position in rcx.
constexpr uint8_t BY_POSITION[] = {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02};
// The rest of the position loop: the next position from dl and the participant count from the vector at [rax].
constexpr uint8_t POSITION_LOOP[] = {0x0f, 0xb6, 0xca, 0x4c, 0x8b, 0x40, 0x10, 0x4c, 0x2b, 0x40, 0x08, 0x49,
                                     0xc1, 0xf8, 0x03, 0x89, 0xca, 0xfe, 0xc2, 0x49, 0x39, 0xc8, 0x77, 0xdf};
// lea rax, [rbx + rbx*2]; or byte ptr [rsi + rax*8 + 0x18], 2: the one-shot qualifying store, with the vehicle id in rbx.
constexpr uint8_t BY_ID[] = {0x48, 0x8d, 0x04, 0x5b, 0x80, 0x4c, 0xc6, 0x18, 0x02};
// movzx ebx, byte ptr [rax]; mov r13d, 0x10; cmp rbx, 0x1a: the id and its bound in front of it.
constexpr uint8_t ID_BOUND[] = {0x0f, 0xb6, 0x18, 0x41, 0xbd, 0x10, 0x00, 0x00, 0x00, 0x48, 0x83, 0xfb, 0x1a};

enum class Index : uint8_t { rcx, rbx };

struct Store {
    uintptr_t rva;
    Index index;
    const char *what;
};

// Game_F1AMPRuleset_SetupExtraTime, Sess_F1CGRuleset_SetupExtraTime, Sess_Ruleset_SetupExtraTime (the one-shot
// qualifying ruleset's), SessionRulesetInterface slots 75 and 118, the race's body in .trace (Sess_RaceRuleset_SetupExtraTime
// tail-jumps to it once a car has finished) and Sess_OneShotQualifyingRuleset_Update.
constexpr std::array<Store, 7> STORES{{
    {0x2d2bb90, Index::rcx, "F1AMP extra time"},
    {0x2d2f4b0, Index::rcx, "F1CG extra time"},
    {0x2d30d10, Index::rcx, "one-shot qualifying extra time"},
    {0x2d45820, Index::rcx, "SessionRulesetInterface slot 75"},
    {0x2d483b0, Index::rcx, "SessionRulesetInterface slot 118"},
    {0xe3d3e90, Index::rcx, "race extra time"},
    {0x2d34883, Index::rbx, "one-shot qualifying update"},
}};
constexpr uintptr_t ID_BOUND_RVA = 0x2d34826;
constexpr size_t WINDOW = sizeof BY_POSITION;
static_assert(sizeof BY_ID == WINDOW);

std::atomic<bool> live = false;
std::atomic<bool> said = false;

template <size_t N> void skip(safetyhook::Context &c)
{
    constexpr Store s = STORES[N];
    const uint64_t index = s.index == Index::rcx ? c.rcx : c.rbx;
    if (!sb::past_ruleset_entries(index) || !extended_gp_entrants())
        return;
    c.rip = image_base() + s.rva + WINDOW;
    if (!said.exchange(true))
        swofty::log("[cap] extra time: left ruleset %p's bytes past its 26 entries alone (%s, entry %llu)",
                    reinterpret_cast<void *>(c.rsi), s.what, (unsigned long long)index);
}

template <size_t... N> constexpr std::array<safetyhook::MidHookFn, sizeof...(N)> skips(std::index_sequence<N...>)
{
    return {&skip<N>...};
}

constexpr auto SKIPS = skips(std::make_index_sequence<STORES.size()>());

void install()
{
    if (!switched_on(ENV))
        return;
    std::vector<ExactBytes> checks{{ID_BOUND_RVA, ID_BOUND}};
    std::vector<ExactHook> hooks;
    for (size_t i = 0; i < STORES.size(); ++i) {
        const Store &s = STORES[i];
        if (s.index == Index::rcx) {
            hooks.push_back({{s.rva, BY_POSITION}, SKIPS[i]});
            checks.push_back({s.rva + WINDOW, POSITION_LOOP});
        } else {
            hooks.push_back({{s.rva, BY_ID}, SKIPS[i]});
        }
    }
    if (!attach(NAME, checks, hooks))
        return;
    live.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: %zu ruleset flag stores keep to the 26 entries", NAME, STORES.size());
}

} // namespace extra_time

void install()
{
    speed_trap::install();
    extra_time::install();
}

} // namespace session_bounds_attach
