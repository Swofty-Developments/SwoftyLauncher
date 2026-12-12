#include "core/capacity/plans_illegal_overtake.hpp"

#include "core/capacity/relocate.hpp"
#include "core/capacity/wide_plan.hpp"
#include "core/runtime/build.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <utility>

// A clamp on the misconduct manager's illegal overtake data (vtable 0x14584efa0, 0x240 bytes, built in
// Sess_MisconductManager_Ctor, manager +0x78), until its event records are relocated to hold 64-bit masks. It keeps two
// 0xb0-byte halves at +0x60 and +0x110 (flags +0x1d8: bit 0 half A, bit 1 half B), each with seven 32-bit car masks
// (half +0x20 to +0x80, step 0x10) and two containers of per-car entries holding a 32-bit mask of other cars (+0x8 of
// each 16-byte entry). Sess_Rules_OrEventIdIntoSlotMasks, the one writer, takes a 0x28-byte event record {u8 car, u8
// type, u32 other cars at +4, ...}: it sets the car's bit in the type's mask and ORs the record's mask into the car's
// entry. Six readers build a car's bit with `shl r32, cl` and test it against a mask or an entry's mask:
// Sess_Flags_UpdateYellowReasons, Sess_Misconduct_UpdateWatchedVehicles, Sess_Misconduct_UpdatePerVehicleBlockingAndOvertake,
// Game_Engineer_OnSafetyCarMessage, 0x143584ee0 and 0x1435c3e10. Every mask is 32-bit, so a car past 31 aliases onto
// the car 32 below it: it would be charged with that car's illegal overtakes, and that car with its.
//
// The clamp drops cars past 31 instead: a missed penalty rather than one charged to the wrong car. Each reader's `shl`
// runs on 64 bits (plans_illegal_overtake_sites.inc), so the bit of a car past 31 lands in the upper half, which the
// 32-bit tests after it never see: such a car is in no mask and no entry. A mid hook in the writer, after its type
// checks (0x14358b0f0), returns through its epilogue for a record whose car is past 31 (0xff, no car, stays as it is),
// and logs the first such car once. For cars 0 to 31 every instruction computes what the game's does.
// Not covered: the producers of a record's other-car mask, which alias a car past 31 into it.
//
// SWOFTY_CAP_ILLEGAL_OVERTAKE_CLAMP=1 turns it on (off by default), on Steam 1.0.145 only.

namespace swofty_core::capacity::illegal_overtake {

namespace {

constexpr const char *ENV = "SWOFTY_CAP_ILLEGAL_OVERTAKE_CLAMP";
constexpr uint32_t DATA_SIZE = 0x240;
constexpr uint8_t MASK_CARS = 32, NO_CAR = 0xff;

#include "core/capacity/plans_illegal_overtake_sites.inc"

static_assert(wide_plan::rows_ok(ILLEGAL_OVERTAKE_SITES));

constexpr runtime::Sig WRITER{"illegal overtake writer after its type checks",
                              "48 89 D7 48 89 CE 41 0F B6 C8 48 69 D9 B0 00 00 00",
                              0x358b0f0,
                              runtime::Sig::addr,
                              0,
                              0,
                              0,
                              ".tls$"};
constexpr size_t WRITER_LENGTH = 6;
constexpr uintptr_t WRITER_EPILOGUE_RVA = 0x358b25b;
constexpr uint8_t WRITER_EPILOGUE[] = {0x48, 0x83, 0xc4, 0x20, 0x5b, 0x5d, 0x5f, 0x5e, 0x41, 0x5e, 0xc3};

uint64_t epilogue = 0;
std::atomic<bool> dropped_seen{false};

void on_writer(safetyhook::Context &c)
{
    const uint8_t car = *reinterpret_cast<const uint8_t *>(c.rdx);
    if (car < MASK_CARS || car == NO_CAR)
        return;
    if (!dropped_seen.exchange(true))
        swofty::log("[cap] illegal overtake clamp: car %u's illegal overtake event is dropped, the masks hold cars 0 to %u "
                    "(logged once, for the first car past them)",
                    unsigned(car), unsigned(MASK_CARS - 1));
    c.rip = epilogue;
}

bool prepare() { return wide_plan::steam_only(plan); }

bool finish(uint64_t, uint64_t)
{
    const uint64_t at = swofty::api->module_base() + WRITER_EPILOGUE_RVA;
    if (!swofty::mem::readable(uintptr_t(at), sizeof WRITER_EPILOGUE) ||
        std::memcmp(reinterpret_cast<const void *>(at), WRITER_EPILOGUE, sizeof WRITER_EPILOGUE) != 0) {
        swofty::log("[cap] %s: the writer's epilogue at 0x%llx is not the one the clamp returns through", plan.name,
                    (unsigned long long)at);
        return false;
    }
    epilogue = at;
    auto writer = wide_plan::mid(plan, WRITER, WRITER_LENGTH, on_writer);
    if (!writer)
        return false;
    safetyhook::MidHook hooks[] = {std::move(*writer)};
    if (!wide_plan::keep(hooks))
        return false;
    swofty::log("[cap] illegal overtake clamp: the six readers see no bit for cars past %u and the writer drops their "
                "events",
                unsigned(MASK_CARS - 1));
    return true;
}

}

const Plan plan{
    .name = "illegal overtake clamp",
    .env = ENV,
    .owner = Owner::heap("Sess_MisconductManager_Ctor+0x626", DATA_SIZE),
    .moves = {},
    .accessors = ILLEGAL_OVERTAKE_SITES,
    .finish = finish,
    .prepare = prepare,
};

}
