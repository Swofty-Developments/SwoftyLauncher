#include "core/capacity/plans_car_physics_slots.hpp"

#include "core/capacity/relocate.hpp"
#include "core/guards/cars/tow_pass.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/runtime/loader/hook_install.hpp"

#include <safetyhook.hpp>

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <atomic>
#include <cstring>
#include <iterator>
#include <utility>

// RacingVehicles (vtable 0x145bf9eb0, singleton g_Live_RacingVehicles at Steam 0x146ce92b8): its factory (Steam
// 0x14772d780, a .trace/.data1 body, the constructor's one caller) allocates 0x3fb0 bytes, align 0x10
// (site_Car_RacingVehicles_AllocSize), and calls the constructor (Steam 0x14463ca30). The object keeps one 0x1f0-byte
// physics slot per car id from +0x170, room for 32 (+0x170..+0x3f70), then a 0x40-byte tail at +0x3f70..+0x3fb0:
// +0x3f70 the token pool, +0x3f78 the tyre deformation bodies, +0x3f90 the job counter, +0x3f98 the pair, and
// +0x3fa0/+0x3fa8 the car reset delegate.
//
// Protected .trace code reads and writes that +0x3f70..+0x3fb0 tail in place (including BaseVehicleSystem slot 12
// 0x144636670 -> 0x1549c0f00 reading +0x3f78, slot 2 0x144636160 -> 0x1549bda2c writing +0x3f98, 0x154aad4c6 and
// 0x154b7c4b6 reading +0x3f70, and 0x154d15869 reading +0x3f78 alongside integrity checks). Only five sites in the
// entire image touch the 0x1f0-byte slots: the constructor's slot loop (0x14463cb70..0x14463cd1c), Initialise's slot
// loop (0x14463e300..0x14463e326), Car_Physics_UnregisterHooks's slot loop (0x144646490..0x1446464a9),
// Car_Physics_UpdateCarFrame's slot multiply (0x144645718), and the slot +0x134 float reader behind the .tls$ thunk
// 0x140aadea0 -> 0x14901abe0.
//
// The plan therefore keeps slots 0..31 (+0x170..+0x3f70) and the 0x40-byte tail (+0x3f70..+0x3fb0) in place, grows the
// heap allocation to 0x7db0 bytes, and places slots 32..63 immediately after the tail at +0x3fb0..+0x7db0
// (slot_offset(id) = 0x170 + id * 0x1f0 + (id >= 32 ? 0x40 : 0), still 16-byte aligned for vmovaps). Four mid hooks on
// the .tls$ slot loops and frame update plus one inline detour on the .tls$ thunk 0x140aadea0 route ids 32..63 to the
// appended slots without patching any .trace byte.
//
// SWOFTY_CAP_CAR_PHYSICS_SLOTS=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the car physics
// slot clamp (SWOFTY_CAP_CAR_PHYSICS_SLOT_CLAMP) stands down. SWOFTY_CAP_CAR_PHYSICS_SLOTS_CHECK=1 logs the first
// physics frame update and slot float read past slot 31.

namespace swofty_core::capacity::car_physics_slots {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;

constexpr const char *NAME = "car physics slots";
constexpr const char *ENV = "SWOFTY_CAP_CAR_PHYSICS_SLOTS";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_CAR_PHYSICS_SLOTS_CHECK";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_CAR_PHYSICS_SLOTS"));
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_CAR_PHYSICS_SLOTS_CHECK"));
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t STOCK_SIZE = 0x3fb0;
constexpr uint32_t SLOTS = 0x170, SLOT = 0x1f0, STOCK_SLOTS = 32;
constexpr uint32_t TAIL = 0x3f70, TAIL_SIZE = STOCK_SIZE - TAIL;
constexpr uint32_t EXTRA_SLOTS = STOCK_SIZE;
constexpr uint32_t GROWN_SIZE = EXTRA_SLOTS + (VEHICLES - STOCK_SLOTS) * SLOT;
static_assert(SLOTS + STOCK_SLOTS * SLOT == TAIL && TAIL_SIZE == 0x40);
static_assert(EXTRA_SLOTS % 0x10 == 0 && SLOT % 0x10 == 0 && GROWN_SIZE == 0x7db0);

// The constructor's store of the new object into g_Live_RacingVehicles: mov [rip + disp32], rsi.
constexpr uintptr_t PUBLISH_RVA = 0x463d023;
constexpr uint8_t PUBLISH[] = {0x48, 0x89, 0x35};

// Constructor slot loop (0x14463cb70..0x14463cd1c -> 0x14463cffe).
constexpr uintptr_t CTOR_LOOP_RVA = 0x463cb70;
constexpr uintptr_t CTOR_END_RVA = 0x463cd1c;
constexpr uintptr_t CTOR_TAIL_RVA = 0x463cffe;
constexpr uint8_t CTOR_END[] = {0xe9, 0xdd, 0x02, 0x00, 0x00};
constexpr uint8_t CTOR_TAIL[] = {0xc5, 0xf8, 0x57, 0xc0, 0xc5, 0xf8, 0x29, 0x07};

// Game_RacingVehicles_Initialise slot loop (0x14463e300..0x14463e326 -> 0x14463e328).
constexpr uintptr_t INIT_LOOP_RVA = 0x463e300;
constexpr uintptr_t INIT_STEP_RVA = 0x463e31f;
constexpr uintptr_t INIT_DONE_RVA = 0x463e328;
constexpr uint8_t INIT_STEP[] = {0x48, 0x81, 0xff, 0x70, 0x3f, 0x00, 0x00};

// Car_Physics_UnregisterHooks slot loop (0x144646490..0x1446464a9 -> 0x1446464ab).
constexpr uintptr_t UNREG_LOOP_RVA = 0x4646490;
constexpr uintptr_t UNREG_STEP_RVA = 0x46464a2;
constexpr uintptr_t UNREG_DONE_RVA = 0x46464ab;
constexpr uint8_t UNREG_STEP[] = {0x48, 0x81, 0xff, 0x70, 0x3f, 0x00, 0x00};

// Car_Physics_UpdateCarFrame slot stride (0x144645718) and epilogue (0x144645f92).
constexpr uintptr_t FRAME_STRIDE_RVA = 0x4645718;
constexpr uintptr_t FRAME_DONE_RVA = 0x4645f92;
constexpr uint8_t FRAME_STRIDE[] = {0x4c, 0x69, 0xf0, 0xf0, 0x01, 0x00, 0x00};
constexpr uint8_t FRAME_DONE[] = {0xc5, 0xf8, 0x28, 0xb4, 0x24, 0x90, 0x00, 0x00, 0x00};

// Slot +0x134 (+0x2a4 from owner) float reader: .tls$ thunk 0x140aadea0 -> .trace 0x14901abe0.
constexpr uintptr_t SLOT_FLOAT_THUNK_RVA = 0xaadea0;
constexpr uintptr_t SLOT_FLOAT_BODY_RVA = 0x901abe0;
constexpr uint8_t SLOT_FLOAT_THUNK[] = {0xe9, 0x3b, 0xcd, 0x56, 0x08};
constexpr uint8_t SLOT_FLOAT_BODY[] = {0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x48, 0x89,
                                       0xd6, 0x48, 0x89, 0xcf, 0x48, 0x8b, 0x49, 0x58};
constexpr uintptr_t SLOT_FLOAT_FIELD = 0x2a4;

constexpr Accessor ACCESSORS[] = {
    {"site_Car_RacingVehicles_AllocSize", Field::imm, STOCK_SIZE},
};

std::atomic<uint64_t> image{};
std::atomic<uint64_t> live_global{};
std::atomic<bool> checking{};
std::atomic<bool> said_frame{}, said_float{};
safetyhook::InlineHook *slot_float_hook = nullptr;

bool is_grown_owner(uint64_t owner) { return owner != 0 && cap::ext::latest(plan) == owner; }

void ctor_loop_end(safetyhook::Context &c)
{
    const uint64_t base = image.load(std::memory_order_relaxed);
    if (is_grown_owner(c.rsi)) {
        if (c.rbx == c.rsi + TAIL) {
            c.rbx = c.rsi + EXTRA_SLOTS;
            c.rdi = c.rsi + GROWN_SIZE;
            c.rip = base + CTOR_LOOP_RVA;
            return;
        }
        c.rdi = c.rsi + TAIL;
    }
    c.rip = base + CTOR_TAIL_RVA;
}

void init_loop_step(safetyhook::Context &c)
{
    const uint64_t base = image.load(std::memory_order_relaxed);
    if (!is_grown_owner(c.rsi)) {
        c.rip = base + (c.rdi == TAIL ? INIT_DONE_RVA : INIT_LOOP_RVA);
        return;
    }
    if (c.rdi == TAIL)
        c.rdi = EXTRA_SLOTS;
    c.rip = base + (c.rdi < GROWN_SIZE ? INIT_LOOP_RVA : INIT_DONE_RVA);
}

void unreg_loop_step(safetyhook::Context &c)
{
    const uint64_t base = image.load(std::memory_order_relaxed);
    if (!is_grown_owner(c.rsi)) {
        c.rip = base + (c.rdi == TAIL ? UNREG_DONE_RVA : UNREG_LOOP_RVA);
        return;
    }
    if (c.rdi == TAIL)
        c.rdi = EXTRA_SLOTS;
    c.rip = base + (c.rdi < GROWN_SIZE ? UNREG_LOOP_RVA : UNREG_DONE_RVA);
}

void frame_stride(safetyhook::Context &c)
{
    const uint64_t base = image.load(std::memory_order_relaxed);
    const uint64_t id = c.rax & 0xff;
    const uint64_t limit = is_grown_owner(c.rsi) ? VEHICLES : STOCK_SLOTS;
    if (id >= limit) {
        c.rip = base + FRAME_DONE_RVA;
        return;
    }
    const uint64_t shift = id >= STOCK_SLOTS ? TAIL_SIZE : 0;
    c.r14 = id * SLOT + shift;
    c.rip = base + FRAME_STRIDE_RVA + sizeof FRAME_STRIDE;
    if (id >= STOCK_SLOTS && checking.load(std::memory_order_relaxed) && !said_frame.exchange(true))
        swofty::log("[cap] %s check: updated physics frame for vehicle %llu at slot +0x%llx (logged once)", NAME,
                    (unsigned long long)id, (unsigned long long)(SLOTS + c.r14));
}

float on_slot_float(uintptr_t self, uint64_t id)
{
    if (id < STOCK_SLOTS)
        return slot_float_hook->call<float>(self, id);
    if (id >= VEHICLES || !self)
        return 0.0f;
    const uint64_t global = live_global.load(std::memory_order_relaxed);
    if (!global)
        return 0.0f;
    const uint64_t live = *reinterpret_cast<const uint64_t *>(global);
    if (!is_grown_owner(live))
        return 0.0f;
    const uintptr_t sub = *reinterpret_cast<const uintptr_t *>(self + 0x58);
    if (!sub)
        return 0.0f;
    const uintptr_t vtbl = *reinterpret_cast<const uintptr_t *>(sub);
    const auto active = reinterpret_cast<bool (*)(uintptr_t)>(*reinterpret_cast<const uintptr_t *>(vtbl + 0x1c8));
    if (!active(sub))
        return 0.0f;
    const uintptr_t vec = *reinterpret_cast<const uintptr_t *>(sub + 0xd70);
    if (!vec)
        return 0.0f;
    const uint32_t count =
        ((*reinterpret_cast<const uint32_t *>(vec + 0x30) - *reinterpret_cast<const uint32_t *>(vec + 0x28)) >> 3) & 0xffu;
    if (count <= id)
        return 0.0f;
    if (checking.load(std::memory_order_relaxed) && !said_float.exchange(true))
        swofty::log("[cap] %s check: read slot +0x134 float for vehicle %llu (logged once)", NAME, (unsigned long long)id);
    return *reinterpret_cast<const float *>(live + id * SLOT + TAIL_SIZE + SLOT_FLOAT_FIELD);
}

struct HookSite {
    const char *site;
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn fn;
};

constexpr HookSite SITES[] = {
    {"Ne_VehicleModule_Ctor+0x2ec (slot loop end)", CTOR_END_RVA, CTOR_END, ctor_loop_end},
    {"Game_RacingVehicles_Initialise+0xcef (slot loop end)", INIT_STEP_RVA, INIT_STEP, init_loop_step},
    {"Car_Physics_UnregisterHooks+0x262 (slot loop end)", UNREG_STEP_RVA, UNREG_STEP, unreg_loop_step},
    {"Car_Physics_UpdateCarFrame+0x88 (slot stride)", FRAME_STRIDE_RVA, FRAME_STRIDE, frame_stride},
};

safetyhook::MidHook *place(const HookSite &s)
{
    const uint64_t at = image.load(std::memory_order_relaxed) + s.rva;
    if (!swofty::mem::readable(uintptr_t(at), s.bytes.size()) ||
        std::memcmp(reinterpret_cast<const void *>(at), s.bytes.data(), s.bytes.size())) {
        swofty::log("[cap] %s: the code at %s (0x%llx) differs", NAME, s.site, (unsigned long long)at);
        return nullptr;
    }
    auto *h = new safetyhook::MidHook;
    ::runtime::loader::Installed r = ::runtime::loader::install(*h, uintptr_t(at), s.site, s.fn);
    if (!r) {
        swofty::log("[cap] %s: %s", NAME, r.why.c_str());
        delete h;
        return nullptr;
    }
    if (h->original_bytes().size() == s.bytes.size() && claim_hook(plan, s.site, at, s.bytes.size()))
        return h;
    swofty::log("[cap] %s: the hook at %s does not cover exactly its %zu bytes or is claimed", NAME, s.site, s.bytes.size());
    (void)h->disable();
    return nullptr;
}

safetyhook::MidHook *mid_hooks[std::size(SITES)] = {};

bool check_bytes(uint64_t at, std::span<const uint8_t> expected, const char *what)
{
    if (swofty::mem::readable(uintptr_t(at), expected.size()) &&
        !std::memcmp(reinterpret_cast<const void *>(at), expected.data(), expected.size()))
        return true;
    swofty::log("[cap] %s: %s at 0x%llx differs", NAME, what, (unsigned long long)at);
    return false;
}

bool prepare()
{
    char value[runtime::env_switch::VALUE];
    if (!runtime::env_switch::read(ENV, value)) {
        swofty::log("[cap] %s: %s is %s, not 1, so the plan is refused", NAME, ENV, value);
        return false;
    }
    if (runtime::running_build() != STEAM) {
        swofty::log("[cap] %s: Steam 1.0.145 only, so the plan is refused", NAME);
        return false;
    }
    if (!runtime::tow_pass::admits()) {
        swofty::log("[cap] %s: the slipstream pass guard cannot arm (SWOFTY_TOW_PASS off or its gate does "
                    "not hold), and without it Car_Physics_PreAdvance overruns its stack arrays past 26 cars, so the plan "
                    "is refused",
                    NAME);
        return false;
    }
    const Layout l = layout(plan);
    if (!l.ok || l.size != GROWN_SIZE) {
        swofty::log("[cap] %s: the grown owner is not 0x%x bytes (%s), so the plan is refused", NAME, GROWN_SIZE,
                    l.ok ? "the layout moved" : l.error);
        return false;
    }
    checking.store(runtime::env_switch::on(CHECK_ENV), std::memory_order_relaxed);
    return true;
}

bool finish(uint64_t, uint64_t)
{
    const uint64_t base = cap::game_image();
    image.store(base, std::memory_order_relaxed);
    const uint64_t at = base + PUBLISH_RVA;
    if (!check_bytes(at, PUBLISH, "the constructor's singleton store") ||
        !check_bytes(base + CTOR_TAIL_RVA, CTOR_TAIL, "the constructor's tail zeroing") ||
        !check_bytes(base + FRAME_DONE_RVA, FRAME_DONE, "Car_Physics_UpdateCarFrame's epilogue") ||
        !check_bytes(base + SLOT_FLOAT_THUNK_RVA, SLOT_FLOAT_THUNK, "the slot float reader thunk") ||
        !check_bytes(base + SLOT_FLOAT_BODY_RVA, SLOT_FLOAT_BODY, "the slot float reader body"))
        return false;
    int32_t disp = 0;
    std::memcpy(&disp, reinterpret_cast<const void *>(at + sizeof PUBLISH), sizeof disp);
    const uint64_t global_addr = at + sizeof PUBLISH + sizeof disp + disp;
    uint64_t live = 0;
    std::memcpy(&live, reinterpret_cast<const void *>(global_addr), sizeof live);
    if (live) {
        swofty::log("[cap] %s: a RacingVehicles object exists already (0x%llx), so the grown size comes too late", NAME,
                    (unsigned long long)live);
        return false;
    }
    live_global.store(global_addr, std::memory_order_relaxed);

    for (size_t i = 0; i < std::size(SITES); i++) {
        mid_hooks[i] = place(SITES[i]);
        if (mid_hooks[i])
            continue;
        for (size_t j = 0; j < i; j++)
            (void)mid_hooks[j]->disable();
        return false;
    }

    const uint64_t thunk_at = base + SLOT_FLOAT_THUNK_RVA;
    if (!claim_hook(plan, "slot float reader thunk", thunk_at, sizeof SLOT_FLOAT_THUNK)) {
        for (safetyhook::MidHook *h : mid_hooks)
            (void)h->disable();
        return false;
    }
    void *const target = reinterpret_cast<void *>(thunk_at);
    auto inl = safetyhook::InlineHook::create(target, reinterpret_cast<void *>(&on_slot_float));
    if (!inl) {
        swofty::log("[cap] %s: the detour at 0x%llx failed", NAME, (unsigned long long)thunk_at);
        for (safetyhook::MidHook *h : mid_hooks)
            (void)h->disable();
        return false;
    }
    slot_float_hook = new safetyhook::InlineHook(std::move(*inl));

    swofty::log("[cap] %s: %u physics slots of 0x%x bytes (+0x%x..+0x%x and +0x%x..+0x%x, tail kept in place at +0x%x); "
                "4 loop/stride hooks and 1 slot reader detour%s",
                NAME, VEHICLES, SLOT, SLOTS, TAIL, EXTRA_SLOTS, GROWN_SIZE, TAIL,
                checking.load(std::memory_order_relaxed) ? ", check on" : "");
    return true;
}

}

const Plan plan{
    .name = NAME,
    .env = ENV,
    .owner = Owner::heap("site_Car_RacingVehicles_AllocSize", STOCK_SIZE, GROWN_SIZE),
    .moves = {},
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Car_RacingVehicles_Allocated",
    .prepare = prepare,
};

bool grown() { return applied(plan); }

}
