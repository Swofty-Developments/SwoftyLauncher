#include "core/capacity/pit_lane_logic.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/pit_system_pairs.hpp"
#include "core/capacity/relocate.hpp"
#include "core/guards/session/replay_grid_logic.hpp"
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
// The pit lane system's replay recordable (slots 4, 5 and 8 of its base vtable at system +0x20): the writer
// (Game_PitLane_Serialize_StateToStream) stores the 27 stock car states and records, the reader
// (Game_PitLane_Deserialize_StateFromStream) restores them on a flashback or replay, posting each car state's status
// change and resetting each record's linked car, and the interpolate slot restores two record bytes. With the manager
// plan applied on a grown system and manager, the writer's hook appends a tail for vehicles 27 and up
// (pit_lane_logic.hpp) after the stock state, and the reader's and the interpolate slot's hooks read it back the same
// way, so a flashback restores every car's pit lane state. The tail is written only when the session has more than 27
// vehicles (the count Sess_Setup_VehicleComponents published, safety car included, or not known yet), so a stock-size
// session's stream stays stock. A state with no tail (another session's) reads as stock.
// The three are exact image sites on the KB build and Steam 1.0.145; when one does not go on, flashback leaves
// vehicles 27 and up as they are.
//
// SWOFTY_CAP_PIT_SYSTEM=0 turns the system hooks off (and both plans with them); the manager's hooks go on only with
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
safetyhook::InlineHook h_serialize;
safetyhook::InlineHook h_deserialize;
safetyhook::InlineHook h_interpolate;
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

// The pit lane recordable's slots and what its reader calls, exact image sites: the writer's, the reader's and the
// interpolate slot's first instruction, and in the reader (+0x127, +0x192, +0x1bb, +0x3e6) the status message's
// vtable, the message bus global, Ne_Post_BusMessage and Game_Pitlane_ApplyVehicleResetState.
constexpr uint32_t SERIALIZE_KB = 0x34ce100, SERIALIZE_STEAM = 0x34d0690;
constexpr uint32_t DESERIALIZE_KB = 0x34ce470, DESERIALIZE_STEAM = 0x34d0a00;
constexpr uint32_t INTERPOLATE_KB = 0x34ce870, INTERPOLATE_STEAM = 0x34d0e00;
constexpr cap::FnAt SERIALIZE[] = {{cap::Build::kb, SERIALIZE_KB, "48 8b 42 08"},
                                   {cap::Build::steam_1_0_145, SERIALIZE_STEAM, "48 8b 42 08"}};
constexpr cap::FnAt DESERIALIZE[] = {{cap::Build::kb, DESERIALIZE_KB, "41 57"},
                                     {cap::Build::steam_1_0_145, DESERIALIZE_STEAM, "41 57"}};
constexpr cap::FnAt INTERPOLATE[] = {{cap::Build::kb, INTERPOLATE_KB, "41 b8 e4 01 00 00"},
                                     {cap::Build::steam_1_0_145, INTERPOLATE_STEAM, "41 b8 e4 01 00 00"}};
constexpr cap::FnAt STATUS_VTABLE[] = {{cap::Build::kb, 0x34ce597, "4c 8d 3d 22 73 37 02"},
                                       {cap::Build::steam_1_0_145, 0x34d0b27, "4c 8d 3d f2 6e 37 02"}};
constexpr cap::FnAt BUS[] = {{cap::Build::kb, 0x34ce602, "48 8b 15 af cd cb 02"},
                             {cap::Build::steam_1_0_145, 0x34d0b92, "48 8b 15 1f c8 cb 02"}};
constexpr cap::FnAt POST[] = {{cap::Build::kb, 0x34ce62b, "e8 90 90 4b 00"},
                              {cap::Build::steam_1_0_145, 0x34d0bbb, "e8 90 90 4b 00"}};
constexpr cap::FnAt RESET[] = {{cap::Build::kb, 0x34ce856, "e8 65 1b ff ff"},
                               {cap::Build::steam_1_0_145, 0x34d0de6, "e8 55 1b ff ff"}};
static_assert(cap::fn_table_ok(SERIALIZE) && cap::fn_table_ok(DESERIALIZE) && cap::fn_table_ok(INTERPOLATE) &&
              cap::fn_table_ok(STATUS_VTABLE) && cap::fn_table_ok(BUS) && cap::fn_table_ok(POST) && cap::fn_table_ok(RESET));

constexpr uint32_t STREAM_THIS = 0x20, STREAM_CURSOR = 8, STREAM_START = 0x10, STREAM_SIZE = 0x18;
constexpr uint32_t SYSTEM_MANAGER = 0x48;
constexpr uint64_t STATE_LIMIT = 0xff00;
constexpr uint8_t TAIL_FIRST = uint8_t(pit::STOCK_VEHICLES), TAIL_COUNT = uint8_t(cap::VEHICLES - pit::STOCK_VEHICLES);
constexpr uint32_t TAIL = pl::tail_size(TAIL_COUNT);
constexpr uint32_t RECORD_STATUS = 0xd4, RECORD_SEAT = 0xe0, RECORD_DWELL = 0xe4, RECORD_LINKED = 0x10a, RECORD_POSE = 0x10;
constexpr uint32_t RECORD_SPLINE = 0x118, RECORD_PIT_SPLINE = 0x10, STATUS_DONE = 6;
constexpr int LOG_LINES = 2;
static_assert(cap::VEHICLES <= 0xff && TAIL <= STATE_LIMIT - pl::STREAM_STOCK_SIZE);

struct StatusMessage {
    void *vtable = nullptr;
    uint64_t zero = 0;
    uint8_t vehicle = 0;
    uint32_t was = 0;
    uint32_t now = 0;
    uint32_t pad = 0;
};
static_assert(offsetof(StatusMessage, vehicle) == 0x10 && offsetof(StatusMessage, was) == 0x14 &&
              offsetof(StatusMessage, now) == 0x18 && sizeof(StatusMessage) == 0x20);

using PostFn = void(void *bus, void *message);
using ResetFn = void(void *mgr, void *spline, uint64_t vehicle, uint32_t status, void *pose);

PostFn *post_message = nullptr;
ResetFn *reset_state = nullptr;
void *status_vtable = nullptr;
void **message_bus = nullptr;
std::atomic<int> tail_writes{0}, tail_reads{0}, tail_misses{0}, tail_full{0};

uint64_t rip_target(const cap::FnAt (&rows)[2])
{
    const cap::FnResolved r = cap::running_fn_site(cap::FnSite{cap::IMAGE, rows});
    if (r.error || r.length < 5)
        return 0;
    int32_t rel = 0;
    std::memcpy(&rel, reinterpret_cast<const void *>(r.at + r.length - 4), sizeof rel);
    return r.at + r.length + uint64_t(int64_t(rel));
}

bool tail_owners(void *self, void *&sys, void *&mgr)
{
    if (!self || !cap::applied(pit::system_plan) || !cap::applied(pit::manager_plan))
        return false;
    sys = bytes(self) - STREAM_THIS;
    if (cap::ext::latest(pit::system_plan) != reinterpret_cast<uint64_t>(sys))
        return false;
    mgr = read<void *>(sys, SYSTEM_MANAGER);
    return pit::manager_grown(mgr);
}

void *pair_object(const cap::Plan &plan, void *owner, uint32_t id)
{
    void *pair = cap::ext::slot(plan, 0, reinterpret_cast<uint64_t>(owner), id);
    return pair ? read<void *>(pair, 8) : nullptr;
}

uint8_t *tail_at(void *stream)
{
    uint8_t *at = read<uint8_t *>(stream, STREAM_CURSOR);
    uint8_t *start = read<uint8_t *>(stream, STREAM_START);
    const uint32_t size = read<uint32_t>(stream, STREAM_SIZE);
    if (!at || !start || at < start || at > start + size)
        return nullptr;
    const uint64_t remaining = uint64_t(start + size - at);
    if (remaining < TAIL || !swofty::mem::readable(reinterpret_cast<uintptr_t>(at), TAIL))
        return nullptr;
    return pl::tail_header_ok(at, remaining, TAIL_FIRST, TAIL_COUNT) ? at : nullptr;
}

bool tail_session()
{
    const int64_t vehicles = runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed);
    return vehicles < 0 || vehicles > TAIL_FIRST;
}

void serialize_entry(void *self, void *stream)
{
    h_serialize.call<void>(self, stream);
    void *sys = nullptr, *mgr = nullptr;
    if (!stream || !tail_session() || !tail_owners(self, sys, mgr))
        return;
    uint8_t *at = read<uint8_t *>(stream, STREAM_CURSOR);
    uint8_t *start = read<uint8_t *>(stream, STREAM_START);
    if (!at || !start || at < start || uint64_t(at - start) + TAIL > STATE_LIMIT) {
        if (tail_full.fetch_add(1) < 1)
            swofty::log("[pit] stream tail: the pit lane state is %llu bytes, no room for the %u-byte tail of vehicles %u "
                        "and up; this frame keeps only the stock vehicles",
                        (unsigned long long)(at && start ? at - start : 0), TAIL, TAIL_FIRST);
        return;
    }
    pl::write_tail_header(at, TAIL_FIRST, TAIL_COUNT);
    uint8_t *e = at + pl::TAIL_HEADER;
    uint32_t states = 0, records = 0;
    for (uint32_t id = TAIL_FIRST; id < cap::VEHICLES; id++, e += pl::TAIL_ENTRY) {
        std::memset(e, 0, pl::TAIL_ENTRY);
        if (void *state = pair_object(pit::system_plan, sys, id)) {
            pl::pack(bytes(state), pl::CAR_STATE_FIELDS, e + pl::TAIL_CAR_STATE_AT);
            e[0] |= pl::TAIL_CAR_STATE;
            states++;
        }
        if (void *record = pair_object(pit::manager_plan, mgr, id)) {
            pl::pack(bytes(record), pl::RECORD_FIELDS, e + pl::TAIL_RECORD_AT);
            e[0] |= pl::TAIL_RECORD;
            records++;
        }
    }
    write<uint8_t *>(stream, STREAM_CURSOR, at + TAIL);
    if (tail_writes.fetch_add(1) < LOG_LINES)
        swofty::log("[pit] stream tail: wrote %u bytes after the %llu-byte stock state, vehicles %u to %u: %u car states, %u "
                    "records",
                    TAIL, (unsigned long long)(at - start), TAIL_FIRST, cap::VEHICLES - 1, states, records);
}

void reset_linked(void *mgr, void *record)
{
    const uint8_t linked = read<uint8_t>(record, RECORD_LINKED);
    void *other = linked < cap::VEHICLES ? pair_object(pit::manager_plan, mgr, linked) : nullptr;
    if (!reset_state || !other)
        return;
    const uint32_t status = read<uint32_t>(other, RECORD_STATUS);
    if (status == STATUS_DONE || read<int32_t>(other, RECORD_SEAT) > int32_t(cap::VEHICLES - 1))
        return;
    void *spline = read<void *>(other, RECORD_SPLINE + (status - 2 < 3 ? RECORD_PIT_SPLINE : 0));
    reset_state(mgr, spline, linked, status, bytes(other) + RECORD_POSE);
}

void post_status(uint32_t id, uint32_t was, uint32_t now)
{
    void *owner = message_bus ? *message_bus : nullptr;
    void *bus = owner ? read<void *>(owner, 8) : nullptr;
    if (!post_message || !status_vtable || !bus)
        return;
    StatusMessage m;
    m.vtable = status_vtable;
    m.vehicle = uint8_t(id);
    m.was = was;
    m.now = now;
    post_message(bus, &m);
}

void deserialize_entry(void *self, void *stream)
{
    h_deserialize.call<void>(self, stream);
    void *sys = nullptr, *mgr = nullptr;
    if (!stream || !tail_owners(self, sys, mgr))
        return;
    uint8_t *at = tail_at(stream);
    if (!at) {
        if (tail_session() && tail_misses.fetch_add(1) < 1)
            swofty::log("[pit] stream tail: a pit lane state with no tail for vehicles %u and up; they keep their state",
                        TAIL_FIRST);
        return;
    }
    const uint8_t *first = at + pl::TAIL_HEADER;
    const uint8_t *e = first;
    for (uint32_t id = TAIL_FIRST; id < cap::VEHICLES; id++, e += pl::TAIL_ENTRY) {
        void *state = e[0] & pl::TAIL_CAR_STATE ? pair_object(pit::system_plan, sys, id) : nullptr;
        if (!state)
            continue;
        const uint32_t was = read<uint32_t>(state, 4);
        pl::unpack(bytes(state), pl::CAR_STATE_FIELDS, e + pl::TAIL_CAR_STATE_AT);
        post_status(id, was, read<uint32_t>(state, 4));
    }
    e = first;
    for (uint32_t id = TAIL_FIRST; id < cap::VEHICLES; id++, e += pl::TAIL_ENTRY) {
        void *record = e[0] & pl::TAIL_RECORD ? pair_object(pit::manager_plan, mgr, id) : nullptr;
        if (!record)
            continue;
        pl::unpack(bytes(record), pl::RECORD_FIELDS, e + pl::TAIL_RECORD_AT);
        write<uint32_t>(record, RECORD_DWELL, 0);
        reset_linked(mgr, record);
    }
    write<uint8_t *>(stream, STREAM_CURSOR, at + TAIL);
    if (tail_reads.fetch_add(1) < LOG_LINES)
        swofty::log("[pit] stream tail: restored vehicles %u to %u from the tail", TAIL_FIRST, cap::VEHICLES - 1);
}

void interpolate_entry(void *self, void *stream)
{
    h_interpolate.call<void>(self, stream);
    void *sys = nullptr, *mgr = nullptr;
    uint8_t *at = stream && tail_owners(self, sys, mgr) ? tail_at(stream) : nullptr;
    if (!at)
        return;
    const uint8_t *e = at + pl::TAIL_HEADER;
    for (uint32_t id = TAIL_FIRST; id < cap::VEHICLES; id++, e += pl::TAIL_ENTRY) {
        void *record = e[0] & pl::TAIL_RECORD ? pair_object(pit::manager_plan, mgr, id) : nullptr;
        if (!record)
            continue;
        for (uint16_t field : pl::INTERPOLATED)
            write<uint8_t>(record, field, e[pl::TAIL_RECORD_AT + pl::field_place(pl::RECORD_FIELDS, field)]);
    }
    write<uint8_t *>(stream, STREAM_CURSOR, at + TAIL);
}

bool place_image(safetyhook::InlineHook &h, const cap::FnAt (&rows)[2], const char *what, void *detour)
{
    const cap::FnResolved site = cap::running_fn_site(cap::FnSite{cap::IMAGE, rows});
    if (site.error) {
        swofty::log("[pit] stream tail: %s: %s", what, site.error);
        return false;
    }
    const runtime::loader::Installed r = runtime::loader::install(h, site.at, what, detour);
    if (!r)
        swofty::log("[pit] stream tail: %s", r.why.c_str());
    return bool(r);
}

void stream_tail_setup()
{
    post_message = reinterpret_cast<PostFn *>(rip_target(POST));
    reset_state = reinterpret_cast<ResetFn *>(rip_target(RESET));
    status_vtable = reinterpret_cast<void *>(rip_target(STATUS_VTABLE));
    message_bus = reinterpret_cast<void **>(rip_target(BUS));
    if (!post_message || !reset_state || !status_vtable || !message_bus) {
        swofty::log("[pit] stream tail off: the pit lane reader's calls are not the ones this build should have; a flashback "
                    "leaves vehicles %u and up as they are",
                    TAIL_FIRST);
        return;
    }
    if (!place_image(h_serialize, SERIALIZE, "Game_PitLane_Serialize_StateToStream",
                     reinterpret_cast<void *>(&serialize_entry)) ||
        !place_image(h_deserialize, DESERIALIZE, "Game_PitLane_Deserialize_StateFromStream",
                     reinterpret_cast<void *>(&deserialize_entry)) ||
        !place_image(h_interpolate, INTERPOLATE, "the pit lane interpolate slot", reinterpret_cast<void *>(&interpolate_entry))) {
        h_serialize = {};
        h_deserialize = {};
        h_interpolate = {};
        swofty::log("[pit] stream tail off: a flashback leaves vehicles %u and up as they are", TAIL_FIRST);
        return;
    }
    swofty::log("[pit] stream tail hooks placed on the pit lane recordable's writer, reader and interpolate slot; with the "
                "pit manager plan they carry vehicles %u to %u in a %u-byte tail",
                TAIL_FIRST, cap::VEHICLES - 1, TAIL);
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
        stream_tail_setup();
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
