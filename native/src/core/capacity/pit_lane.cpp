#include "core/capacity/pit_lane_logic.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/pit_system_pairs.hpp"
#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/loader/hook_install.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/game_mem.hpp>
#include <swofty/mem.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <span>

// The hooks the pit lane plans need besides their accessors (plans_pit.hpp; lanes/pit.md "Raise design" in the GT3
// repo). They go on before the plans apply, so a build where one cannot go on never applies the plans, and each one
// runs the stock code until its plan has applied.
//
// Game_PitLane_Ctor: with the system plan, the grown system's new bytes are zeroed before the constructor runs (its
// car state loop, moved by the plan, frees whatever pointer it finds there), and afterwards the stock car state pairs
// 0..26 are made a copy of the grown ones, for the .data1 bodies that read them there (all bounded at 26).
//
// Game_PitLaneSystem_Release: the stock destructor body frees the car states through the stock pairs, so 0..26 once
// through the copy; the hook frees the grown pairs 27 and up first (the car state holds no allocation of its own).
//
// Game_PitLane_SetPitCrewReady: the 'pitstop_crewready' handler is a jmp into a .data1 body that writes the garage
// state at the stock offset, which the system plan leaves dead. The hook does what the body does on the grown arrays:
// record +0x104 = 1 and the garage state of its slot = 2. It leaves out the body's channel log lines and its protector
// store, writes nothing when the record is null (as the body does), and skips a vehicle past the records and a slot
// past the garage states (the stock body reads and writes past both). Without the plans a vehicle past the 27 stock records is skipped too, and every other
// one runs the stock body.
//
// Game_PitLane_UnsubscribeAndFreeCrewData: the stock body frees the manager's vehicle records through the 27 stock
// pairs. With the manager plan, Game_PitLane_AssignGarageIndices makes a record for every vehicle id, so the hook first
// frees the records in the extension pairs (27 and up) the way the stock body frees one (its two spline sub-objects,
// then the record, each through its own allocator's slot 7) and clears those pairs. It only touches a manager the
// plan's ready hook saw allocated.
//
// SWOFTY_CAP_PIT_SYSTEM=0 turns the system plan's hooks off (relocate.cpp); the manager's hook goes on only with
// SWOFTY_CAP_PIT_MANAGER=1, which its plan needs.

namespace {

namespace cap = swofty_core::capacity;
namespace pit = swofty_core::capacity::pit;
namespace pl = swofty_core::capacity::pit_lane;

constexpr const char *CTOR = "Game_PitLane_Ctor";
constexpr const char *CREW_READY = "Game_PitLane_SetPitCrewReady";
constexpr const char *RELEASE = "Game_PitLaneSystem_Release";
constexpr const char *UNSUBSCRIBE = "Game_PitLane_UnsubscribeAndFreeCrewData";
constexpr size_t FREE_SLOT = 7;
constexpr char ALLOC_SIZE[] = "site_Game_PitLane_SystemAllocSize";
constexpr char PAIR_PROBE[] = "SWOFTY_QA_PIT_SYSTEM_PAIRS";

safetyhook::InlineHook h_ctor;
safetyhook::InlineHook h_crew;
safetyhook::InlineHook h_release;
safetyhook::InlineHook h_unsubscribe;
pl::CrewReadyShape shape;
bool shaped = false;
std::atomic<bool> said_vehicle{false};
std::atomic<bool> said_slot{false};

// Keep one proof per simultaneously live owner. A refused release leaves its slot quarantined because the
// native destructor still runs and the object address may be reused. The probe never admits high native IDs.
struct PairOwner {
    pit::SystemPairLifetime lifetime;
    pit::SystemPairOwnerProof proof;
    uint32_t size = 0;
    bool quarantined = false;
};
std::array<PairOwner, 4> pair_owners;
std::mutex pair_owner_mutex;

bool prepare_pair_probe()
{
    char setting[2]{};
    if (GetEnvironmentVariableA(PAIR_PROBE, setting, sizeof setting) != 1 || setting[0] != '1')
        return false;
    if (runtime::running_build() != runtime::build_proof::Build::steam_1_0_145 || !h_ctor || !h_release) {
        swofty::log("[pit] pair owner probe needs the Steam 26566308 build and native constructor and release hooks");
        return false;
    }
    return true;
}

void pair_owner_ready(void *owner, uint32_t size)
{
    std::scoped_lock lock(pair_owner_mutex);
    for (const auto &slot : pair_owners)
        if (slot.proof.owner == owner) {
            swofty::log("[pit] pair owner probe: duplicate allocation witness for %p", owner);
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
    swofty::log("[pit] pair owner probe: no lifetime slot for %p", owner);
}

void *allocate_pair(void *allocator, size_t size, size_t alignment)
{
    return swofty::game_mem::alloc(size, alignment, allocator);
}

void release_pair(void *allocator, void *state) { swofty::game_mem::free(state, allocator); }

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
        const bool live = allocator && slot.lifetime.constructed(slot.proof, made,
                                                                {allocator, allocate_pair, release_pair, pair_writable});
        if (live)
            swofty::log("[pit] pair owner probe: constructed %zu appended states for %p (generation %llu)", pit::EXTRA_PAIRS,
                        owner, (unsigned long long)slot.proof.generation);
        else
            swofty::log("[pit] pair owner probe: refused appended states for %p (native result %p, allocator %p)", owner,
                        made, allocator);
        return;
    }
    swofty::log("[pit] pair owner probe: no matching allocation at constructor of %p", owner);
}

void pair_owner_release(void *owner)
{
    std::scoped_lock lock(pair_owner_mutex);
    for (auto &slot : pair_owners) {
        if (slot.proof.owner != owner)
            continue;
        const bool released = slot.lifetime.release(slot.proof);
        swofty::log("[pit] pair owner probe: %s %p (generation %llu)", released ? "released" : "release refused for",
                    owner, (unsigned long long)slot.proof.generation);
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

const pl::CrewReadyShape &crew_shape()
{
    if (shaped)
        return shape;
    shape.garage_offset = cap::offset_of(pit::system_plan, pit::SYSTEM_GARAGE_OLD);
    shape.garage_words = pit::BOXES + 1;
    shaped = true;
    return shape;
}

void *ctor_entry(void *self, void *alloc)
{
    if (!self || !cap::applied(pit::system_plan)) {
        void *made = h_ctor.call<void *>(self, alloc);
        if (self && cap::applied(pit::pair_owner_probe))
            pair_owner_constructed(self, made);
        return made;
    }
    uint32_t grown = cap::layout(pit::system_plan).size;
    std::memset(bytes(self) + pit::SYSTEM_SIZE, 0, grown - pit::SYSTEM_SIZE);
    void *made = h_ctor.call<void *>(self, alloc);
    std::memcpy(bytes(self) + pit::SYSTEM_PAIRS_OLD, bytes(self) + cap::offset_of(pit::system_plan, pit::SYSTEM_PAIRS_OLD),
                pl::STOCK_RECORDS * pit::PAIR);
    return made;
}

void free_with(void *alloc, void *p)
{
    using FreeFn = void (*)(void *, void *);
    FreeFn fn = (*reinterpret_cast<FreeFn **>(alloc))[FREE_SLOT];
    fn(alloc, p);
}

void release_entry(void *sys)
{
    if (sys && cap::applied(pit::pair_owner_probe))
        pair_owner_release(sys);
    if (sys && cap::applied(pit::system_plan)) {
        uint32_t pairs = cap::offset_of(pit::system_plan, pit::SYSTEM_PAIRS_OLD);
        for (uint32_t v = pl::STOCK_RECORDS; v < cap::VEHICLES; v++) {
            uint32_t at = pairs + v * pit::PAIR;
            void *alloc = read<void *>(sys, at);
            void *state = read<void *>(sys, at + 8);
            if (alloc && state)
                free_with(alloc, state);
            write<void *>(sys, at, nullptr);
            write<void *>(sys, at + 8, nullptr);
        }
    }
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
    bool grown = cap::applied(pit::system_plan);
    const pl::CrewReadyShape stock{};
    const pl::CrewReadyShape &s = grown ? crew_shape() : stock;
    uint8_t vehicle = static_cast<const uint8_t *>(msg)[0x10];
    pl::CrewReadyStep step = pl::crew_ready_record(s, vehicle);
    if (!step.record) {
        if (!said_vehicle.exchange(true))
            swofty::log("[pit] capacity: crew ready for vehicle %u, past the %u pit lane records; left as it is", vehicle,
                        s.records);
        return 0;
    }
    if (!grown)
        return h_crew.call<uint64_t>(mgr, msg);
    void *record = read<void *>(mgr, step.record_at);
    if (!record)
        return 0;
    write<uint8_t>(record, 0x104, 1);
    step = pl::crew_ready_slot(s, step, read<uint32_t>(record, 0xe0));
    void *sys = read<void *>(mgr, pit::MANAGER_SYSTEM);
    if (!step.garage || !sys) {
        if (!step.garage && !said_slot.exchange(true))
            swofty::log("[pit] capacity: crew ready for vehicle %u, whose garage slot %u is past the %u garage states; its "
                        "garage state is left as it is",
                        vehicle, step.slot, s.garage_words);
        return 0;
    }
    write<uint32_t>(sys, s.garage_offset + step.slot * 4, 2);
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
namespace {

constexpr Accessor PAIR_PROBE_ACCESSORS[] = {{ALLOC_SIZE, Field::imm, SYSTEM_SIZE}};

}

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

const Plan pair_owner_probe{
    .name = "pit system pair owner probe",
    .env = PAIR_PROBE,
    .owner = Owner::heap(ALLOC_SIZE, SYSTEM_SIZE, SYSTEM_PAIRS_END),
    .moves = {},
    .accessors = PAIR_PROBE_ACCESSORS,
    .ready = ALLOC_SIZE,
    .prepare = prepare_pair_probe,
    // V240007: relative to the resolved size instruction, allocate through [rax+0x18] at +0x0b, then call
    // Game_PitLane_Ctor with the returned object at +0x1c. The relocation transaction checks the Steam code.
    .ready_handoff = {0x0b, 0x1c, CTOR},
    .owner_ready = pair_owner_ready,
};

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
