// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The race's distinct teams (0x1407c4330, team_list_logic.hpp) go into a caller's 0x70-byte stack block, 26 slots with
// the count at +0x68, appended with no bound: the 27th team lands on the count, and the next append goes to the slot
// that team's key names, anywhere on the stack. It only fills during a race session (type 0xf to 0x11). Two callers:
//
// Vm_HudEventTRViewModel_Init_PerCarRowNodes (block at rsp+0x160 of a 0x1e8 frame) reads team [row index] for each car
// row while the index is below the count, the default team 0x145672f60 past it. The hooks build the whole list on the
// core (a team per vehicle), fill the stack block with its first 26, and read each row's team from the core list, so
// rows past the 26th team keep their team.
//
// Game_GridSetup_BuildShuffledOrderMt19937 (block at rsp+0x50) gives the first car of each team a place first, walking
// the teams in order while the index is below both the team count and the count of its 26-slot pick list, then places
// every other car. Its walk stops at 26, so the hook keeps the first 26 sorted teams. It then writes every entrant's id
// into a second 26-slot block on its stack (rsp+0xc0, count at +0x128) and copies that into a 0x70-byte order block on
// its grid system (+0x2d0): from 27 entrants both overflow, so past 26 entrants the hook returns as the function does
// for a session it does not apply to, and the order block keeps its last contents. Building that order past 26 entrants
// belongs to a growth of the grid system's order block and its other writers.
//
// A mid hook on the builder's append keeps any other caller at 26 teams.
//
// SWOFTY_CAP_TEAM_LIST=1 turns it on (off by default), on the Steam 1.0.145 image only.
namespace team_list_attach {

namespace tl = cap::team_list;

constexpr const char *NAME = "team list";

constexpr uintptr_t HUD_BUILD_RVA = 0x15096cd;
constexpr uintptr_t HUD_AFTER_BUILD_RVA = 0x15096d2;
constexpr uintptr_t HUD_READ_RVA = 0x1509c62;
constexpr uintptr_t HUD_AFTER_READ_RVA = 0x1509c7f;
constexpr uintptr_t HUD_DEFAULT_TEAM_RVA = 0x5672f60;
constexpr uint64_t HUD_BLOCK = 0x160;
constexpr uintptr_t GRID_BUILD_RVA = 0x2d48c2a;
constexpr uintptr_t GRID_AFTER_BUILD_RVA = 0x2d48c2f;
constexpr uintptr_t GRID_NOT_BUILT_RVA = 0x2d48d14;
constexpr uintptr_t APPEND_RVA = 0x7c43c4;
constexpr uintptr_t APPEND_NEXT_RVA = 0x7c43d2;

constexpr uint8_t CALL_BUILDER_FROM_HUD[] = {0xe8, 0x5e, 0xac, 0x2b, 0xff};
constexpr uint8_t HUD_READ[] = {0x48, 0x39, 0x84, 0x24, 0xc8, 0x01, 0x00, 0x00, 0x48, 0x8d, 0x84, 0x84, 0x60, 0x01, 0x00,
                                0x00, 0x48, 0x8d, 0x0d, 0xe7, 0x92, 0x16, 0x04, 0x48, 0x0f, 0x46, 0xc1, 0x8b, 0x00};
constexpr uint8_t HUD_AFTER_READ[] = {0x89, 0x84, 0x24, 0xc8, 0x00, 0x00, 0x00};
constexpr uint8_t CALL_BUILDER_FROM_GRID[] = {0xe8, 0x01, 0xb7, 0xa7, 0xfd};
constexpr uint8_t GRID_AFTER_BUILD[] = {0x48, 0x8b, 0x74, 0x2b, 0x20};
constexpr uint8_t GRID_NOT_BUILT[] = {0x31, 0xc0, 0x48, 0x81, 0xc4, 0x98, 0x31, 0x00, 0x00};
constexpr uint8_t APPEND[] = {0x44, 0x89, 0x02, 0x4c, 0x8b, 0x46, 0x68};
constexpr uint8_t APPEND_NEXT[] = {0x48, 0x05, 0x88, 0x00, 0x00, 0x00};

struct Race {
    tl::List teams;
    size_t entrants = 0;
};

template <typename T> T at(uintptr_t p) { return *reinterpret_cast<const T *>(p); }

// The builder's own walk: the game's session list (its +0x1030 owner, vtable slot 0x90), the current session if it is a
// race, and its entrant records.
bool collect(uintptr_t game, Race &r)
{
    r = {};
    if (!game)
        return false;
    const uintptr_t owner = game + 0x1030;
    using Sessions = uintptr_t (*)(uintptr_t);
    const uintptr_t sessions = reinterpret_cast<Sessions>(at<uintptr_t>(at<uintptr_t>(owner) + 0x90))(owner);
    if (!sessions || !at<uintptr_t>(sessions + 0x220))
        return false;
    const uintptr_t first = at<uintptr_t>(sessions + 0x220);
    const uint64_t current = at<uint32_t>(sessions + 0x238);
    if ((at<uintptr_t>(sessions + 0x228) - first) / 0xa0 <= current)
        return false;
    const uintptr_t session = first + current * 0xa0;
    if (at<uint32_t>(session + 8) - 0xf > 2)
        return false;
    for (uintptr_t e = at<uintptr_t>(session + 0x20); e != at<uintptr_t>(session + 0x28); e += tl::ENTRANT_SIZE) {
        tl::add(r.teams, at<uint32_t>(e + tl::ENTRANT_TEAM));
        r.entrants++;
    }
    tl::sort(r.teams);
    return true;
}

void fill(uintptr_t block, const tl::List &teams)
{
    tl::fill_stock(teams, reinterpret_cast<uint32_t *>(block),
                   *reinterpret_cast<uint64_t *>(block + tl::STOCK_COUNT_OFFSET));
}

std::atomic<int64_t> hud_logged{-1}, grid_logged{-1};
std::atomic<bool> append_logged{false};

void log_count(std::atomic<int64_t> &last, const char *who, const Race &r, const char *what)
{
    const int64_t key = int64_t(r.teams.count) << 16 | int64_t(r.entrants);
    if (last.exchange(key) != key)
        swofty::log("[cap] %s: %s: %zu team(s) of %zu entrant(s)%s%s", NAME, who, r.teams.count, r.entrants,
                    *what ? "; " : "", what);
}

struct HudRows {
    uintptr_t block = 0;
    tl::List teams;
};
thread_local HudRows hud;

void hud_build(safetyhook::Context &c)
{
    Race r;
    collect(c.rcx, r);
    fill(c.rdx, r.teams);
    hud.block = c.rdx;
    hud.teams = r.teams;
    c.rax = c.rdx;
    c.rip = image_base() + HUD_AFTER_BUILD_RVA;
    log_count(hud_logged, "HUD team rows", r,
              r.teams.count > tl::STOCK_SLOTS ? "the rows past the 26th team read the core list" : "");
}

void hud_read(safetyhook::Context &c)
{
    const uint64_t index = uint32_t(c.rax);
    const uintptr_t block = c.rsp + HUD_BLOCK;
    const uint32_t fallback = at<uint32_t>(image_base() + HUD_DEFAULT_TEAM_RVA);
    if (hud.block == block)
        c.rax = index < hud.teams.count ? hud.teams.keys[index] : fallback;
    else
        c.rax = index < at<uint64_t>(block + tl::STOCK_COUNT_OFFSET) ? at<uint32_t>(block + index * 4) : fallback;
    c.rip = image_base() + HUD_AFTER_READ_RVA;
}

void grid_build(safetyhook::Context &c)
{
    Race r;
    collect(c.rcx, r);
    if (r.entrants > tl::STOCK_SLOTS) {
        log_count(grid_logged, "shuffled grid order", r, "more entrants than the 26 slots of its order, not built");
        c.rip = image_base() + GRID_NOT_BUILT_RVA;
        return;
    }
    fill(c.rdx, r.teams);
    c.rax = c.rdx;
    c.rip = image_base() + GRID_AFTER_BUILD_RVA;
    log_count(grid_logged, "shuffled grid order", r, "");
}

void append(safetyhook::Context &c)
{
    if (at<uint64_t>(c.rsi + tl::STOCK_COUNT_OFFSET) < tl::STOCK_SLOTS)
        return;
    c.r8 = at<uint64_t>(c.rsi + tl::STOCK_COUNT_OFFSET);
    c.rip = image_base() + APPEND_NEXT_RVA;
    if (!append_logged.exchange(true))
        swofty::log("[cap] %s: another caller's list is full at 26 teams; the teams past it are left out", NAME);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_TEAM_LIST"))
        return;
    const exact_attach::ExactBytes checks[] = {{HUD_READ_RVA, HUD_READ},
                                               {HUD_AFTER_READ_RVA, HUD_AFTER_READ},
                                               {GRID_AFTER_BUILD_RVA, GRID_AFTER_BUILD},
                                               {GRID_NOT_BUILT_RVA, GRID_NOT_BUILT},
                                               {APPEND_NEXT_RVA, APPEND_NEXT}};
    const exact_attach::ExactHook hooks[] = {{{HUD_BUILD_RVA, CALL_BUILDER_FROM_HUD}, hud_build},
                                             {{HUD_READ_RVA, std::span(HUD_READ).first(8)}, hud_read},
                                             {{GRID_BUILD_RVA, CALL_BUILDER_FROM_GRID}, grid_build},
                                             {{APPEND_RVA, APPEND}, append}};
    if (!exact_attach::attach(NAME, checks, hooks))
        return;
    swofty::log("[cap] %s attached: the HUD's team rows read a list of %zu, the shuffled grid keeps 26 of them", NAME,
                tl::SLOTS);
}

} // namespace team_list_attach
