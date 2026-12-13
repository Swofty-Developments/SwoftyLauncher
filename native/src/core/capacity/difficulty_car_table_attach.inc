// Included by relocate.cpp after exact_attach.inc to share the code-first Steam image and claim ledger.
//
// Game_SessionStateEnter_EnterCheckVehiclesPostQueuedMessage (0x142d5dc00) invokes VehicleSystem's difficulty observer
// chain (0x142f46b60 -> 0x14f375240 -> 0x142f46e80 -> 0x14f378850) for every car index 0 <= edi < count in the grown
// VehicleSystem vector. When AI difficulty is above 100 (101..110), the observer callback (.tls$ thunk 0x142423b00 ->
// .trace body 0x14c6c4f80) scales [car->chassis + 0x330] from the car's mass, reading the car pointer out of the stock
// 32-slot g_Sess_VehicleTable (0x146cea6e0) at 0x14c6c5157 (`lea rax, [rip - 0x59daa7e]; mov rax, [rax + rdi*8]`) with
// no g_Sess_VehicleCount bound (unlike the other .trace readers of g_Sess_VehicleTable, which all bound by the clamped
// mirror count). At car index 32 it reads past the stock table and faults reading [rax + 0x98] (run 20261213-165057-f1).
//
// The .trace body is never patched. Instead, port::clone copies the 0x228-byte body to an executable page near the
// image, retargets its one g_Sess_VehicleTable rip displacement (+0x1d7) to cap::live_vehicle_table().table (64 slots),
// and an inline detour on the .tls$ thunk 0x142423b00 sends car ids 0..31 to the stock body and 32..63 to the cloned
// copy.
//
// SWOFTY_CAP_DIFFICULTY_CAR_TABLE=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace difficulty_car_table_attach {

namespace ea = exact_attach;

constexpr const char *NAME = "difficulty car table";
constexpr const char *ENV = "SWOFTY_CAP_DIFFICULTY_CAR_TABLE";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_DIFFICULTY_CAR_TABLE"));

constexpr size_t STOCK_SLOTS = 32;
constexpr uintptr_t THUNK_RVA = 0x2423b00;
constexpr uintptr_t BODY_RVA = 0xc6c4f80;
constexpr size_t BODY_LEN = 0x228;
constexpr uint64_t BODY_HASH = 0xa70b80ac6551ac44ull;
constexpr size_t TABLE_LEA_OFF = 0x1d7;
constexpr size_t TABLE_LEA_LEN = 7;

constexpr uint8_t THUNK[] = {0xe9, 0x7b, 0x14, 0x2a, 0x0a};
constexpr uint8_t TABLE_LEA[] = {0x48, 0x8d, 0x05, 0x82, 0x55, 0x62, 0xfa, 0x48, 0x8b, 0x04, 0xf8};

using ApplyFn = void (*)(uintptr_t self, uint32_t car_id, uint8_t flag, uint8_t extra);

safetyhook::InlineHook *thunk_hook = nullptr;
ApplyFn ported_fn = nullptr;
std::atomic<bool> said{};

uint64_t body_fnv1a(const uint8_t *p, size_t n)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

void on_apply(uintptr_t self, uint32_t car_id, uint8_t flag, uint8_t extra)
{
    const uint32_t id = car_id & 0xffu;
    if (id < STOCK_SLOTS) {
        thunk_hook->call<void>(self, car_id, flag, extra);
        return;
    }
    if (id >= cap::VEHICLES || !ported_fn)
        return;
    if (!said.exchange(true))
        swofty::log("[cap] %s: routed vehicle %u past the stock %zu-slot table to the 64-slot copy (logged once)", NAME,
                    id, STOCK_SLOTS);
    ported_fn(self, car_id, flag, extra);
}

void install()
{
    if (!ea::switched_on(ENV))
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    if (!cap::applied(cap::vehicle_table_plan)) {
        swofty::log("[cap] %s refused: the vehicle table plan has not applied", NAME);
        return;
    }
    const uint64_t live_table = cap::live_vehicle_table().table;
    if (!live_table) {
        swofty::log("[cap] %s refused: live vehicle table unavailable", NAME);
        return;
    }
    const ea::ExactBytes checks[] = {{THUNK_RVA, THUNK}, {BODY_RVA + TABLE_LEA_OFF, TABLE_LEA}};
    for (const ea::ExactBytes &b : checks)
        if (!ea::matches(b)) {
            swofty::log("[cap] %s refused: the code at 0x%llx differs", NAME, (unsigned long long)(image_base() + b.rva));
            return;
        }
    const uint64_t from = image_base() + BODY_RVA;
    if (!swofty::mem::readable(uintptr_t(from), BODY_LEN) ||
        body_fnv1a(reinterpret_cast<const uint8_t *>(from), BODY_LEN) != BODY_HASH) {
        swofty::log("[cap] %s refused: the body hash at 0x%llx differs", NAME, (unsigned long long)from);
        return;
    }
    const cap::hooked::Extent extent{image_base() + THUNK_RVA, sizeof THUNK, 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&extent, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: the thunk 0x%llx is claimed", NAME, (unsigned long long)extent.at);
        return;
    }
    constexpr size_t PAGE = 0x1000;
    const uint64_t page = allocate_near(PAGE);
    if (!page) {
        swofty::log("[cap] %s refused: no executable page near the image", NAME);
        return;
    }
    auto release = [&] { VirtualFree(reinterpret_cast<void *>(page), 0, MEM_RELEASE); };
    std::memset(reinterpret_cast<void *>(page), 0xcc, PAGE);
    auto *out = reinterpret_cast<uint8_t *>(page);
    const cap::port::Built cloned = cap::port::clone(reinterpret_cast<const uint8_t *>(from), BODY_LEN, from, out, page,
                                                     {}, {}, nullptr, 0);
    if (!cloned.ok || !cap::port::put_rel32(out, TABLE_LEA_OFF + 3, live_table, page + TABLE_LEA_OFF + TABLE_LEA_LEN)) {
        swofty::log("[cap] %s refused: clone failed (%s)", NAME, cloned.ok ? "table out of rip reach" : cloned.error);
        release();
        return;
    }
    DWORD old_prot = 0;
    if (!VirtualProtect(out, PAGE, PAGE_EXECUTE_READ, &old_prot)) {
        swofty::log("[cap] %s refused: VirtualProtect failed", NAME);
        release();
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), out, BODY_LEN);

    void *const target = reinterpret_cast<void *>(extent.at);
    auto hook = safetyhook::InlineHook::create(target, reinterpret_cast<void *>(&on_apply));
    if (!hook) {
        swofty::log("[cap] %s refused: the detour at 0x%llx failed", NAME, (unsigned long long)extent.at);
        release();
        return;
    }
    ported_fn = reinterpret_cast<ApplyFn>(page);
    thunk_hook = new safetyhook::InlineHook(std::move(*hook));
    claims().add(NAME, "exact Steam difficulty car table thunk", extent);
    swofty::log("[cap] %s attached: thunk 0x%llx routes vehicles %zu..%u to cloned body 0x%llx on live table 0x%llx",
                NAME, (unsigned long long)extent.at, STOCK_SLOTS, cap::VEHICLES - 1, (unsigned long long)page,
                (unsigned long long)live_table);
}

} // namespace difficulty_car_table_attach
