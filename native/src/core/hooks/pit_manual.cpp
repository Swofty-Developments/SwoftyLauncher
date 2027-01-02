#include "core/hooks/pit_manual.hpp"

#include "core/apply/moments.hpp"
#include "core/capacity/relocate.hpp"
#include "core/guards/on_demand.hpp"
#include "core/hooks/hooks.hpp"
#include "core/hooks/pit_manual_logic.hpp"
#include "core/runtime/runtime.hpp"
#include "core/runtime/settings.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstring>
#include <iterator>
#include <mutex>
#include <string>
#include <utility>

#include <windows.h>

// The manual pit stop and box release (pit_manual_logic.hpp has the rules). Nothing is hooked until an add-on first
// turns one of the two on; then every site below installs, or none does. The site_..._ManualStop... bindings sit where
// the game holds the answer of a read of the feature mask (rax points at the mask, or holds it): in Game_PitLane_UpdateMovement,
// the pit stop minigame update and its two cancels, the pit box, limit zone and control release handlers,
// Game_Pitlane_SetVehicleStatus, the tyre rule listener and one handover to the AI (KeepControl1). At each, for
// an enabled car, manual_pit_stops is set: in rax where it holds the mask, else in a copy rax is pointed at.
// A car the AI drives gets the game's own answer everywhere, so no handover back to the player is held up. The two
// other handovers that read the bit give the car back to the player and are not hooked.
//   ...MinigameStart     the posting of the two messages that start the minigame; skipped to ...MinigameStartEnd
//   ...ButtonAnswer      al = whether the PitStop input was pressed; set for press_for_me
//   ...ReleaseTraffic    al = Game_PitLane_IsReleaseBlockedBy; cleared for no_wait_ignore_traffic
//   ...ReleaseStartPrompt al = Game_VehicleAntiStallSystem_IsStartPromptActive; cleared for either no_wait

namespace swofty_core::hooks::pit_manual {

namespace {

namespace mem = swofty::mem;

Table table;
// Never destroyed, and made on first use: the units' initializers run in a fixed order.
Owners &owners()
{
    static auto *all = new Owners;
    return *all;
}

// Where the lane keeps each car's status, as last seen at a change of it.
std::atomic<uintptr_t> slots[CARS];

enum class Car : uint8_t { r12, r13, rbx, rbp, rdi, rsi, record, stack };

constexpr uintptr_t RECORD_CAR = 0x10a, STACK_CAR = 0x3a;
constexpr ULONGLONG VERDICT_MS = 50;

std::mutex verdict_lock;
ULONGLONG verdict_at = 0;
uint32_t verdict_cars = 0;
std::atomic<const char *> verdict_why{nullptr};

Session read_session(std::string &mode)
{
    Session s;
    s.room = runtime::online_career_in_room() || swofty_core::apply::moments::room_boot() ||
             swofty_core::apply::moments::race_room_boot();
    mode = swofty_core::apply::moments::current_mode("the manual pit stop");
    s.mode = mode;
    uintptr_t at = swofty::api->resolve("g_Sess_TyreRulesSessionType");
    uint32_t type = 0;
    if (at && mem::read(at, type) && type <= 64)
        s.session_type = int32_t(type);
    uint32_t humans = 0, local = 0;
    if (runtime::live_human_cars(humans, local)) {
        s.human_cars = humans;
        s.local_cars = local;
    }
    return s;
}

// The cars the operations may act on now, as a mask; read at most every VERDICT_MS.
uint32_t allowed_cars()
{
    std::lock_guard<std::mutex> g(verdict_lock);
    ULONGLONG now = GetTickCount64();
    if (verdict_at && now - verdict_at < VERDICT_MS)
        return verdict_cars;
    std::string mode;
    Session s = read_session(mode);
    const char *why = refusal(s);
    verdict_cars = *why ? 0 : *s.local_cars;
    verdict_at = now;
    if (const char *before = verdict_why.exchange(why); before != why && *why)
        swofty::log("[pit manual] no effect here: %s", why);
    return verdict_cars;
}

bool live(uint32_t car) { return car < CARS && (allowed_cars() >> car & 1u); }

std::optional<bool> player_has(uint32_t car)
{
    uint32_t mode = 0;
    if (session_control_mode(car, &mode) != SWOFTY_ASSET_OK)
        return std::nullopt;
    return has_wheel(true, mode);
}

void apply_status(uint32_t car, uint32_t status)
{
    auto drop = [car] {
        std::string addon = owners().sweep(table, car, [](const std::string &a) { return settings_addon_on(a.c_str()); });
        if (!addon.empty())
            swofty::log("[pit manual] car %u: the settings of %s are cleared, as it is off or has crashed", car, addon.c_str());
    };
    if (between_stops(table.status(car)))
        drop();
    table.on_status(car, status);
    if (between_stops(status))
        drop();
}

std::optional<uint32_t> status_now(uint32_t car)
{
    uintptr_t slot = car < CARS ? slots[car].load() : 0;
    uint32_t status = 0;
    if (slot && read_pit_slot(slot, status) && status <= 15)
        return status;
    return std::nullopt;
}

// A flashback, or the car leaving the session, moves its status without the game's status function. For the game's
// threads only.
void follow(uint32_t car)
{
    if (std::optional<uint32_t> status = status_now(car); status && table.due(car, *status))
        apply_status(car, *status);
}

// Whether the car's reads get the manual answer now.
bool answers(uint32_t car)
{
    follow(car);
    std::optional<bool> has;
    bool manual = table.answer(car, [&] { return has = player_has(car); }, [car] { return live(car); });
    if (has == false && table.first_takeover(car))
        swofty::log("[pit manual] car %u: the AI has it during a manual stop; the game handles the car as automatic until "
                    "it is handed back",
                    car);
    return manual;
}

bool drops_wait(uint32_t car, bool traffic)
{
    follow(car);
    return table.drops_wait(car, traffic, [car] { return player_has(car); }, [car] { return live(car); });
}

// The add-on the call came from, or "" when it is none that can be switched off.
std::string asking(const void *from)
{
    std::string dll;
    std::string addon = settings_addon(from, dll);
    return !addon.empty() && settings_addon_on(addon.c_str()) ? addon : std::string();
}

uint32_t car_of(const safetyhook::Context &c, Car from)
{
    uint8_t car = 0xff;
    switch (from) {
    case Car::r12:
        return uint32_t(c.r12 & 0xff);
    case Car::r13:
        return uint32_t(c.r13 & 0xff);
    case Car::rbx:
        return uint32_t(c.rbx & 0xff);
    case Car::rbp:
        return uint32_t(c.rbp & 0xff);
    case Car::rdi:
        return uint32_t(c.rdi & 0xff);
    case Car::rsi:
        return uint32_t(c.rsi & 0xff);
    case Car::record:
        return mem::read(c.rcx + RECORD_CAR, car) ? car : 0xff;
    case Car::stack:
        return mem::read(c.rsp + STACK_CAR, car) ? car : 0xff;
    }
    return 0xff;
}

// held: rax is the pointer to the mask, or already the mask's value.
enum class Held : uint8_t { pointer, value };

struct MaskSite {
    const char *binding;
    Car car;
    Held held = Held::pointer;
};

constexpr MaskSite MASK[] = {
    {"site_Game_PitLane_ManualStopMovement1", Car::record},
    {"site_Game_PitLane_ManualStopMovement2", Car::r12},
    {"site_Game_PitLane_ManualStopMovement3", Car::r12},
    {"site_Game_PitLane_ManualStopMovement4", Car::r12},
    {"site_Game_PitLane_ManualStopMovement5", Car::r12},
    {"site_Game_PitLane_ManualStopMovement6", Car::r12},
    {"site_Game_PitLane_ManualStopMovement7", Car::r12},
    {"site_Game_PitLane_ManualStopMovement8", Car::r12},
    {"site_Game_PitLane_ManualStopMovement9", Car::r12},
    {"site_Game_PitLane_ManualStopMovement10", Car::r12},
    {"site_Game_PitLane_ManualStopMovement11", Car::r12},
    {"site_Game_PitLane_ManualStopMovement12", Car::r12},
    {"site_Game_PitLane_ManualStopMovement13", Car::r12},
    {"site_Game_PitLane_ManualStopMovement14", Car::r12},
    {"site_Game_PitLane_ManualStopMovement15", Car::r12},
    {"site_Game_PitLane_ManualStopMovement16", Car::r12},
    {"site_Game_PitStopMg_ManualStopUpdate1", Car::rbp},
    {"site_Game_PitStopMg_ManualStopUpdate2", Car::rbp},
    {"site_Game_PitStopMg_ManualStopUpdate3", Car::rbp},
    {"site_Game_PitStopMg_ManualStopUpdate4", Car::rbp},
    {"site_Game_PitStopMg_ManualStopUpdate5", Car::rbp},
    {"site_Game_PitStopMg_ManualStopClear", Car::rbp},
    {"site_Game_PitStopMg_ManualStopClearMessage", Car::rbp},
    {"site_Game_PitLane_ManualStopEnterPitBox", Car::rbx},
    {"site_Game_PitLane_ManualStopEnterVehicle", Car::rdi, Held::value},
    {"site_Game_PitLane_ManualStopEnterLimitZone", Car::rsi, Held::value},
    {"site_Game_PitLane_ManualStopExitLimitZone", Car::rdi},
    {"site_Game_PitLane_ManualStopLimitZones1", Car::r13},
    {"site_Game_PitLane_ManualStopLimitZones2", Car::r13},
    {"site_Game_PitLane_ManualStopVehicleExiting", Car::rdi},
    {"site_Game_PitLane_ManualStopExitControlRelease", Car::rdi, Held::value},
    {"site_Game_PitLane_ManualStopEnterControlRelease", Car::rdi, Held::value},
    {"site_Game_VehicleProgressManager_ManualStopDroppedIn", Car::rbx},
    {"site_Game_PitLane_ManualStopStatusCount", Car::rdi},
    {"site_Game_PitLane_ManualStopStatusTime", Car::rdi},
    {"site_Game_PitLane_ManualStopKeepControl1", Car::rbx, Held::value},
    {"site_Sess_TyreRules_ManualStopPitStatus", Car::stack},
};

constexpr const char *START = "site_Game_PitStopMg_ManualStopMinigameStart";
constexpr const char *START_END = "site_Game_PitStopMg_ManualStopMinigameStartEnd";
constexpr const char *BUTTON = "site_Game_PitStopMg_ManualStopButtonAnswer";
constexpr const char *TRAFFIC = "site_Game_PitLane_ManualStopReleaseTraffic";
constexpr const char *PROMPT = "site_Game_PitLane_ManualStopReleaseStartPrompt";

constexpr size_t MASKS = std::size(MASK);
constexpr size_t SITES = MASKS + 4;

uintptr_t start_end = 0;

void answer_manual(safetyhook::Context &c, const MaskSite &site)
{
    uint32_t car = car_of(c, site.car);
    if (!answers(car))
        return;
    if (site.held == Held::value) {
        c.rax |= MANUAL_PIT_STOPS;
        return;
    }
    thread_local uint64_t mask[2];
    if (!mem::read(c.rax, mask))
        return;
    mask[0] |= MANUAL_PIT_STOPS;
    c.rax = reinterpret_cast<uintptr_t>(mask);
}

template <size_t I> void mask_site(safetyhook::Context &c) { answer_manual(c, MASK[I]); }

void minigame_start(safetyhook::Context &c)
{
    uint32_t car = car_of(c, Car::rbp);
    if (table.minigame(car) == Minigame::skip && answers(car))
        c.rip = start_end;
}

void button_answer(safetyhook::Context &c)
{
    uint32_t car = car_of(c, Car::rbp);
    if (table.minigame(car) == Minigame::press_for_me && answers(car))
        c.rax |= 1;
}

void release_traffic(safetyhook::Context &c)
{
    if (drops_wait(car_of(c, Car::r12), true))
        c.rax &= ~uintptr_t(0xff);
}

void release_prompt(safetyhook::Context &c)
{
    if (drops_wait(car_of(c, Car::r12), false))
        c.rax &= ~uintptr_t(0xff);
}

struct Site {
    const char *binding;
    void (*handler)(safetyhook::Context &);
};

template <size_t... I> constexpr void fill(Site *out, std::index_sequence<I...>)
{
    ((out[I] = {MASK[I].binding, &mask_site<I>}), ...);
}

struct Sites {
    Site at[SITES];
    constexpr Sites() : at{}
    {
        fill(at, std::make_index_sequence<MASKS>());
        at[MASKS] = {START, &minigame_start};
        at[MASKS + 1] = {BUTTON, &button_answer};
        at[MASKS + 2] = {TRAFFIC, &release_traffic};
        at[MASKS + 3] = {PROMPT, &release_prompt};
    }
};

constexpr Sites sites;

// Never destroyed: the game may still run a hooked instruction while the process exits.
safetyhook::MidHook *hooks()
{
    static auto *all = new safetyhook::MidHook[SITES];
    return all;
}

class ManualGuard final : public swofty_core::guards::OnDemandGuard {
    bool install() override
    {
        // on_status comes from car_live.cpp's hook; without it a change would land in the middle of a stop.
        if (!pit_status_hooked()) {
            swofty::log("[pit manual] unavailable: the pit status hook is not installed, so no change could wait for a "
                        "stop to end");
            return false;
        }
        // reset() comes from the rule manager's start; without it settings would outlive their session.
        if (!session_start_hooked()) {
            swofty::log("[pit manual] unavailable: the session start hook is not installed, so no setting could clear "
                        "with its session");
            return false;
        }
        uintptr_t at[SITES] = {};
        start_end = swofty::api->resolve(START_END);
        size_t done = !start_end
                          ? 0
                          : install_all(
                                SITES, [&](size_t i) { return at[i] = swofty::api->resolve(sites.at[i].binding); },
                                [&](size_t i) {
                                    auto h = safetyhook::MidHook::create(reinterpret_cast<void *>(at[i]), sites.at[i].handler,
                                                                         safetyhook::MidHook::StartDisabled);
                                    if (!h)
                                        return false;
                                    hooks()[i] = std::move(*h);
                                    uint32_t taken = uint32_t(hooks()[i].original_bytes().size());
                                    return !swofty_core::capacity::patched_by_plan(at[i], taken);
                                },
                                [](size_t i) { return hooks()[i].enable().has_value(); }, [](size_t i) { hooks()[i] = {}; });
        if (done == SITES && start_end) {
            swofty::log("[pit manual] %zu sites installed", SITES);
            return true;
        }
        swofty::log("[pit manual] unavailable on this build: %s", !start_end ? START_END : sites.at[done].binding);
        return false;
    }
};

ManualGuard guard;

int refuse_or_install(uint32_t car)
{
    if (!(allowed_cars() >> car & 1u))
        return SWOFTY_REFUSED;
    return guard.arm() ? SWOFTY_ASSET_OK : SWOFTY_ASSET_UNAVAILABLE;
}

}

int set_manual_stop(uint32_t car, uint32_t on, uint32_t minigame)
{
    if (car >= CARS || minigame > uint32_t(Minigame::skip))
        return SWOFTY_ASSET_INVALID;
    if (on) {
        if (int r = refuse_or_install(car); r != SWOFTY_ASSET_OK)
            return r;
    }
    bool before = table.requested(car);
    owners().manual(car, on ? asking(__builtin_return_address(0)) : std::string());
    table.set_manual(car, on != 0, Minigame(minigame));
    if (before != (on != 0))
        swofty::log("[pit manual] car %u: manual pit stop %s%s", car, on ? "on" : "off",
                    table.manual(car) == (on != 0) ? "" : " from its next pit entry");
    return SWOFTY_ASSET_OK;
}

int set_release(uint32_t car, uint32_t release)
{
    if (car >= CARS || release > uint32_t(Release::no_wait_ignore_traffic))
        return SWOFTY_ASSET_INVALID;
    if (release) {
        if (int r = refuse_or_install(car); r != SWOFTY_ASSET_OK)
            return r;
    }
    owners().release(car, release ? asking(__builtin_return_address(0)) : std::string());
    table.set_release(car, Release(release));
    return SWOFTY_ASSET_OK;
}

int read(uint32_t car, SwoftyManualStop *out)
{
    if (car >= CARS || !out || out->size < sizeof(SwoftyManualStop))
        return SWOFTY_ASSET_INVALID;
    uint32_t size = out->size;
    std::memset(out, 0, size);
    out->version = 1;
    out->size = size;
    out->on = table.requested(car);
    out->active = table.active(car, [car] { return player_has(car); }, [car] { return live(car); }, status_now(car));
    out->minigame = uint32_t(table.requested_minigame(car));
    out->release = uint32_t(table.release(car));
    out->allowed = allowed_cars() >> car & 1u;
    return SWOFTY_ASSET_OK;
}

void status_change_begins(uint32_t car, std::optional<uint32_t> before)
{
    // A pit entry after a flashback nothing read: the old stop's answer must not carry into this one.
    if (before && table.left_unseen(car, *before))
        apply_status(car, *before);
    table.change_begins();
}

void status_change_ends() { table.change_ends(); }

void on_status(uint32_t car, uint32_t status, uintptr_t slot)
{
    if (car >= CARS)
        return;
    slots[car] = slot;
    apply_status(car, status);
}

void addon_faulted(const std::string &addon) { owners().faulted(addon); }

void session_ended()
{
    for (auto &slot : slots)
        slot = 0;
    table.end_stops();
}

void reset()
{
    for (auto &slot : slots)
        slot = 0;
    table.reset_all();
    std::lock_guard<std::mutex> g(verdict_lock);
    verdict_at = 0;
}

}
