// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Snd_GameAudioManager's traffic-density update (0x140a0d292) clears 26 floats at [this + 0xf2c..+0xf93] via 0x140a02b40,
// writes one signed track-distance float per live vehicle into [this + rbx*4 + 0xf2c] for 0 <= rbx < g_Sess_VehicleCount
// (0x140a0d3f9), and then walks [this + 0xf2c..+0xf94) in pairs (0x140a0d4af..0x140a0d50a) to count nearby cars into
// [this + 0xf28]. Past 26 vehicles the store overruns +0xf94 and at vehicle 29 overwrites [this + 0xfa0], the manager's
// CRITICAL_SECTION pointer that Snd_GameAudioManager_Update enters at 0x140a0639b.
//
// The three hooks redirect the 26-float buffer base (0x140a0d31d), the per-vehicle float store (0x140a0d3f9), and the
// pair-walk end pointer (0x140a0d4af) onto a 64-float thread_local buffer while mirroring indices 0..25 into the stock
// inline array.
//
// SWOFTY_CAP_AUDIO_CAR_DISTANCES=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace audio_car_distances_attach {

constexpr const char *NAME = "audio car distances";
constexpr const char *ENV = "SWOFTY_CAP_AUDIO_CAR_DISTANCES";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_AUDIO_CAR_DISTANCES"));

constexpr size_t STOCK_SLOTS = 26;
constexpr uint32_t FLT_MIN_BITS = 0x00800000u;
static_assert(cap::VEHICLES % 2 == 0);

constexpr uintptr_t BASE_LOAD_RVA = 0xa0d31d;
constexpr uintptr_t INIT_FILL_RVA = 0xa0d324;
constexpr uintptr_t DIST_STORE_RVA = 0xa0d3f9;
constexpr uintptr_t AFTER_STORE_RVA = 0xa0d403;
constexpr uintptr_t END_LOAD_RVA = 0xa0d4af;
constexpr uintptr_t COUNT_LOAD_RVA = 0xa0d4b6;

constexpr uint8_t BASE_LOAD[] = {0x48, 0x8d, 0xb0, 0x2c, 0x0f, 0x00, 0x00};
constexpr uint8_t INIT_FILL[] = {0xc7, 0x84, 0x24, 0x30, 0x02, 0x00, 0x00, 0x00, 0x00, 0x80, 0x00};
constexpr uint8_t DIST_STORE[] = {0xc4, 0xc1, 0x7a, 0x11, 0x84, 0x9e, 0x2c, 0x0f, 0x00, 0x00};
constexpr uint8_t AFTER_STORE[] = {0xc4, 0xc1, 0x78, 0x2e, 0xc1};
constexpr uint8_t END_LOAD[] = {0x48, 0x8d, 0x87, 0x94, 0x0f, 0x00, 0x00};
constexpr uint8_t COUNT_LOAD[] = {0x8b, 0x8f, 0x28, 0x0f, 0x00, 0x00};

thread_local std::array<uint32_t, cap::VEHICLES> distances{};
std::atomic<bool> said_above_stock{};

void base_load(safetyhook::Context &c)
{
    distances.fill(FLT_MIN_BITS);
    c.rsi = reinterpret_cast<uintptr_t>(distances.data());
    c.rip = image_base() + BASE_LOAD_RVA + sizeof BASE_LOAD;
}

void dist_store(safetyhook::Context &c)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &c.xmm0, sizeof bits);
    if (c.rbx < cap::VEHICLES)
        distances[c.rbx] = bits;
    if (c.rbx < STOCK_SLOTS)
        *reinterpret_cast<uint32_t *>(c.r14 + c.rbx * sizeof(uint32_t) + 0xf2cu) = bits;
    else if (!said_above_stock.exchange(true))
        swofty::log("[cap] %s: vehicle index %llu routed to the %u-slot distance buffer instead of [r14+0xf2c] (logged once)",
                    NAME, (unsigned long long)c.rbx, cap::VEHICLES);
    c.rip = image_base() + DIST_STORE_RVA + sizeof DIST_STORE;
}

void end_load(safetyhook::Context &c)
{
    c.rsi = reinterpret_cast<uintptr_t>(distances.data());
    c.rax = reinterpret_cast<uintptr_t>(distances.data() + cap::VEHICLES);
    c.rip = image_base() + END_LOAD_RVA + sizeof END_LOAD;
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    const exact_attach::ExactBytes checks[] = {
        {INIT_FILL_RVA, INIT_FILL},
        {AFTER_STORE_RVA, AFTER_STORE},
        {COUNT_LOAD_RVA, COUNT_LOAD},
    };
    const exact_attach::ExactHook hooks[] = {
        {{BASE_LOAD_RVA, BASE_LOAD}, base_load},
        {{DIST_STORE_RVA, DIST_STORE}, dist_store},
        {{END_LOAD_RVA, END_LOAD}, end_load},
    };
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam audio manager car distance buffer"))
        return;
    swofty::log("[cap] %s attached: Snd_GameAudioManager uses a %u-slot distance buffer instead of its 26-float inline array",
                NAME, cap::VEHICLES);
}

} // namespace audio_car_distances_attach
