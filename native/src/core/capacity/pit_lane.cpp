#include "core/capacity/pit_lane_logic.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/pit_system_pairs.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/loader/hook_install.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/mem.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>

// The hooks the pit lane plans need besides their accessors (plans_pit.hpp). They go on before the plans apply, so a
// build where one cannot go on never applies its plan, and each one runs the stock code until its plan has applied.
//
// Game_PitLane_Ctor: with the system plan, after the constructor has made the 27 stock car states, the hook makes the
// car states of vehicles 27 and up in the extension the ready hook zeroed (pit_system_pairs.hpp): through the allocator
// the stock pairs share, with the constructor's initial values. A system whose allocation the ready hook did not see,
// or whose stock pairs disagree, gets none, and its readers of vehicles 27 and up read null.
//
// Game_PitLaneSystem_Release: the stock body frees the 27 stock car states; the hook frees the extension's first.
//
// Game_PitLane_SetPitCrewReady: the 'pitstop_crewready' handler is a jmp into a .data1 body that reads the vehicle's
// record from the stock pairs with no bound, so for vehicle 27 and up it would write through the manager's own members.
// The hook runs the stock body for vehicles 0..26. For vehicles 27 and up it does what the body does through the
// manager plan's extension (record +0x104 = 1, and garage state 2 for the record's garage slot when the slot is one of
// the 14 stock words); it leaves out the body's channel log lines and its protector store, and without the manager
// plan it leaves the vehicle alone.
//
// Game_PitLane_UnsubscribeAndFreeCrewData: the stock body frees the manager's vehicle records through the 27 stock
// pairs. With the manager plan, Game_PitLane_AssignGarageIndices makes a record for every vehicle id, so the hook first
// frees the records in the extension pairs (27 and up) the way the stock body frees one (its two spline sub-objects,
// then the record, each through its own allocator's slot 7) and clears those pairs. It only touches a manager the
// plan's ready hook saw allocated.
//
// SWOFTY_CAP_PIT_SYSTEM=0 turns the system hooks off (and both plans with them); the manager's hook goes on only with
// SWOFTY_CAP_PIT_MANAGER=1, which its plan needs.

namespace {

namespace cap = swofty_core::capacity;
namespace pit = swofty_core::capacity::pit;
namespace pl = swofty_core::capacity::pit_lane;

constexpr const char *CTOR = "Game_PitLane_Ctor";
constexpr const char *CREW_READY = "Game_PitLane_SetPitCrewReady";
constexpr const char *RELEASE = "Game_PitLaneSystem_Release";
constexpr const char *UNSUBSCRIBE = "Game_PitLane_UnsubscribeAndFreeCrewData";
constexpr size_t ALLOC_SLOT = 3;
constexpr size_t FREE_SLOT = 7;

safetyhook::InlineHook h_ctor;
safetyhook::InlineHook h_crew;
safetyhook::InlineHook h_release;
safetyhook::InlineHook h_unsubscribe;
std::atomic<bool> said_vehicle{false};
std::atomic<bool> said_slot{false};

// One proof per live system. A refused release leaves its slot quarantined, because the native destructor still runs
// and the address may come back for a later system.
struct PairOwner {
    pit::SystemPairLifetime lifetime;
    pit::SystemPairOwnerProof proof;
    uint32_t size = 0;
    bool quarantined = false;
};
std::array<PairOwner, 4> pair_owners;
std::mutex pair_owner_mutex;

void pair_owner_ready(void *owner, uint32_t size)
{
    std::scoped_lock lock(pair_owner_mutex);
    for (const auto &slot : pair_owners)
        if (slot.proof.owner == owner) {
            swofty::log("[pit] capacity: the system %p was allocated twice without a release", owner);
            return;
        }
    for (auto &slot : pair_owners) {
        if (slot.proof.owner || slot.quarantined)
            continue;
        slot.proof = slot.lifetime.ready({static_cast<std::byte *>(owner), size});
        if (slot.proof.owner)
            slot.size = size;
        return;
    }
    swofty::log("[pit] capacity: no car state slot for the system %p; its vehicles 27 and up get no car state", owner);
}

// The car states come from the stock pairs' allocator through its own vtable, the calls Game_PitLane_Ctor makes for
// vehicles 0 to 26 (+0x18 with 0x28 bytes, 16-aligned) and Game_PitLaneSystem_Release makes to free them (+0x38).
void *allocate_pair(void *allocator, size_t size, size_t alignment)
{
    using AllocFn = void *(*)(void *, size_t, size_t);
    AllocFn fn = (*reinterpret_cast<AllocFn **>(allocator))[ALLOC_SLOT];
    return fn(allocator, size, alignment);
}

void free_with(void *alloc, void *p)
{
    using FreeFn = void (*)(void *, void *);
    FreeFn fn = (*reinterpret_cast<FreeFn **>(alloc))[FREE_SLOT];
    fn(alloc, p);
}

void release_pair(void *allocator, void *state) { free_with(allocator, state); }

bool pair_writable(void *address, size_t size)
{
    return runtime::pages::writable_in_region(reinterpret_cast<uintptr_t>(address), size);
}

void pair_owner_constructed(void *owner, void *made)
{
    std::scoped_lock lock(pair_owner_mutex);
    for (auto &slot : pair_owners) {
        if (slot.proof.owner != owner)
            continue;
        if (!runtime::pages::readable_now(reinterpret_cast<uintptr_t>(owner), pit::SYSTEM_SIZE))
            return;
        const auto whole = std::span{static_cast<const std::byte *>(owner), size_t(slot.size)};
        void *allocator = pit::stock_pair_allocator(whole);
        if (!allocator) {
            swofty::log("[pit] capacity: no car states for vehicles 27 and up in the system %p: its stock pairs do not "
                        "share one allocator",
                        owner);
            return;
        }
        pit::PairFault fault;
        const size_t aligned = pit::stock_states_aligned(whole, pit::STATE_ALIGNMENT);
        if (slot.lifetime.constructed(slot.proof, made, {allocator, allocate_pair, release_pair, pair_writable}, &fault))
            swofty::log("[pit] capacity: made %zu car states for vehicles 27 and up in the system %p (%zu of the %u stock "
                        "states are 16-aligned)",
                        pit::EXTRA_PAIRS, owner, aligned, pit::STOCK_VEHICLES);
        else
            swofty::log("[pit] capacity: no car states for vehicles 27 and up in the system %p: %s (vehicle %u, %p; "
                        "constructor result %p, allocator %p, %zu of the %u stock states 16-aligned)",
                        owner, pit::failure_text(fault.what), fault.id, fault.value, made, allocator, aligned,
                        pit::STOCK_VEHICLES);
        return;
    }
    swofty::log("[pit] capacity: the system %p was constructed without its allocation seen; vehicles 27 and up get no "
                "car state",
                owner);
}

void pair_owner_release(void *owner)
{
    std::scoped_lock lock(pair_owner_mutex);
    for (auto &slot : pair_owners) {
        if (slot.proof.owner != owner)
            continue;
        const bool released = slot.lifetime.release(slot.proof);
        if (!released)
            swofty::log("[pit] capacity: the car states of vehicles 27 and up in the system %p did not match at release; "
                        "left allocated",
                        owner);
        slot.quarantined = !released;
        slot.proof = {};
        slot.size = 0;
        return;
    }
}

uint8_t *bytes(void *p) { return static_cast<uint8_t *>(p); }

template <class T> T read(void *base, uint32_t offset)
{
    T v;
    std::memcpy(&v, bytes(base) + offset, sizeof v);
    return v;
}

template <class T> void write(void *base, uint32_t offset, T v) { std::memcpy(bytes(base) + offset, &v, sizeof v); }

void *ctor_entry(void *self, void *alloc)
{
    void *made = h_ctor.call<void *>(self, alloc);
    if (self && cap::applied(pit::system_plan))
        pair_owner_constructed(self, made);
    return made;
}

void release_entry(void *sys)
{
    if (sys && cap::applied(pit::system_plan))
        pair_owner_release(sys);
    h_release.call<void>(sys);
}

// Grown managers the ready hook saw and the release hook has not freed yet. A manager lives for a session, so a few
// slots hold every live one; a slot taken over when all are in use leaves that manager's extension records to leak.
std::array<std::atomic<void *>, 8> grown_managers{};
std::atomic<size_t> grown_next{0};

bool take_grown(void *mgr)
{
    for (auto &slot : grown_managers) {
        void *want = mgr;
        if (slot.compare_exchange_strong(want, nullptr))
            return true;
    }
    return false;
}

void zero(void *p, uint32_t offset, size_t n) { std::memset(bytes(p) + offset, 0, n); }

void free_spline(void *alloc, void *spline)
{
    void *points = read<void *>(spline, 0x10);
    write<void *>(spline, 0x18, points);
    if (points)
        free_with(read<void *>(spline, 0x08), points);
    zero(spline, 0x10, 0x18);
    void *extra = read<void *>(spline, 0x30);
    write<void *>(spline, 0x38, extra);
    if (extra)
        free_with(read<void *>(spline, 0x28), extra);
    zero(spline, 0x30, 0x18);
    free_with(alloc, spline);
}

void free_record(void *alloc, void *record)
{
    constexpr uint32_t SPLINES[][2] = {{0x128, 0x120}, {0x118, 0x110}};
    for (const auto &at : SPLINES) {
        void *spline = read<void *>(record, at[0]);
        void *spline_alloc = read<void *>(record, at[1]);
        if (spline && spline_alloc)
            free_spline(spline_alloc, spline);
    }
    free_with(alloc, record);
}

void unsubscribe_entry(void *mgr)
{
    if (mgr && cap::applied(pit::manager_plan) && take_grown(mgr)) {
        uint32_t freed = 0;
        for (uint32_t v = pit::STOCK_VEHICLES; v < cap::VEHICLES; v++) {
            void *pair = cap::ext::slot(pit::manager_plan, 0, reinterpret_cast<uint64_t>(mgr), v);
            if (!pair)
                break;
            void *alloc = read<void *>(pair, 0);
            void *record = read<void *>(pair, 8);
            if (alloc && record) {
                free_record(alloc, record);
                freed++;
            }
            write<void *>(pair, 0, nullptr);
            write<void *>(pair, 8, nullptr);
        }
        static std::atomic<int> said{0};
        if (said.fetch_add(1) < 4)
            swofty::log("[pit] capacity: freed %u vehicle records in the extension of manager %p", freed, mgr);
    }
    h_unsubscribe.call<void>(mgr);
}

uint64_t crew_ready_entry(void *mgr, const void *msg)
{
    if (!mgr || !msg)
        return h_crew.call<uint64_t>(mgr, msg);
    const pl::CrewReadyShape stock{};
    uint8_t vehicle = static_cast<const uint8_t *>(msg)[0x10];
    if (pl::crew_ready_record(stock, vehicle).record)
        return h_crew.call<uint64_t>(mgr, msg);
    void *pair = cap::applied(pit::manager_plan) ? cap::ext::slot(pit::manager_plan, 0, reinterpret_cast<uint64_t>(mgr), vehicle)
                                                 : nullptr;
    if (!pair) {
        if (!said_vehicle.exchange(true))
            swofty::log("[pit] capacity: crew ready for vehicle %u, past the %u stock pit lane records; left as it is", vehicle,
                        stock.records);
        return 0;
    }
    void *record = read<void *>(pair, 8);
    if (!record)
        return 0;
    write<uint8_t>(record, 0x104, 1);
    pl::CrewReadyStep step = pl::crew_ready_slot(stock, {.record = true}, read<uint32_t>(record, 0xe0));
    void *sys = read<void *>(mgr, pit::MANAGER_SYSTEM);
    if (!step.garage || !sys) {
        if (!step.garage && !said_slot.exchange(true))
            swofty::log("[pit] capacity: crew ready for vehicle %u, whose garage slot %u is past the %u garage states; its "
                        "garage state is left as it is",
                        vehicle, step.slot, stock.garage_words);
        return 0;
    }
    write<uint32_t>(sys, stock.garage_offset + step.slot * 4, 2);
    return 0;
}

void plans_off(const char *why)
{
    SetEnvironmentVariableA("SWOFTY_CAP_PIT_SYSTEM", "off");
    SetEnvironmentVariableA("SWOFTY_CAP_PIT_MANAGER", "off");
    swofty::log("[pit] capacity hooks: %s; the pit lane plans stay off", why);
}

bool place(safetyhook::InlineHook &h, const char *what, void *detour)
{
    uintptr_t at = swofty::api->resolve(what);
    if (!at)
        return false;
    runtime::loader::Installed r = runtime::loader::install(h, at, what, detour);
    if (!r)
        swofty::log("[pit] capacity hooks: %s", r.why.c_str());
    return bool(r);
}

}

namespace swofty_core::capacity::pit {

bool system_hooks_ready() { return h_ctor && h_crew && h_release; }

void system_owner_ready(void *owner, uint32_t size) { pair_owner_ready(owner, size); }

bool manager_hooks_ready() { return bool(h_unsubscribe); }

void manager_owner_ready(void *owner, uint32_t)
{
    for (auto &slot : grown_managers) {
        void *empty = nullptr;
        if (slot.compare_exchange_strong(empty, owner))
            return;
    }
    grown_managers[grown_next.fetch_add(1) % grown_managers.size()].store(owner);
}

bool manager_grown(const void *mgr)
{
    if (!mgr)
        return false;
    for (auto &slot : grown_managers)
        if (slot.load(std::memory_order_acquire) == mgr)
            return true;
    return false;
}

}

namespace runtime {

void pit_lane_capacity_setup()
{
    char m[2] = {};
    if (GetEnvironmentVariableA("SWOFTY_CAP_PIT_MANAGER", m, sizeof m) == 1 && m[0] == '1') {
        if (place(h_unsubscribe, UNSUBSCRIBE, reinterpret_cast<void *>(&unsubscribe_entry)))
            swofty::log("[pit] capacity hook placed on %s; it frees extension records once the pit manager plan applies",
                        UNSUBSCRIBE);
        else
            swofty::log("[pit] capacity hook on %s did not go on; the pit manager plan stays off", UNSUBSCRIBE);
    }
    char v[16] = {};
    DWORD n = GetEnvironmentVariableA("SWOFTY_CAP_PIT_SYSTEM", v, sizeof v);
    if (n && n < sizeof v && (!std::strcmp(v, "0") || !std::strcmp(v, "off"))) {
        swofty::log("[pit] capacity hooks off (SWOFTY_CAP_PIT_SYSTEM=%s)", v);
        return;
    }
    if (!swofty::api->resolve(CTOR) || !swofty::api->resolve(CREW_READY) || !swofty::api->resolve(RELEASE))
        return plans_off("this build does not resolve Game_PitLane_Ctor, Game_PitLane_SetPitCrewReady and "
                         "Game_PitLaneSystem_Release");
    if (!place(h_ctor, CTOR, reinterpret_cast<void *>(&ctor_entry)))
        return plans_off("the constructor hook did not go on");
    if (!place(h_crew, CREW_READY, reinterpret_cast<void *>(&crew_ready_entry))) {
        h_ctor = {};
        return plans_off("the crew ready hook did not go on");
    }
    if (!place(h_release, RELEASE, reinterpret_cast<void *>(&release_entry))) {
        h_ctor = {};
        h_crew = {};
        return plans_off("the release hook did not go on");
    }
    swofty::log("[pit] capacity hooks placed on Game_PitLane_Ctor, Game_PitLane_SetPitCrewReady and "
                "Game_PitLaneSystem_Release; they run the stock code until the pit lane plans apply");
}

}
