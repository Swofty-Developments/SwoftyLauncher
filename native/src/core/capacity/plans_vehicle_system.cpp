#include "core/capacity/plans_vehicle_system.hpp"

#include "core/capacity/relocate.hpp"
#include "core/capacity/vehicle_system_logic.hpp"
#include "core/diagnostics/field_census.hpp"
#include "core/runtime/loader/hook_install.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>

// The VehicleSystem plan (lanes/COMMON.md item 11). The VehicleSystem (0x290 bytes, singleton g_Game_VehicleSystem)
// keeps one pointer per vehicle id at +0xb0 and their count at +0xb0 + 26 * 8 = +0x180, room for 26. Its list builder,
// vtable slot 11 (Sess_Setup_VehicleComponents), appends one slot per entity with no bound, so from the 27th entity on
// it writes over the count and the fields after it. The plan allocates the system at its grown size
// (site_Game_VehicleSystem_AllocSize, mov edx, 0x290 in Game_GameConfig_AddAllSystems), refuses when the singleton
// exists already, and keeps the slots of ids 26 to VEHICLES - 1 in an extension past the stock bytes, with the full
// count in the extension's header. Its ready hook (site_Game_VehicleSystem_Allocated) zeroes each new system's
// extension and writes the step tag of its walks.
//
// The rows (re/db/relocations/vehicle_system.tsv) are every instruction of the system's own code that reads or writes
// the table or the count: the list builder (its append, its count stores and its walks),
// Game_VehicleSystem_LoadTuning (a walk), ClearSlotCallback, ResetAllCarsState and vtable slot 25; and the
// readers of other systems that index it by car id: Sess_Get_VehicleTrackFactor (no count check of its own),
// Sess_Get_CarScaledTrackOrPracticeMetric, Game_Read_DistanceTravelledConfig (two), Car_Surface_LookupVehicleEntry,
// Sess_ControllerSystem_ApplyInputs, the collision stat handler (Game_StaticDtor_Stat_Collision_SubscribeMsgHandlers),
// Game_Msg_SubscribeVehicleEnteredGarage_A_43e00, Game_PracticeProgrammes_Init, Sess_Session_ResetForRestart (two
// byte-offset walks) and the minimap car marker. Their count checks read the header's total and their slot reads take
// ids from 26 to the extension.
//
// The game's own count at +0x180 is left to the readers no row patches (the .data1 and .trace bodies): the hook at the
// list builder's start (site_Sess_SetupVehicleComponents_ListStart) zeroes it as the stock builder does, and the hook
// where both of its paths join after the walks (site_Sess_SetupVehicleComponents_ListBuilt) sets it to min(total, 26),
// so they see the stock slots and nothing past them.
//
// The ControllerSystem's per-car input update is such a body (Sess_ControllerSystem_UpdateCarInput_Thunk, a jmp into
// .data1 on the KB build and into .trace on Steam 1.0.145), and it bounds the car id by the game's count, so cars from
// 26 would get no steering ratio. Its port wraps the thunk and, for an id from 26, runs the game's own body on a
// stand-in ControllerSystem whose VehicleSystem is a view that shows that car alone (vehicle_system_logic.hpp). Read
// on all four known builds, the body:
//   1. updates one car, the id in dl; there is no loop, so the view needs only that car's count and slot;
//   2. reads the ControllerSystem at +0x30 and +0x38 (the entity vector) and +0x90 (the VehicleSystem) only, on its
//      only path (it has no error or log path), and of the VehicleSystem the count +0x180 and the slot +0xb0 + id * 8;
//   3. stores nothing but the three result fields (+0xc, +0x14, +0x18) of the objects its two input components return
//      from vtable slot 3, and the protector's junk stores to its own globals (a byte or a qword taken from the
//      steering block pointer); neither the ControllerSystem nor the view is stored or passed on (the component calls
//      get the component and the id);
//   4. is called once, from the ControllerSystem's per-car callback (0x14f8169e0 on the KB build, registered by
//      Game_VehicleSystem_Init), on a thread that is not known statically, so the port and both list hooks log the
//      thread of their first call. The view is read from the header's total and an aligned 8-byte slot, as the stock
//      readers read the game's count and slots while the list builder writes them, and the list builder writes a slot
//      before the total that covers it.
// The port runs only once the plan applied (it is installed by the plan's finish) and only on a system the ready hook
// grew; ids below 26 run the game's call unchanged.
//
// The table has no holes: the list builder appends one slot per entity in entity order (empty only for an entity
// without the vehicle component), and its own loop right after the append and vtable slot 25 read the slot and the
// slot's car at +0x58 for every id below the count with no null check, as the stock game relies on every entity being
// a car. The extension's slots come from that same append, so the grown table is as full as the stock one, and a car
// from 26 is made by the game's own car create, which gives every car its FuelECU at +0x548, the block
// Sess_Get_CarScaledTrackOrPracticeMetric reads unchecked. The ListBuilt hook still walks the slots below the total and
// logs the first empty slot, car or FuelECU it finds.
//
// SWOFTY_CAP_VEHICLE_SYSTEM_CHECK=1 also runs the port for ids below 26, on the stock slot, against the game's call:
// it reads each input component's result object (vtable slot 3, as the body does), runs the port, keeps its three
// fields, puts the old ones back, runs the game's call and logs every car whose fields differ.
//
// Not covered: three readers past the census keep the stock bound. 0x142760510 (the AI tech level) stores a value per
// car into [vector + id * 0x1a0 + 0x148] with no bound of its own, so cars from 26 get no value there until that vector
// is known to hold them. 0x142bf03e0 and 0x142bf40c0 (the repair times handlers) also bound the id by 26 (cmp sil, 0x1a)
// for the 27-slot repair table they index next, so rows there would add car 26 only; they go in with that table's plan.
//
// Not covered yet: the per-car callback that calls the thunk (0x14f8169e0, .data1, so neither hooked nor patched) sets
// bit (id & 0x1f) of the dword at [0x146095788]+0x90, so ids from 32 share the bits of ids 0 to 31, and resets
// [[[0x146095788]+0x38]+0xc8][id]+0x1c0 for ids below 27 (cmp 0x1b) only. It goes in with the port or as its own
// extension entry, with a check, once the readers of that mask are known.
//
// SWOFTY_CAP_VEHICLE_TRACK_TRACE=1 compares the tyre track reader's component pointers with the completed list for
// the first three seconds after each list build. It observes the native result without changing it.
// Each new system is published to the field census as `vsys` (SWOFTY_FIELD_CENSUS=name:@vsys:lo:hi).
// SWOFTY_CAP_VEHICLE_SYSTEM=0 turns the plan off.

namespace swofty_core::capacity::vehicle_system {

namespace {

namespace cap = swofty_core::capacity;

constexpr const char *LIST_START = "site_Sess_SetupVehicleComponents_ListStart";
constexpr const char *LIST_BUILT = "site_Sess_SetupVehicleComponents_ListBuilt";
constexpr const char *CAR_INPUT = "Sess_ControllerSystem_UpdateCarInput_Thunk";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_VEHICLE_SYSTEM_CHECK";
constexpr const char *TRACK_FACTOR = "Sess_Get_VehicleTrackFactor";
constexpr const char *TRACK_TRACE_ENV = "SWOFTY_CAP_VEHICLE_TRACK_TRACE";
constexpr uintptr_t TRACK_FACTOR_VEHICLES = 0xd8;
constexpr uint64_t TRACK_TRACE_MS = 3000;
static_assert(VEHICLES == 64);
constexpr uint32_t CHECK_LINES = 8;

constexpr Extension EXTENSIONS[] = {EXTENSION};

// VehicleSystem vtable slot 25 is a leaf with no unwind entry. Its verified binding points at the count load.
constexpr uint8_t CARS_STATE_BIT_LEAF[] = {
    0x48, 0x8b, 0x81, 0x80, 0x01, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x5a, 0x48, 0x8b,
    0x51, 0x78, 0x8b, 0x92, 0xe8, 0x01, 0x00, 0x00, 0x48, 0xc1, 0xe0, 0x03, 0x45, 0x31,
    0xc0, 0xeb, 0x1c, 0x90, 0x41, 0x83, 0xe3, 0x04, 0x41, 0x83, 0xe2, 0xfb, 0x45, 0x09,
    0xda, 0x45, 0x89, 0x91, 0xa8, 0x9e, 0x00, 0x00, 0x49, 0x83, 0xc0, 0x08, 0x4c, 0x39,
    0xc0, 0x74, 0x2b, 0x4e, 0x8b, 0x8c, 0x01, 0xb0, 0x00, 0x00, 0x00, 0x4d, 0x8b, 0x49,
    0x58, 0x45, 0x8b, 0x91, 0xa8, 0x9e, 0x00, 0x00, 0x45, 0x8b, 0x99, 0xb0, 0x9e, 0x00,
    0x00, 0x83, 0xfa, 0x04, 0x74, 0xc6, 0x45, 0x31, 0xda, 0x41, 0x83, 0xca, 0x04, 0x45,
    0x31, 0xda, 0xeb, 0xc5, 0xc3,
};
constexpr LeafSpan LEAVES[] = {{"site_Game_VehicleSystem_CarsStateBitCount", CARS_STATE_BIT_LEAF}};

#include "core/capacity/plans_vehicle_system.inc"

// Allocated once and never freed, as a thread may still be in a hook's trampoline when the plan stops.
constinit safetyhook::MidHook *start_hook = nullptr;
constinit safetyhook::MidHook *built_hook = nullptr;
constinit safetyhook::InlineHook *input_hook = nullptr;
constinit safetyhook::InlineHook *track_hook = nullptr;
constinit std::atomic<bool> tracing_track = false;
constinit std::atomic<uint64_t> track_deadline = 0;

struct TrackSlot {
    uint64_t component = 0;
    uint64_t car = 0;
    bool component_read = false;
    bool car_read = false;

    bool operator==(const TrackSlot &) const = default;
};

struct TrackSnapshot {
    uint64_t owner = 0;
    uint64_t total = 0;
    uint64_t generation = 0;
    uint64_t logged = 0;
    uint64_t warned = 0;
    std::array<TrackSlot, VEHICLES> slots{};
};

std::mutex track_mutex;
TrackSnapshot track_snapshot;
constinit std::atomic<bool> checking = false;
constinit std::atomic<bool> start_seen = false;
constinit std::atomic<bool> built_seen = false;
constinit std::atomic<bool> port_seen = false;
constinit std::atomic<uint32_t> checked = 0;
constinit std::atomic<uint32_t> differed = 0;
constinit std::atomic<uint32_t> holes = 0;

uint64_t word(uint64_t at) { return *reinterpret_cast<const volatile uint64_t *>(at); }

TrackSlot track_slot(uintptr_t at)
{
    TrackSlot result;
    result.component_read = at && swofty::mem::read(at, result.component);
    result.car_read = result.component && swofty::mem::read(result.component + SLOT_CAR, result.car);
    return result;
}

void snapshot_track_slots(uint64_t owner, uint64_t total)
{
    if (!tracing_track.load(std::memory_order_relaxed))
        return;
    std::lock_guard lock(track_mutex);
    const uint64_t generation = track_snapshot.generation + 1;
    track_snapshot = {};
    track_snapshot.generation = generation;
    track_snapshot.owner = owner;
    track_snapshot.total = total;
    for (uint32_t id = 0; id < total && id < VEHICLES; ++id)
        track_snapshot.slots[id] = track_slot(uintptr_t(ext::slot(plan, EXT_VEHICLES, owner, id)));
    track_deadline.store(GetTickCount64() + TRACK_TRACE_MS, std::memory_order_release);
    swofty::log("[cap] tyre track: generation %llu snapshot owner 0x%llx, %llu entries, thread %lu",
                (unsigned long long)generation, (unsigned long long)owner, (unsigned long long)total,
                GetCurrentThreadId());
}

// The verified reader's first argument holds the VehicleSystem at +0xd8. Capture that exact owner, not just the global
// system that ListBuilt already validated. A foreign owner may still have stock slots, but has no proven extension.
bool track_read_seen(void *system, uint8_t id)
{
    if (GetTickCount64() >= track_deadline.load(std::memory_order_acquire) || id >= VEHICLES)
        return false;
    std::lock_guard lock(track_mutex);
    const TrackSnapshot &snap = track_snapshot;
    if (!snap.owner)
        return false;

    uint64_t owner = 0;
    const bool owner_read = system && swofty::mem::read(uintptr_t(system) + TRACK_FACTOR_VEHICLES, owner);
    const bool same_owner = owner_read && owner == snap.owner;
    uintptr_t at = 0;
    if (same_owner)
        at = uintptr_t(ext::slot(plan, EXT_VEHICLES, owner, id));
    else if (owner && id < GAME_SLOTS)
        at = owner + TABLE + uint64_t(id) * SLOT;

    const TrackSlot now = track_slot(at);
    const TrackSlot &before = snap.slots[id];
    const bool changed = !(before == now);
    const uint64_t bit = UINT64_C(1) << id;
    const bool suspect = !same_owner || id >= snap.total || changed || !now.car;
    if ((snap.logged & bit) && (!suspect || (snap.warned & bit)))
        return false;
    track_snapshot.logged |= bit;
    if (suspect)
        track_snapshot.warned |= bit;

    swofty::log("[cap] tyre track: enter generation %llu id %u system %p owner 0x%llx read %u expected 0x%llx "
                "slot 0x%llx component 0x%llx read %u car 0x%llx read %u built component 0x%llx car 0x%llx changed %u "
                "thread %lu",
                (unsigned long long)snap.generation, unsigned(id), system, (unsigned long long)owner, unsigned(owner_read),
                (unsigned long long)snap.owner, (unsigned long long)at, (unsigned long long)now.component,
                unsigned(now.component_read), (unsigned long long)now.car, unsigned(now.car_read),
                (unsigned long long)before.component, (unsigned long long)before.car, unsigned(changed),
                GetCurrentThreadId());
    return true;
}

float track_factor(void *system, uint8_t id)
{
    const bool traced = track_read_seen(system, id);
    float factor = track_hook->unsafe_call<float>(system, id);
    if (traced)
        swofty::log("[cap] tyre track: returned id %u value %.9g thread %lu", unsigned(id), double(factor),
                    GetCurrentThreadId());
    return factor;
}

void on_list_start(safetyhook::Context &c)
{
    if (!start_seen.exchange(true))
        swofty::log("[cap] vehicle system: the list builder starts on thread %lu", GetCurrentThreadId());
    track_deadline.store(0, std::memory_order_release);
    *reinterpret_cast<volatile uint64_t *>(c.rsi + COUNT) = 0;
}

// The first id below the total whose slot, car or car's FuelECU is empty, or the total when every slot is filled.
uint64_t first_hole(uint64_t vehicles, uint64_t total)
{
    for (uint32_t id = 0; id < total && id < VEHICLES; id++) {
        void *at = ext::slot(plan, EXT_VEHICLES, vehicles, id);
        uint64_t component = at ? word(uint64_t(at)) : 0;
        uint64_t car = component ? word(component + SLOT_CAR) : 0;
        if (!car || !word(car + CAR_FUEL_ECU))
            return id;
    }
    return total;
}

void on_list_built(safetyhook::Context &c)
{
    if (c.rsi != ext::latest(plan))
        return;
    uint64_t total = ext::total(plan, EXT_VEHICLES, c.rsi);
    *reinterpret_cast<volatile uint64_t *>(c.rsi + COUNT) = game_count(total);
    snapshot_track_slots(c.rsi, total);
    if (!built_seen.exchange(true))
        swofty::log("[cap] vehicle system: the list builder holds %llu vehicles on thread %lu; the game's count is %llu",
                    (unsigned long long)total, GetCurrentThreadId(), (unsigned long long)game_count(total));
    uint64_t hole = first_hole(c.rsi, total);
    if (hole < total && holes.fetch_add(1) < CHECK_LINES)
        swofty::log("[cap] vehicle system: slot %llu of %llu is empty or its car or FuelECU is, which vtable slot 25 and "
                    "the fuel reader read unchecked",
                    (unsigned long long)hole, (unsigned long long)total);
}

void run_view(void *controller, uint64_t rdx, uint64_t vehicles, uint32_t id)
{
    View view;
    void *at = ext::slot(plan, EXT_VEHICLES, vehicles, id);
    if (!fill_view(view, id, ext::total(plan, EXT_VEHICLES, vehicles), at ? word(uint64_t(at)) : 0))
        return input_hook->unsafe_call<void>(controller, rdx);
    Controller stand_in;
    uint64_t real = uint64_t(controller);
    stand_in.words[CONTROLLER_ENTITIES / 8] = word(real + CONTROLLER_ENTITIES);
    stand_in.words[CONTROLLER_ENTITIES_END / 8] = word(real + CONTROLLER_ENTITIES_END);
    stand_in.words[CONTROLLER_VEHICLES / 8] = uint64_t(&view);
    input_hook->unsafe_call<void>(&stand_in, rdx);
}

struct Results {
    uint32_t *at[2] = {};
    uint32_t fields[2][3] = {};

    void read()
    {
        for (int k = 0; k < 2; k++)
            for (int f = 0; f < 3; f++)
                fields[k][f] = at[k] ? at[k][RESULTS[f] / 4] : 0;
    }

    void text(char (&out)[64]) const
    {
        std::snprintf(out, sizeof out, "%08x %08x %08x / %08x %08x %08x", fields[0][0], fields[0][1], fields[0][2], fields[1][0],
                      fields[1][1], fields[1][2]);
    }

    void write() const
    {
        for (int k = 0; k < 2; k++)
            for (int f = 0; f < 3; f++)
                if (at[k])
                    at[k][RESULTS[f] / 4] = fields[k][f];
    }
};

Results results_of(void *controller, uint64_t rdx, uint32_t id)
{
    Results r;
    uint64_t real = uint64_t(controller);
    uint64_t begin = word(real + CONTROLLER_ENTITIES), end = word(real + CONTROLLER_ENTITIES_END);
    if (end <= begin || (end - begin) / 8 <= id)
        return r;
    uint64_t entity = word(begin + uint64_t(id) * 8);
    for (int k = 0; entity && k < 2; k++) {
        uint64_t component = word(entity + COMPONENTS[k]);
        if (!component)
            continue;
        using Result = void *(void *, uint64_t);
        auto *get = reinterpret_cast<Result *>(word(word(component) + COMPONENT_RESULT_SLOT));
        r.at[k] = static_cast<uint32_t *>(get(reinterpret_cast<void *>(component), rdx));
    }
    return r;
}

void check_stock(void *controller, uint64_t rdx, uint64_t vehicles, uint32_t id)
{
    Results before = results_of(controller, rdx, id);
    before.read();
    run_view(controller, rdx, vehicles, id);
    Results port = before;
    port.read();
    before.write();
    input_hook->unsafe_call<void>(controller, rdx);
    Results game = before;
    game.read();
    uint32_t n = checked.fetch_add(1) + 1;
    if (n == 1)
        swofty::log("[cap] vehicle system: TEST ONLY: %s=1 runs the input port against the game's call for cars below 26",
                    CHECK_ENV);
    if (std::memcmp(port.fields, game.fields, sizeof port.fields) == 0)
        return;
    uint32_t d = differed.fetch_add(1) + 1;
    if (d > CHECK_LINES)
        return;
    char port_text[64], game_text[64];
    port.text(port_text);
    game.text(game_text);
    swofty::log("[cap] vehicle system: input port differs for car %u (%u of %u calls): port %s, game %s", id, d, n, port_text,
                game_text);
}

void car_input(void *controller, uint64_t rdx)
{
    uint32_t id = uint8_t(rdx);
    uint64_t vehicles = controller ? word(uint64_t(controller) + CONTROLLER_VEHICLES) : 0;
    if (!vehicles || vehicles != ext::latest(plan))
        return input_hook->unsafe_call<void>(controller, rdx);
    if (!port_seen.exchange(true))
        swofty::log("[cap] vehicle system: the input port's first call, car %u, is on thread %lu", id, GetCurrentThreadId());
    if (id >= GAME_SLOTS)
        return run_view(controller, rdx, vehicles, id);
    if (checking.load(std::memory_order_relaxed))
        return check_stock(controller, rdx, vehicles, id);
    input_hook->unsafe_call<void>(controller, rdx);
}

bool check_on(const char *env)
{
    char value[16] = {};
    DWORD n = GetEnvironmentVariableA(env, value, sizeof value);
    return n && n < sizeof value && std::strcmp(value, "1") == 0;
}

// A list hook, placed and claimed with the plan's other hooks; a hook that cannot be claimed stays allocated, disabled.
safetyhook::MidHook *place(const char *what, safetyhook::MidHookFn fn)
{
    uint64_t at = swofty::api->resolve(what);
    if (!at) {
        swofty::log("[cap] vehicle system: %s does not resolve, so nothing keeps the game's count", what);
        return nullptr;
    }
    auto *h = new safetyhook::MidHook;
    ::runtime::loader::Installed r = ::runtime::loader::install(*h, uintptr_t(at), what, fn);
    if (!r) {
        swofty::log("[cap] vehicle system: %s", r.why.c_str());
        delete h;
        return nullptr;
    }
    if (claim_hook(plan, what, at, h->original_bytes().size()))
        return h;
    (void)h->disable();
    return nullptr;
}

// The input port is placed disabled, claimed, and enabled once input_hook holds it, so its first call finds the
// trampoline. Without it the plan still applies: cars from 26 then get no steering ratio.
void place_port()
{
    uint64_t at = swofty::api->resolve(CAR_INPUT);
    if (!at) {
        swofty::log("[cap] vehicle system: %s does not resolve, so cars from 26 get no steering ratio", CAR_INPUT);
        return;
    }
    auto *h = new safetyhook::InlineHook;
    void *detour = reinterpret_cast<void *>(&car_input);
    auto flags = safetyhook::InlineHook::StartDisabled;
    ::runtime::loader::Installed r = ::runtime::loader::install(*h, uintptr_t(at), CAR_INPUT, detour, flags);
    if (!r) {
        swofty::log("[cap] vehicle system: %s; cars from 26 get no steering ratio", r.why.c_str());
        delete h;
        return;
    }
    if (!claim_hook(plan, CAR_INPUT, at, h->original_bytes().size())) {
        swofty::log("[cap] vehicle system: cars from 26 get no steering ratio");
        return;
    }
    input_hook = h;
    if (!h->enable())
        swofty::log("[cap] vehicle system: the hook on %s could not be enabled; cars from 26 get no steering ratio", CAR_INPUT);
}

void place_track_trace()
{
    if (!check_on(TRACK_TRACE_ENV))
        return;
    const uint64_t at = swofty::api->resolve(TRACK_FACTOR);
    if (!at) {
        swofty::log("[cap] tyre track: %s does not resolve; trace disabled", TRACK_FACTOR);
        return;
    }
    auto *h = new safetyhook::InlineHook;
    ::runtime::loader::Installed r = ::runtime::loader::install(*h, uintptr_t(at), TRACK_FACTOR,
                                                               reinterpret_cast<void *>(&track_factor),
                                                               safetyhook::InlineHook::StartDisabled);
    if (!r) {
        swofty::log("[cap] tyre track: %s; trace disabled", r.why.c_str());
        delete h;
        return;
    }
    if (!claim_hook(plan, TRACK_FACTOR, at, h->original_bytes().size()))
        return;
    track_hook = h;
    if (!h->enable()) {
        swofty::log("[cap] tyre track: the hook on %s could not be enabled", TRACK_FACTOR);
        return;
    }
    tracing_track.store(true, std::memory_order_relaxed);
    swofty::log("[cap] tyre track: recording read-only VehicleSystem snapshots and stock return values");
}

void publish_owner(void *owner, uint32_t) { runtime::field_census::publish("vsys", owner); }

bool install_hooks(uint64_t, uint64_t)
{
    start_hook = place(LIST_START, on_list_start);
    built_hook = start_hook ? place(LIST_BUILT, on_list_built) : nullptr;
    if (!built_hook) {
        if (start_hook)
            (void)start_hook->disable();
        return false;
    }
    checking = check_on(CHECK_ENV);
    place_port();
    place_track_trace();
    return true;
}

}

constinit const Plan plan{
    .name = "vehicle system",
    .env = "SWOFTY_CAP_VEHICLE_SYSTEM",
    .owner = Owner::heap("site_Game_VehicleSystem_AllocSize", SYSTEM_SIZE, 0, "g_Game_VehicleSystem"),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = install_hooks,
    .extensions = EXTENSIONS,
    .ready = "site_Game_VehicleSystem_Allocated",
    .leaves = LEAVES,
    .owner_ready = publish_owner,
};

}
