// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The AI's failure planner, Ai_CannedEvents_ScheduleRace (KB 0x1409b9aa0, Steam 0x1409b9af0), draws the race's
// retirements and faults from the car list [self+0xf0]+0x198 (16-byte entries, one per car). Each draw first stores a
// weight per car in a float[24] on its stack at rsp+0x80, with the car's list index and no bound, then walks the list
// again subtracting the weights from a random total. Its scratch message at rsp+0xe0 follows the array, then the saved
// pointer at rsp+0x120 (read back at 0x1409ba919), the divisor at rsp+0x128 (div at 0x1409ba78f), the saved r14 at
// rsp+0x138 and another scratch at rsp+0x140: car 24 on lands in the scratch, car 40 on in those saved values. The array
// has eight indexed sites in three draws: four stores, a zeroing store, a load and two subtractions.
//
// The hooks sit on the eight sites and take the cars at or past 24: each runs its site's operation on a per-thread
// float[VEHICLES] instead of the stack and resumes after the instruction, so the stack array keeps cars 0 to 23 and
// nothing past it is written. The planner runs on one thread at a time and fills each car's weight before its draw
// reads it, so the per-thread array holds what the stack would have.
//
// SWOFTY_CAP_AI_FAILURE_WEIGHTS=1 turns it on (off by default), on the Steam 1.0.145 image only.
// SWOFTY_CAP_AI_FAILURE_WEIGHTS_CHECK=1 (diagnostics) also copies every store of a car below the capacity into the
// per-thread array and compares it with the stack at every read: `[cap] ai failure weights check`. A read of a weight
// the game never stored in that call (a draw whose fill skipped the car) can differ without a fault.
// SWOFTY_CAP_AI_FAILURE_WEIGHTS_TEST_CAP=n (tests only, 1 to 23) moves the cars from n on to the per-thread array, so a
// stock field runs the hooks' operations.
namespace failure_weights_attach {

constexpr const char *NAME = "ai failure weights";
constexpr uint64_t ARRAY = 0x80;
constexpr uint64_t STOCK_WEIGHTS = 24;

enum class Op : uint8_t { store_xmm6, store_xmm0, store_zero, load_xmm14, sub_xmm0 };
enum class Index : uint8_t { rbx, r8, r14, r15, r9_bytes };

struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    Op op;
    Index index;
};

constexpr uint8_t STORE_RBX_XMM6[] = {0xc5, 0xfa, 0x11, 0xb4, 0x9c, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t ZERO_R14[] = {0x42, 0xc7, 0x84, 0xb4, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t LOAD_R14_XMM14[] = {0xc4, 0x21, 0x7a, 0x10, 0xb4, 0xb4, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t STORE_R9_XMM0[] = {0xc4, 0xa1, 0x7a, 0x11, 0x84, 0x0c, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t SUB_R8_XMM0[] = {0xc4, 0xa1, 0x7a, 0x5c, 0x84, 0x84, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t STORE_R15_XMM0[] = {0xc4, 0xa1, 0x7a, 0x11, 0x84, 0xbc, 0x80, 0x00, 0x00, 0x00};

constexpr Site SITES[] = {
    {0x9b9f8f, STORE_RBX_XMM6, Op::store_xmm6, Index::rbx},
    {0x9ba069, STORE_RBX_XMM6, Op::store_xmm6, Index::rbx},
    {0x9ba2e6, ZERO_R14, Op::store_zero, Index::r14},
    {0x9ba350, LOAD_R14_XMM14, Op::load_xmm14, Index::r14},
    {0x9baa8e, STORE_R9_XMM0, Op::store_xmm0, Index::r9_bytes},
    {0x9bab40, SUB_R8_XMM0, Op::sub_xmm0, Index::r8},
    {0x9baed9, STORE_R15_XMM0, Op::store_xmm0, Index::r15},
    {0x9bb034, SUB_R8_XMM0, Op::sub_xmm0, Index::r8},
};

uint64_t held = STOCK_WEIGHTS;
bool checking = false;
thread_local std::array<float, cap::VEHICLES> weights{};
std::atomic<bool> moved_seen{}, unbounded_seen{};
std::atomic<uint64_t> compared{}, differed{};

uint64_t index_of(Index i, const safetyhook::Context &c)
{
    switch (i) {
    case Index::rbx:
        return c.rbx;
    case Index::r8:
        return c.r8;
    case Index::r14:
        return c.r14;
    case Index::r15:
        return c.r15;
    case Index::r9_bytes:
        return c.r9 / sizeof(float);
    }
    return UINT64_MAX;
}

bool stores(Op op) { return op == Op::store_xmm6 || op == Op::store_xmm0 || op == Op::store_zero; }

float stored(Op op, const safetyhook::Context &c)
{
    return op == Op::store_xmm6 ? c.xmm6.f32[0] : op == Op::store_xmm0 ? c.xmm0.f32[0] : 0.0f;
}

void check(uint64_t car, const safetyhook::Context &c)
{
    float stack = 0.0f;
    std::memcpy(&stack, reinterpret_cast<const void *>(c.rsp + ARRAY + car * sizeof(float)), sizeof stack);
    const float mine = weights[car];
    uint64_t n = compared.fetch_add(1, std::memory_order_relaxed) + 1;
    if (std::memcmp(&stack, &mine, sizeof stack)) {
        uint64_t d = differed.fetch_add(1, std::memory_order_relaxed) + 1;
        if (d <= 4)
            swofty::log("[cap] %s check: car %llu differs: stack %g, hook %g", NAME, (unsigned long long)car,
                        double(stack), double(mine));
    }
    if (n == 1 || n == 100 || n == 10000 || n == 1000000)
        swofty::log("[cap] %s check: %llu reads compared, %llu differ", NAME, (unsigned long long)n,
                    (unsigned long long)differed.load(std::memory_order_relaxed));
}

void run(const Site &s, safetyhook::Context &c)
{
    const uint64_t car = index_of(s.index, c);
    if (car < held) {
        if (!checking)
            return;
        if (stores(s.op))
            weights[car] = stored(s.op, c);
        else
            check(car, c);
        return;
    }
    const bool bounded = car < cap::VEHICLES;
    if (!bounded && !unbounded_seen.exchange(true))
        swofty::log("[cap] %s: car %llu is past %u; its weight is left out (logged once)", NAME,
                    (unsigned long long)car, cap::VEHICLES);
    const float weight = bounded ? weights[car] : 0.0f;
    switch (s.op) {
    case Op::store_xmm6:
    case Op::store_xmm0:
    case Op::store_zero:
        if (bounded)
            weights[car] = stored(s.op, c);
        break;
    case Op::load_xmm14:
        c.xmm14 = {};
        c.xmm14.f32[0] = weight;
        break;
    case Op::sub_xmm0:
        c.xmm0.f32[0] = c.xmm0.f32[0] - weight;
        break;
    }
    c.rip = image_base() + s.rva + s.bytes.size();
    if (bounded && !moved_seen.exchange(true))
        swofty::log("[cap] %s: car %llu's weight goes to the per-thread array past the stack's %llu (logged once)", NAME,
                    (unsigned long long)car, (unsigned long long)held);
}

template <size_t I> void at(safetyhook::Context &c) { run(SITES[I], c); }

template <size_t... I> constexpr auto callbacks(std::index_sequence<I...>)
{
    return std::array<safetyhook::MidHookFn, sizeof...(I)>{at<I>...};
}

bool requested(const char *name)
{
    char value[2]{};
    return GetEnvironmentVariableA(name, value, sizeof value) == 1 && value[0] == '1';
}

bool test_cap()
{
    char value[16]{};
    DWORD n = GetEnvironmentVariableA("SWOFTY_CAP_AI_FAILURE_WEIGHTS_TEST_CAP", value, sizeof value);
    if (!n)
        return true;
    unsigned cars = 0;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), cars);
    if (n >= sizeof value || r.ec != std::errc{} || r.ptr != value + n || cars < 1 || cars >= STOCK_WEIGHTS) {
        swofty::log("[cap] %s refused: SWOFTY_CAP_AI_FAILURE_WEIGHTS_TEST_CAP must be 1 to %llu", NAME,
                    (unsigned long long)STOCK_WEIGHTS - 1);
        return false;
    }
    held = cars;
    swofty::log("[cap] %s: TEST ONLY: cars from %u on go to the per-thread array, where the stack holds %llu; never set "
                "it outside a test",
                NAME, cars, (unsigned long long)STOCK_WEIGHTS);
    return true;
}

void install()
{
    if (!requested("SWOFTY_CAP_AI_FAILURE_WEIGHTS"))
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    if (!test_cap())
        return;
    checking = requested("SWOFTY_CAP_AI_FAILURE_WEIGHTS_CHECK");
    constexpr size_t N = std::size(SITES);
    constexpr auto fns = callbacks(std::make_index_sequence<N>{});
    std::array<cap::hooked::Extent, N> extents{};
    for (size_t i = 0; i < N; ++i) {
        const uintptr_t where = image_base() + SITES[i].rva;
        extents[i] = {where, static_cast<uint32_t>(SITES[i].bytes.size()), 0};
        size_t a = 0, b = 0;
        if (!swofty::mem::readable(where, SITES[i].bytes.size()) ||
            std::memcmp(reinterpret_cast<const void *>(where), SITES[i].bytes.data(), SITES[i].bytes.size()) ||
            cap::hooked::overlap(std::span(extents).subspan(i, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: site 0x%llx differs or is claimed", NAME, (unsigned long long)where);
            return;
        }
    }
    std::array<safetyhook::MidHook, N> staged;
    for (size_t i = 0; i < N; ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), fns[i],
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != SITES[i].bytes.size()) {
            swofty::log("[cap] %s refused: hook window differs at 0x%llx", NAME, (unsigned long long)extents[i].at);
            return;
        }
        staged[i] = std::move(*hook);
    }
    bool enabled_all = true;
    for (auto &hook : staged)
        if (!hook.enable()) {
            enabled_all = false;
            break;
        }
    if (!enabled_all) {
        for (auto &hook : staged)
            (void)hook.disable();
        for (auto &hook : staged)
            held_ready().push_back(std::move(hook));
        swofty::log("[cap] %s refused: all %zu hooks must enable", NAME, N);
        return;
    }
    for (size_t i = 0; i < N; ++i) {
        claims().add(NAME, "exact Steam failure planner weight site", extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    swofty::log("[cap] %s attached: the failure planner's cars from %llu to %u keep their weights off its stack%s", NAME,
                (unsigned long long)held, cap::VEHICLES - 1, checking ? "; check on" : "");
}

} // namespace failure_weights_attach
