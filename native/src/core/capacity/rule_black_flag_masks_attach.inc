// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Sess_RuleManager stores its per-vehicle black-flag bitset in a 32-bit dword at [this + 0x1d08] and its black/orange
// warning bitset in a 32-bit dword at [this + 0x1d0c]. Its writers (0x143575520, 0x143575cf0, 0x14356dc8d) shift a 32-bit
// register by `cl = vehicle_id` (which x86 masks to `cl & 31`), and its readers (Sess_Rules_ApplyBlackFlag 0x14356d1c0,
// Sess_Rules_DisqualifyForPenaltyPoints 0x14356d6b0, Sess_Rules_ClearVehicleRuleFlags 0x14356b630, and the four reset
// walks) test `id & 31` with `shl` or `bt eax, reg32`. Past 32 vehicles any black flag on car `n` simultaneously
// disqualifies car `n + 32` and vice versa.
//
// The mid hooks keep IDs 0..31 in [this + 0x1d08] and [this + 0x1d0c] and route IDs 32..63 to a per-manager high-32-bit
// side table.
//
// SWOFTY_CAP_RULE_BLACK_FLAG_MASKS=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace rule_black_flag_masks_attach {

constexpr const char *NAME = "rule black flag masks";
constexpr const char *ENV = "SWOFTY_CAP_RULE_BLACK_FLAG_MASKS";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_RULE_BLACK_FLAG_MASKS"));

constexpr uint8_t STOCK_BITS = 32;
constexpr uintptr_t BF_OFF = 0x1d08;
constexpr uintptr_t WARN_OFF = 0x1d0c;

struct HighEntry {
    std::atomic<uintptr_t> mgr{0};
    std::atomic<uint32_t> bf{0};
    std::atomic<uint32_t> warn{0};
};

std::array<HighEntry, 8> high_table{};
std::atomic<bool> said_high{};

HighEntry *entry_for(uintptr_t mgr, bool create)
{
    if (!mgr)
        return nullptr;
    for (auto &e : high_table)
        if (e.mgr.load(std::memory_order_acquire) == mgr)
            return &e;
    if (!create)
        return nullptr;
    for (auto &e : high_table) {
        uintptr_t expected = 0;
        if (e.mgr.compare_exchange_strong(expected, mgr, std::memory_order_acq_rel)) {
            e.bf.store(0, std::memory_order_relaxed);
            e.warn.store(0, std::memory_order_relaxed);
            return &e;
        }
        if (expected == mgr)
            return &e;
    }
    // Single active RuleManager fallback: overwrite slot 0 if 8 distinct managers ever existed across sessions.
    high_table[0].bf.store(0, std::memory_order_relaxed);
    high_table[0].warn.store(0, std::memory_order_relaxed);
    high_table[0].mgr.store(mgr, std::memory_order_release);
    return &high_table[0];
}

void note_high(uint8_t id)
{
    if (!said_high.exchange(true))
        swofty::log("[cap] %s: vehicle %u routed to high black-flag mask bits 32..63 (logged once)", NAME, unsigned(id));
}

bool test_bf(uintptr_t mgr, uint8_t id)
{
    if (id == 0xff || id >= cap::VEHICLES)
        return false;
    if (id < STOCK_BITS)
        return ((*reinterpret_cast<const uint32_t *>(mgr + BF_OFF)) & (1u << id)) != 0;
    if (auto *e = entry_for(mgr, false))
        return (e->bf.load(std::memory_order_acquire) & (1u << (id - STOCK_BITS))) != 0;
    return false;
}

bool any_bf(uintptr_t mgr)
{
    if (*reinterpret_cast<const uint32_t *>(mgr + BF_OFF) != 0)
        return true;
    if (auto *e = entry_for(mgr, false))
        return e->bf.load(std::memory_order_acquire) != 0;
    return false;
}

void set_bf(uintptr_t mgr, uint8_t id)
{
    if (id == 0xff || id >= cap::VEHICLES)
        return;
    if (id < STOCK_BITS) {
        *reinterpret_cast<uint32_t *>(mgr + BF_OFF) |= (1u << id);
        return;
    }
    note_high(id);
    if (auto *e = entry_for(mgr, true))
        e->bf.fetch_or(1u << (id - STOCK_BITS), std::memory_order_acq_rel);
}

bool test_warn(uintptr_t mgr, uint8_t id)
{
    if (id == 0xff || id >= cap::VEHICLES)
        return false;
    if (id < STOCK_BITS)
        return ((*reinterpret_cast<const uint32_t *>(mgr + WARN_OFF)) & (1u << id)) != 0;
    if (auto *e = entry_for(mgr, false))
        return (e->warn.load(std::memory_order_acquire) & (1u << (id - STOCK_BITS))) != 0;
    return false;
}

void set_warn(uintptr_t mgr, uint8_t id)
{
    if (id == 0xff || id >= cap::VEHICLES)
        return;
    if (id < STOCK_BITS) {
        *reinterpret_cast<uint32_t *>(mgr + WARN_OFF) |= (1u << id);
        return;
    }
    note_high(id);
    if (auto *e = entry_for(mgr, true))
        e->warn.fetch_or(1u << (id - STOCK_BITS), std::memory_order_acq_rel);
}

void clear_warn(uintptr_t mgr, uint8_t id)
{
    if (id == 0xff || id >= cap::VEHICLES)
        return;
    if (id < STOCK_BITS) {
        *reinterpret_cast<uint32_t *>(mgr + WARN_OFF) &= ~(1u << id);
        return;
    }
    if (auto *e = entry_for(mgr, false))
        e->warn.fetch_and(~(1u << (id - STOCK_BITS)), std::memory_order_acq_rel);
}

void reset_high(uintptr_t mgr, const safetyhook::Xmm &xmm0)
{
    std::memcpy(reinterpret_cast<void *>(mgr + BF_OFF), &xmm0, 16);
    if (auto *e = entry_for(mgr, false)) {
        e->bf.store(0, std::memory_order_release);
        e->warn.store(0, std::memory_order_release);
    }
}

constexpr uintptr_t RESET1_TEST_RVA = 0x356976e;
constexpr uintptr_t RESET1_ZERO_RVA = 0x3569788;
constexpr uintptr_t RESET2_TEST_RVA = 0x356982e;
constexpr uintptr_t RESET2_ZERO_RVA = 0x3569848;
constexpr uintptr_t RESET3_TEST_RVA = 0x356b90e;
constexpr uintptr_t RESET3_ZERO_RVA = 0x356b928;
constexpr uintptr_t RESET4_TEST_RVA = 0x356cbfe;
constexpr uintptr_t RESET4_ZERO_RVA = 0x356cc18;
constexpr uintptr_t CLEAR_ANY_RVA = 0x356b6a3;
constexpr uintptr_t CLEAR_CAR_RVA = 0x356b770;
constexpr uintptr_t APPLY_BT_RVA = 0x356d200;
constexpr uintptr_t POINTS_WARN_CLR_RVA = 0x356da8b;
constexpr uintptr_t POINTS_BF_TEST_RVA = 0x356dadb;
constexpr uintptr_t POINTS_WARN_TST_RVA = 0x356dc43;
constexpr uintptr_t POINTS_WARN_SET_RVA = 0x356dc8d;
constexpr uintptr_t POINTS_LOOP_BT_RVA = 0x356dd86;
constexpr uintptr_t POINTS_ANY_RVA = 0x356ddb0;
constexpr uintptr_t SET1_TEST_RVA = 0x3575547;
constexpr uintptr_t SET1_OR_RVA = 0x357555b;
constexpr uintptr_t SET2_TEST_RVA = 0x3575d41;
constexpr uintptr_t SET2_OR_RVA = 0x3575e81;

constexpr uint8_t RESET_TEST_BYTES[] = {0x23, 0x86, 0x08, 0x1d, 0x00, 0x00, 0x74, 0xda};
constexpr uint8_t RESET_ZERO_BYTES[] = {0xc5, 0xf8, 0x11, 0x86, 0x08, 0x1d, 0x00, 0x00};
constexpr uint8_t CLEAR_ANY_BYTES[] = {0x83, 0xbe, 0x08, 0x1d, 0x00, 0x00, 0x00, 0x0f, 0x84, 0x29, 0x01, 0x00, 0x00};
constexpr uint8_t CLEAR_CAR_BYTES[] = {0x44, 0x23, 0x86, 0x08, 0x1d, 0x00, 0x00, 0x0f, 0x84, 0x53, 0xff, 0xff, 0xff};
constexpr uint8_t APPLY_BT_BYTES[] = {0x8b, 0x86, 0x08, 0x1d, 0x00, 0x00, 0x44, 0x0f,
                                      0xa3, 0xf0, 0x0f, 0x83, 0x5c, 0x03, 0x00, 0x00};
constexpr uint8_t POINTS_WARN_CLR_BYTES[] = {0x41, 0xf7, 0xd4, 0x44, 0x21, 0xa3, 0x0c, 0x1d, 0x00, 0x00};
constexpr uint8_t POINTS_BF_TEST_BYTES[] = {0x8b, 0x83, 0x08, 0x1d, 0x00, 0x00, 0x44, 0x21, 0xe0, 0x75, 0xba};
constexpr uint8_t POINTS_WARN_TST_BYTES[] = {0x44, 0x85, 0xa3, 0x0c, 0x1d, 0x00, 0x00, 0x0f, 0x85, 0x50, 0xfe, 0xff, 0xff};
constexpr uint8_t POINTS_WARN_SET_BYTES[] = {0x44, 0x09, 0xa3, 0x0c, 0x1d, 0x00, 0x00};
constexpr uint8_t POINTS_LOOP_BT_BYTES[] = {0x8b, 0x83, 0x08, 0x1d, 0x00, 0x00, 0x80, 0xfa, 0xff, 0x0f, 0x95,
                                            0xc1, 0x0f, 0xa3, 0xd0, 0x41, 0x0f, 0x92, 0xc0, 0x41, 0x20, 0xc8};
constexpr uint8_t POINTS_ANY_BYTES[] = {0x83, 0xbb, 0x08, 0x1d, 0x00, 0x00, 0x00, 0x74, 0x44};
constexpr uint8_t SET1_TEST_BYTES[] = {0x23, 0x87, 0x08, 0x1d, 0x00, 0x00, 0x0f, 0x85, 0xb5, 0x00, 0x00, 0x00};
constexpr uint8_t SET1_OR_BYTES[] = {0x0f, 0xb6, 0x0e, 0xb8, 0x01, 0x00, 0x00, 0x00};
constexpr uint8_t SET1_OR_TAIL_CHECK[] = {0x09, 0xaf, 0x08, 0x1d, 0x00, 0x00};
constexpr uint8_t SET2_TEST_BYTES[] = {0x23, 0x86, 0x08, 0x1d, 0x00, 0x00, 0x0f, 0x85, 0x2b, 0x03, 0x00, 0x00};
constexpr uint8_t SET2_OR_BYTES[] = {0x0f, 0xb6, 0x0f, 0xb8, 0x01, 0x00, 0x00, 0x00};
constexpr uint8_t SET2_OR_TAIL_CHECK[] = {0x09, 0x86, 0x08, 0x1d, 0x00, 0x00};

template <uintptr_t HitRva, uintptr_t MissRva> void on_reset_test(safetyhook::Context &c)
{
    c.rip = image_base() + (test_bf(c.rsi, static_cast<uint8_t>(c.rdx)) ? HitRva : MissRva);
}

template <uintptr_t NextRva> void on_reset_zero(safetyhook::Context &c)
{
    reset_high(c.rsi, c.xmm0);
    c.rip = image_base() + NextRva;
}

void on_clear_any(safetyhook::Context &c) { c.rip = image_base() + (any_bf(c.rsi) ? 0x356b6b0u : 0x356b7d9u); }

void on_clear_car(safetyhook::Context &c)
{
    c.rip = image_base() + (test_bf(c.rsi, static_cast<uint8_t>(c.rcx)) ? 0x356b77du : 0x356b6d0u);
}

void on_apply_bt(safetyhook::Context &c)
{
    c.rip = image_base() + (test_bf(c.rsi, static_cast<uint8_t>(c.r14)) ? 0x356d210u : 0x356d56cu);
}

void on_points_warn_clr(safetyhook::Context &c)
{
    clear_warn(c.rbx, static_cast<uint8_t>(c.rbp));
    c.rip = image_base() + POINTS_WARN_CLR_RVA + sizeof POINTS_WARN_CLR_BYTES;
}

void on_points_bf_test(safetyhook::Context &c)
{
    c.rip = image_base() + (test_bf(c.rbx, static_cast<uint8_t>(c.rbp)) ? 0x356daa0u : 0x356dae6u);
}

void on_points_warn_tst(safetyhook::Context &c)
{
    c.rip = image_base() + (test_warn(c.rbx, static_cast<uint8_t>(c.rbp)) ? 0x356daa0u : 0x356dc50u);
}

void on_points_warn_set(safetyhook::Context &c)
{
    set_warn(c.rbx, static_cast<uint8_t>(c.rbp));
    c.rip = image_base() + POINTS_WARN_SET_RVA + sizeof POINTS_WARN_SET_BYTES;
}

void on_points_loop_bt(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rdx);
    const uint64_t hit = (id != 0xff && test_bf(c.rbx, id)) ? 1ull : 0ull;
    c.rcx = (c.rcx & ~0xffull) | (id != 0xff ? 1ull : 0ull);
    c.r8 = (c.r8 & ~0xffull) | hit;
    c.rip = image_base() + POINTS_LOOP_BT_RVA + sizeof POINTS_LOOP_BT_BYTES;
}

void on_points_any(safetyhook::Context &c) { c.rip = image_base() + (any_bf(c.rbx) ? 0x356ddb9u : 0x356ddfdu); }

void on_set1_test(safetyhook::Context &c)
{
    c.rip = image_base() + (test_bf(c.rdi, static_cast<uint8_t>(c.rdx)) ? 0x3575608u : 0x3575553u);
}

void on_set1_or(safetyhook::Context &c)
{
    const uint8_t id = *reinterpret_cast<const uint8_t *>(c.rsi);
    set_warn(c.rdi, id);
    set_bf(c.rdi, id);
    c.rip = image_base() + 0x3575584u;
}

void on_set2_test(safetyhook::Context &c)
{
    c.rip = image_base() + (test_bf(c.rsi, static_cast<uint8_t>(c.rcx)) ? 0x3576078u : 0x3575d4du);
}

void on_set2_or(safetyhook::Context &c)
{
    const uint8_t id = *reinterpret_cast<const uint8_t *>(c.rdi);
    set_warn(c.rsi, id);
    set_bf(c.rsi, id);
    c.rip = image_base() + 0x3575eb2u;
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    const auto head = [](uintptr_t rva, std::span<const uint8_t> full, size_t stolen,
                         safetyhook::MidHookFn cb) -> exact_attach::ExactHook { return {{rva, full.first(stolen)}, cb}; };
    const auto tail = [](uintptr_t rva, std::span<const uint8_t> full, size_t stolen) -> exact_attach::ExactBytes {
        return {rva + stolen, full.subspan(stolen)};
    };
    const exact_attach::ExactBytes checks[] = {
        {0x357557eu, SET1_OR_TAIL_CHECK},
        {0x3575eacu, SET2_OR_TAIL_CHECK},
        tail(RESET1_TEST_RVA, RESET_TEST_BYTES, 6),
        tail(RESET2_TEST_RVA, RESET_TEST_BYTES, 6),
        tail(RESET3_TEST_RVA, RESET_TEST_BYTES, 6),
        tail(RESET4_TEST_RVA, RESET_TEST_BYTES, 6),
        tail(CLEAR_ANY_RVA, CLEAR_ANY_BYTES, 7),
        tail(CLEAR_CAR_RVA, CLEAR_CAR_BYTES, 7),
        tail(APPLY_BT_RVA, APPLY_BT_BYTES, 6),
        tail(POINTS_BF_TEST_RVA, POINTS_BF_TEST_BYTES, 6),
        tail(POINTS_WARN_TST_RVA, POINTS_WARN_TST_BYTES, 7),
        tail(POINTS_LOOP_BT_RVA, POINTS_LOOP_BT_BYTES, 6),
        tail(POINTS_ANY_RVA, POINTS_ANY_BYTES, 7),
        tail(SET1_TEST_RVA, SET1_TEST_BYTES, 6),
        tail(SET2_TEST_RVA, SET2_TEST_BYTES, 6),
    };
    const exact_attach::ExactHook hooks[] = {
        head(RESET1_TEST_RVA, RESET_TEST_BYTES, 6, on_reset_test<0x3569776u, 0x3569750u>),
        {{RESET1_ZERO_RVA, RESET_ZERO_BYTES}, on_reset_zero<RESET1_ZERO_RVA + sizeof RESET_ZERO_BYTES>},
        head(RESET2_TEST_RVA, RESET_TEST_BYTES, 6, on_reset_test<0x3569836u, 0x3569810u>),
        {{RESET2_ZERO_RVA, RESET_ZERO_BYTES}, on_reset_zero<RESET2_ZERO_RVA + sizeof RESET_ZERO_BYTES>},
        head(RESET3_TEST_RVA, RESET_TEST_BYTES, 6, on_reset_test<0x356b916u, 0x356b8f0u>),
        {{RESET3_ZERO_RVA, RESET_ZERO_BYTES}, on_reset_zero<RESET3_ZERO_RVA + sizeof RESET_ZERO_BYTES>},
        head(RESET4_TEST_RVA, RESET_TEST_BYTES, 6, on_reset_test<0x356cc06u, 0x356cbe0u>),
        {{RESET4_ZERO_RVA, RESET_ZERO_BYTES}, on_reset_zero<RESET4_ZERO_RVA + sizeof RESET_ZERO_BYTES>},
        head(CLEAR_ANY_RVA, CLEAR_ANY_BYTES, 7, on_clear_any),
        head(CLEAR_CAR_RVA, CLEAR_CAR_BYTES, 7, on_clear_car),
        head(APPLY_BT_RVA, APPLY_BT_BYTES, 6, on_apply_bt),
        {{POINTS_WARN_CLR_RVA, POINTS_WARN_CLR_BYTES}, on_points_warn_clr},
        head(POINTS_BF_TEST_RVA, POINTS_BF_TEST_BYTES, 6, on_points_bf_test),
        head(POINTS_WARN_TST_RVA, POINTS_WARN_TST_BYTES, 7, on_points_warn_tst),
        {{POINTS_WARN_SET_RVA, POINTS_WARN_SET_BYTES}, on_points_warn_set},
        head(POINTS_LOOP_BT_RVA, POINTS_LOOP_BT_BYTES, 6, on_points_loop_bt),
        head(POINTS_ANY_RVA, POINTS_ANY_BYTES, 7, on_points_any),
        head(SET1_TEST_RVA, SET1_TEST_BYTES, 6, on_set1_test),
        {{SET1_OR_RVA, SET1_OR_BYTES}, on_set1_or},
        head(SET2_TEST_RVA, SET2_TEST_BYTES, 6, on_set2_test),
        {{SET2_OR_RVA, SET2_OR_BYTES}, on_set2_or},
    };
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam RuleManager black-flag bitsets"))
        return;
    swofty::log("[cap] %s attached: Sess_RuleManager black-flag and warning masks cover %u vehicles", NAME, cap::VEHICLES);
}

} // namespace rule_black_flag_masks_attach
