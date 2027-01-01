// Included by relocate.cpp after exact_attach.inc. SWOFTY_CAP_GT3_RULESET_ENTRIES=1 keeps the session rulesets'
// per-vehicle entries of vehicles 26 and up in the core (capacity/ruleset_entries_logic.hpp) on the exact Steam image.
//
// Each site below follows the game's `lea idx, [id + id*2]` with an access through [ruleset + idx*8 + disp] and
// reads or writes no idx after the accesses of that entry (each checked on Steam 26566308: the next write of idx comes
// before any other read, or idx only reaches a one-argument vcall as an unused rdx). The hook runs before the first
// such access: for an id from 26 on it adds the distance to the core's entries of that ruleset to idx, so the access
// and the ones after it in the block land on the core's entry, and an entry pointer the game makes there (the lap
// message and final lap readers pass it on) points into the core too. The sites: every end-of-session count of cars
// still running (bit 0) and the base tracked-vehicle getter/setter, the extra time marks (by position, and by id in
// the one-shot qualifying update), the final lap bool writes, the lap message readers, the debug and HUD text tests
// and the extra time getter, in every ruleset class. The base constructor's hook forgets a ruleset, so one built at
// the same address starts with fresh entries, and the two ruleset reset loops reset the core's final-lap bools and
// extra-time marks alongside the stock 26.
// Only a grown grid has a vehicle past 25 (the hooks leave every smaller index alone), and the bytes after the 26
// entries are never that vehicle's entry, so the guard does not wait for the mode: any ruleset that names one gets the
// core's entries.
namespace ruleset_entries_attach {

namespace re = cap::ruleset_entries;
using exact_attach::ExactBytes;
using exact_attach::ExactHook;

constexpr const char *NAME = "grown grid ruleset entries";
constexpr const char *ENV = "SWOFTY_CAP_GT3_RULESET_ENTRIES";

enum class Reg : uint8_t { rax, rbx, rcx, rdx, rsi, rdi, rbp, r8, r9, r10, r11, r12, r13, r14, r15 };
enum class Use : uint8_t { count, mark, fixup, ptr, pair, test, getter };

struct Site {
    uint32_t rva;
    uint8_t window;
    uint32_t lea;
    Reg base;
    Reg index;
    Use use;
    const char *what;
    std::array<uint8_t, 16> code;
};

constexpr std::array<Site, 42> SITES{{
    {0x2cd0d94,
     5,
     0x2cd0d8c,
     Reg::rcx,
     Reg::r9,
     Use::count,
     "Sess_Ruleset_IsSessionCompleteDefault",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xc9, 0x18}},
    {0x2ced4d4,
     5,
     0x2ced4cc,
     Reg::rax,
     Reg::r9,
     Use::count,
     "Game_SessionSystem_Tick_PauseFormationResults",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xc8, 0x18}},
    {0x2d11214,
     5,
     0x2d1120c,
     Reg::rsi,
     Reg::r8,
     Use::count,
     "Sess_AuCroRuleset_Get_CachedConditionViaVfunc208",
     {0x4f, 0x8d, 0x04, 0x49, 0x41, 0x0f, 0x94, 0xc1, 0x46, 0x22, 0x4c, 0xc6, 0x18}},
    {0x2d112b4,
     5,
     0x2d112ac,
     Reg::rcx,
     Reg::r9,
     Use::count,
     "Sess_AuCroRuleset_IsSessionComplete",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xc9, 0x18}},
    {0x2d1e0f4,
     5,
     0x2d1e0ec,
     Reg::rsi,
     Reg::r8,
     Use::count,
     "Sess_AverageSpeedChallengeRuleset_UpdateRunResultAndCheckEnd",
     {0x4f, 0x8d, 0x04, 0x49, 0x41, 0x0f, 0x94, 0xc1, 0x46, 0x22, 0x4c, 0xc6, 0x18}},
    {0x2d260c4,
     5,
     0x2d260bc,
     Reg::rsi,
     Reg::r8,
     Use::count,
     "Sess_DrChaRuleset_CheckEndAndBankScore",
     {0x4f, 0x8d, 0x04, 0x49, 0x41, 0x0f, 0x94, 0xc1, 0x46, 0x22, 0x4c, 0xc6, 0x18}},
    {0x2d28904,
     5,
     0x2d288fc,
     Reg::rsi,
     Reg::r9,
     Use::count,
     "Sess_EliminationRuleset_CheckEndCondition",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xce, 0x18}},
    {0x2d2b9f4,
     5,
     0x2d2b9ec,
     Reg::rsi,
     Reg::r9,
     Use::count,
     "Game_F1AMPRuleset_VSlot58",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xce, 0x18}},
    {0x2d2f314,
     5,
     0x2d2f30c,
     Reg::rsi,
     Reg::r9,
     Use::count,
     "Game_F1CGRaceRuleset_VSlot58",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xce, 0x18}},
    {0x2d34784,
     5,
     0x2d3477c,
     Reg::rsi,
     Reg::r8,
     Use::count,
     "Sess_OneShotQualifyingRuleset_Update",
     {0x4f, 0x8d, 0x04, 0x49, 0x41, 0x0f, 0x94, 0xc1, 0x46, 0x22, 0x4c, 0xc6, 0x18}},
    {0x2d36a04,
     5,
     0x2d369fc,
     Reg::rsi,
     Reg::r8,
     Use::count,
     "Sess_PursuitChallengeRuleset_CheckEndCondition",
     {0x4f, 0x8d, 0x04, 0x49, 0x41, 0x0f, 0x94, 0xc1, 0x46, 0x22, 0x4c, 0xc6, 0x18}},
    {0x2d36cc4,
     5,
     0x2d36cbc,
     Reg::rsi,
     Reg::r9,
     Use::count,
     "ruleset 0x142d346d0 (KB) end check",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xce, 0x18}},
    {0x2d3a794,
     5,
     0x2d3a78c,
     Reg::rsi,
     Reg::r9,
     Use::count,
     "Sess_RaceRuleset_IsSessionComplete",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xce, 0x18}},
    {0x2d482d4,
     5,
     0x2d482cc,
     Reg::rsi,
     Reg::r9,
     Use::count,
     "Sess_SessionRulesetInterface_VSlot118",
     {0x4f, 0x8d, 0x0c, 0x52, 0x41, 0x0f, 0x94, 0xc2, 0x46, 0x22, 0x54, 0xce, 0x18}},
    {0x2d6500b,
     6,
     0x2d65007,
     Reg::rax,
     Reg::r9,
     Use::count,
     "session 0x142d61d70 (KB) flag count",
     {0x4f, 0x8d, 0x0c, 0x49, 0x46, 0x0f, 0xb6, 0x4c, 0xc8, 0x18}},
    {0xe2957fd,
     5,
     0xe2957f9,
     Reg::rsi,
     Reg::rax,
     Use::mark,
     "Sess_Ruleset_SetVehicleTrackedInSessionEnd (.trace)",
     {0x48, 0x8d, 0x04, 0x7f, 0x0f, 0xb6, 0x4c, 0xc6, 0x18}},
    {0x2d2bb94,
     5,
     0x2d2bb90,
     Reg::rsi,
     Reg::rcx,
     Use::mark,
     "Game_F1AMPRuleset_SetupExtraTime",
     {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02}},
    {0x2d2f4b4,
     5,
     0x2d2f4b0,
     Reg::rsi,
     Reg::rcx,
     Use::mark,
     "Sess_F1CGRuleset_SetupExtraTime",
     {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02}},
    {0x2d30d14,
     5,
     0x2d30d10,
     Reg::rsi,
     Reg::rcx,
     Use::mark,
     "Sess_Ruleset_SetupExtraTime",
     {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02}},
    {0x2d45824,
     5,
     0x2d45820,
     Reg::rsi,
     Reg::rcx,
     Use::mark,
     "Sess_SessionRulesetInterface_VSlot75",
     {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02}},
    {0x2d483b4,
     5,
     0x2d483b0,
     Reg::rsi,
     Reg::rcx,
     Use::mark,
     "Sess_SessionRulesetInterface_VSlot118",
     {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02}},
    {0xe3d3e94,
     5,
     0xe3d3e90,
     Reg::rsi,
     Reg::rcx,
     Use::mark,
     "race extra time (.trace)",
     {0x48, 0x8d, 0x0c, 0x49, 0x80, 0x4c, 0xce, 0x18, 0x02}},
    {0x2d34887,
     5,
     0x2d34883,
     Reg::rsi,
     Reg::rax,
     Use::mark,
     "Sess_OneShotQualifyingRuleset_Update",
     {0x48, 0x8d, 0x04, 0x5b, 0x80, 0x4c, 0xc6, 0x18, 0x02}},
    {0x2d2006c,
     6,
     0x2d20068,
     Reg::rsi,
     Reg::rcx,
     Use::fixup,
     "Sess_Ruleset_FixupOnFinalLapStatusDefault",
     {0x48, 0x8d, 0x0c, 0x49, 0x32, 0x44, 0xce, 0x10, 0x24, 0x01}},
    {0x2d2c32c,
     6,
     0x2d2c328,
     Reg::rsi,
     Reg::rcx,
     Use::fixup,
     "F1AMP ruleset 0x142d29c60 (KB) final lap",
     {0x48, 0x8d, 0x0c, 0x49, 0x32, 0x44, 0xce, 0x10, 0x24, 0x01}},
    {0x2d2fe7c,
     6,
     0x2d2fe78,
     Reg::rsi,
     Reg::rcx,
     Use::fixup,
     "Game_F1CGRuleset_FixupOnFinalLapStatus",
     {0x48, 0x8d, 0x0c, 0x49, 0x32, 0x44, 0xce, 0x10, 0x24, 0x01}},
    {0x2d3b0cc,
     6,
     0x2d3b0c8,
     Reg::rsi,
     Reg::rcx,
     Use::fixup,
     "Sess_RaceRuleset_FixupOnFinalLapStatus",
     {0x48, 0x8d, 0x0c, 0x49, 0x32, 0x44, 0xce, 0x10, 0x24, 0x01}},
    {0x2d485ba,
     6,
     0x2d485b6,
     Reg::rsi,
     Reg::rcx,
     Use::fixup,
     "Sess_SessionRulesetInterface_VSlot84",
     {0x48, 0x8d, 0x0c, 0x7f, 0x32, 0x44, 0xce, 0x10, 0x24, 0x01}},
    {0x2d1d248,
     8,
     0x2d1d244,
     Reg::rsi,
     Reg::rax,
     Use::ptr,
     "Sess_AverageSpeedChallengeRuleset_OnEntrantLapEvent",
     {0x48, 0x8d, 0x04, 0x5b, 0x4c, 0x8d, 0x34, 0xc6, 0x49, 0x83, 0xc6, 0x08}},
    {0x2d2c505,
     8,
     0x2d2c501,
     Reg::rcx,
     Reg::r10,
     Use::ptr,
     "Game_F1AMPRuleset_VSlot13",
     {0x4c, 0x8d, 0x14, 0x52, 0x4a, 0x8d, 0x34, 0xd1, 0x48, 0x83, 0xc6, 0x08}},
    {0x2d30055,
     8,
     0x2d30051,
     Reg::rcx,
     Reg::r10,
     Use::ptr,
     "Game_F1CGRaceRuleset_OnEntrantMessage_UpdateSlotFlagPostBus",
     {0x4c, 0x8d, 0x14, 0x52, 0x4a, 0x8d, 0x34, 0xd1, 0x48, 0x83, 0xc6, 0x08}},
    {0x2d3b5a3,
     8,
     0x2d3b59f,
     Reg::rcx,
     Reg::rdx,
     Use::ptr,
     "race ruleset 0x142d38fc0 (KB) lap message",
     {0x48, 0x8d, 0x14, 0x40, 0x48, 0x8d, 0x34, 0xd1, 0x48, 0x83, 0xc6, 0x08}},
    {0x2d48478,
     8,
     0x2d48474,
     Reg::rdi,
     Reg::rcx,
     Use::ptr,
     "Sess_SessionRulesetInterface_VSlot73",
     {0x48, 0x8d, 0x0c, 0x76, 0x4c, 0x8d, 0x34, 0xcf, 0x49, 0x83, 0xc6, 0x08}},
    {0xe3d9275,
     8,
     0xe3d9271,
     Reg::rcx,
     Reg::r10,
     Use::ptr,
     "ruleset lap message (.trace 0x14e3d9220)",
     {0x4c, 0x8d, 0x14, 0x52, 0x4a, 0x8d, 0x34, 0xd1, 0x48, 0x83, 0xc6, 0x08}},
    {0xe3c6bec,
     6,
     0xe3c6be8,
     Reg::rcx,
     Reg::rdx,
     Use::pair,
     "ruleset bool read (.trace 0x14e3c6ba0)",
     {0x48, 0x8d, 0x14, 0x40, 0x44, 0x0f, 0xb6, 0x44, 0xd1, 0x08}},
    {0xe3c9355,
     6,
     0xe3c9351,
     Reg::rdi,
     Reg::rdx,
     Use::pair,
     "ruleset bool read (.trace 0x14e3c92f0)",
     {0x48, 0x8d, 0x14, 0x5b, 0x44, 0x0f, 0xb6, 0x44, 0xd7, 0x08}},
    {0x2d2c61b,
     5,
     0x2d2c617,
     Reg::rsi,
     Reg::rdx,
     Use::test,
     "Game_F1AMPRuleset_BuildDebugStatusText",
     {0x48, 0x8d, 0x14, 0x52, 0xf6, 0x44, 0xd6, 0x18, 0x01}},
    {0x2d3016b,
     5,
     0x2d30167,
     Reg::rsi,
     Reg::rdx,
     Use::test,
     "Game_F1CGRaceRuleset_BuildDebugStatusText",
     {0x48, 0x8d, 0x14, 0x52, 0xf6, 0x44, 0xd6, 0x18, 0x01}},
    {0x2d3b3bb,
     5,
     0x2d3b3b7,
     Reg::rsi,
     Reg::rdx,
     Use::test,
     "Sess_RaceRuleset_FormatTimeAndLapText",
     {0x48, 0x8d, 0x14, 0x52, 0xf6, 0x44, 0xd6, 0x18, 0x01}},
    {0x2d3cfeb,
     5,
     0x2d3cfe7,
     Reg::rsi,
     Reg::rax,
     Use::test,
     "Sess_RivalDuelChallengeRuleset_CheckEndCondition",
     {0x48, 0x8d, 0x04, 0x40, 0xf6, 0x44, 0xc6, 0x18, 0x01}},
    {0x2cd0dc7,
     5,
     0x2cd0dc3,
     Reg::rcx,
     Reg::rax,
     Use::getter,
     "Sess_Ruleset_IsVehicleTrackedInSessionEnd",
     {0x48, 0x8d, 0x04, 0x40, 0x0f, 0xb6, 0x44, 0xc1, 0x18}},
    {0x2cd19df,
     5,
     0x2cd19db,
     Reg::rsi,
     Reg::rax,
     Use::getter,
     "ruleset extra time flag getter 0x142ccf430 (KB)",
     {0x48, 0x8d, 0x04, 0x40, 0x0f, 0xb6, 0x44, 0xc6, 0x18}},
}};

// Sess_RaceRuleset_Ctor, the base constructor every ruleset runs: push r15 .. sub rsp, 0x28; mov rdi, rdx; mov rsi, rcx.
constexpr uint32_t CTOR = 0x2ccf800;
constexpr uint8_t CTOR_HEAD[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55};
constexpr uint8_t CTOR_BODY[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55,
                                 0x53, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89, 0xd7, 0x48, 0x89, 0xce};

// Sess_Ruleset_Reset (.trace bodies of 0x142cd0c70 and 0x142d30290) after their 26-entry reset loops.
constexpr uint32_t RESET_A_CHECK = 0xe292608, RESET_A = 0xe292610;
constexpr uint32_t RESET_B_CHECK = 0xe39f408, RESET_B = 0xe39f410;
constexpr uint8_t RESET_TAIL[] = {0x48, 0x3d, 0xa0, 0x02, 0x00, 0x00, 0x75, 0xd0, 0x8b, 0x81,
                                  0xb0, 0x02, 0x00, 0x00, 0x89, 0x81, 0xa8, 0x02, 0x00, 0x00};
constexpr uint8_t RESET_HEAD[] = {0x8b, 0x81, 0xb0, 0x02, 0x00, 0x00};

std::atomic<bool> live = false;
std::atomic<bool> said = false;
std::atomic<unsigned> made = 0;
std::mutex lock;
re::Store<8> store;

uintptr_t &reg(safetyhook::Context &c, Reg r)
{
    switch (r) {
    case Reg::rax:
        return c.rax;
    case Reg::rbx:
        return c.rbx;
    case Reg::rcx:
        return c.rcx;
    case Reg::rdx:
        return c.rdx;
    case Reg::rsi:
        return c.rsi;
    case Reg::rdi:
        return c.rdi;
    case Reg::rbp:
        return c.rbp;
    case Reg::r8:
        return c.r8;
    case Reg::r9:
        return c.r9;
    case Reg::r10:
        return c.r10;
    case Reg::r11:
        return c.r11;
    case Reg::r12:
        return c.r12;
    case Reg::r13:
        return c.r13;
    case Reg::r14:
        return c.r14;
    default:
        return c.r15;
    }
}

re::Extension *extension(uintptr_t owner)
{
    uintptr_t vtable = 0;
    if (!owner || !swofty::mem::read(owner, vtable))
        return nullptr;
    if (re::Extension *x = store.find(owner, vtable))
        return x;
    uint8_t flags = 0;
    if (!swofty::mem::read(owner + re::FIRST + re::FLAGS, flags))
        return nullptr;
    re::Extension &x = store.make(owner, vtable, flags);
    if (made.fetch_add(1) < 8)
        swofty::log("[cap] ruleset entries: ruleset %p (vtable %p, %lld racers) keeps the entries of vehicles 26 and up "
                    "in the core",
                    reinterpret_cast<void *>(owner), reinterpret_cast<void *>(vtable),
                    (long long)runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed));
    return &x;
}

template <size_t N> void redirect(safetyhook::Context &c)
{
    constexpr Site s = SITES[N];
    uintptr_t &index = reg(c, s.index);
    if (!re::redirects(index))
        return;
    const uintptr_t owner = reg(c, s.base);
    std::lock_guard<std::mutex> hold(lock);
    re::Extension *x = extension(owner);
    if (!x)
        return;
    const uint64_t id = index / re::STEP;
    index += re::index_shift(owner, *x);
    if (!said.exchange(true))
        swofty::log("[cap] ruleset entries: vehicle %llu's entry of ruleset %p is the core's (first at %s)",
                    (unsigned long long)id, reinterpret_cast<void *>(owner), s.what);
}

template <size_t... N> constexpr std::array<safetyhook::MidHookFn, sizeof...(N)> site_hooks(std::index_sequence<N...>)
{
    return {&redirect<N>...};
}

constexpr auto REDIRECTS = site_hooks(std::make_index_sequence<SITES.size()>());

void constructed(safetyhook::Context &c)
{
    std::lock_guard<std::mutex> hold(lock);
    store.forget(c.rcx);
}

void reset_entries(safetyhook::Context &c)
{
    uintptr_t vtable = 0;
    if (!c.rcx || !swofty::mem::read(c.rcx, vtable))
        return;
    std::lock_guard<std::mutex> hold(lock);
    if (re::Extension *x = store.find(c.rcx, vtable))
        x->reset();
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    std::vector<ExactBytes> checks{{CTOR, CTOR_BODY}, {RESET_A_CHECK, RESET_TAIL}, {RESET_B_CHECK, RESET_TAIL}};
    std::vector<ExactHook> hooks{
        {{CTOR, CTOR_HEAD}, constructed}, {{RESET_A, RESET_HEAD}, reset_entries}, {{RESET_B, RESET_HEAD}, reset_entries}};
    for (size_t i = 0; i < SITES.size(); ++i) {
        const Site &s = SITES[i];
        const size_t from = s.rva - s.lea;
        checks.push_back({s.lea, std::span(s.code.data(), from + s.window)});
        hooks.push_back({{s.rva, std::span(s.code.data() + from, s.window)}, REDIRECTS[i]});
    }
    if (!exact_attach::attach(NAME, checks, hooks))
        return;
    live.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: %zu entry sites, the base constructor and 2 reset loops", NAME, SITES.size());
}

} // namespace ruleset_entries_attach
