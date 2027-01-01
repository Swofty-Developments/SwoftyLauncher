// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// VehicleHelperSystem's 31 property objects (managed by sys + 0x1d8) track per-vehicle active/previous state in 32-bit
// masks at [prop + 0x14] (current), [prop + 0x18] (previous), and for WrongWay/DistanceTravelled [prop + 0x48/+0x4c]
// (extra). Their updates shift a 32-bit register by `cl = vehicle_id` (`cl & 31`), so vehicle `n` (0..31) and vehicle
// `n + 32` (32..63) alias the same bit. In particular, when vehicle 0 is stationary on the grid, NoProgression sets bit 0,
// which Blocking's cross-property reads (0x142f56acb, 0x142f56d21) attribute to vehicle 32 (`32 & 31 == 0`) while vehicle
// 32 is racing in traffic, falsely disqualifying vehicle 32 for illegal blocking after ~9 seconds.
//
// Phase A routes IDs 32..63 into a side table keyed by property pointer ({prop, current, previous, extra}), rotates the
// side table alongside [prop + 0x14 -> +0x18], clears the table when the property manager destructs (0x142f28c90), and
// updates the three cross-property mask readers (Blocking x2 and DriHelp) plus the WrongWay/DistanceTravelled message
// setters to consult the side table for IDs 32..63.
//
// SWOFTY_CAP_HELPER_PROPERTY_MASKS=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace helper_property_masks_attach {

constexpr const char *NAME = "helper property masks";
constexpr const char *ENV = "SWOFTY_CAP_HELPER_PROPERTY_MASKS";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_HELPER_PROPERTY_MASKS"));

constexpr uint8_t STOCK_BITS = 32;

struct PropEntry {
    std::atomic<uintptr_t> prop{0};
    std::atomic<uint32_t> current{0};
    std::atomic<uint32_t> previous{0};
    std::atomic<uint32_t> extra{0};
};

std::array<PropEntry, 128> prop_table{};
std::atomic<bool> said_high{};

PropEntry *entry_for(uintptr_t prop, bool create)
{
    if (!prop)
        return nullptr;
    for (auto &e : prop_table)
        if (e.prop.load(std::memory_order_acquire) == prop)
            return &e;
    if (!create)
        return nullptr;
    for (auto &e : prop_table) {
        uintptr_t expected = 0;
        if (e.prop.compare_exchange_strong(expected, prop, std::memory_order_acq_rel)) {
            e.current.store(0, std::memory_order_relaxed);
            e.previous.store(0, std::memory_order_relaxed);
            e.extra.store(0, std::memory_order_relaxed);
            return &e;
        }
        if (expected == prop)
            return &e;
    }
    return nullptr;
}

void note_high(uint8_t id)
{
    if (!said_high.exchange(true))
        swofty::log("[cap] %s: vehicle %u routed to high property mask bits 32..63 (logged once)", NAME, unsigned(id));
}

void rotate_high(uintptr_t prop)
{
    if (auto *e = entry_for(prop, false)) {
        const uint32_t cur = e->current.exchange(0, std::memory_order_acq_rel);
        e->previous.store(cur, std::memory_order_release);
    }
}

void set_high_cur(uintptr_t prop, uint8_t id)
{
    if (id >= STOCK_BITS && id < cap::VEHICLES) {
        note_high(id);
        if (auto *e = entry_for(prop, true))
            e->current.fetch_or(1u << (id - STOCK_BITS), std::memory_order_acq_rel);
    }
}

void set_cur_both(uintptr_t prop, uint8_t id)
{
    if (id == 0xff || id >= cap::VEHICLES)
        return;
    if (id < STOCK_BITS)
        *reinterpret_cast<uint32_t *>(prop + 0x14u) |= (1u << id);
    else
        set_high_cur(prop, id);
}

bool test_cur_both(uintptr_t prop, uint8_t id)
{
    if (!prop || id == 0xff || id >= cap::VEHICLES)
        return false;
    if (id < STOCK_BITS)
        return ((*reinterpret_cast<const uint32_t *>(prop + 0x14u)) & (1u << id)) != 0;
    if (auto *e = entry_for(prop, false))
        return (e->current.load(std::memory_order_acquire) & (1u << (id - STOCK_BITS))) != 0;
    return false;
}

bool test_prev_both(uintptr_t prop, uint8_t id)
{
    if (!prop || id == 0xff || id >= cap::VEHICLES)
        return false;
    if (id < STOCK_BITS)
        return ((*reinterpret_cast<const uint32_t *>(prop + 0x18u)) & (1u << id)) != 0;
    if (auto *e = entry_for(prop, false))
        return (e->previous.load(std::memory_order_acquire) & (1u << (id - STOCK_BITS))) != 0;
    return false;
}

bool test_extra_both(uintptr_t prop, uintptr_t low_off, uint8_t id)
{
    if (!prop || id == 0xff || id >= cap::VEHICLES)
        return false;
    if (id < STOCK_BITS)
        return ((*reinterpret_cast<const uint32_t *>(prop + low_off)) & (1u << id)) != 0;
    if (auto *e = entry_for(prop, false))
        return (e->extra.load(std::memory_order_acquire) & (1u << (id - STOCK_BITS))) != 0;
    return false;
}

void set_extra_both(uintptr_t prop, uintptr_t low_off, uint8_t id)
{
    if (!prop || id == 0xff || id >= cap::VEHICLES)
        return;
    if (id < STOCK_BITS) {
        *reinterpret_cast<uint32_t *>(prop + low_off) |= (1u << id);
        return;
    }
    note_high(id);
    if (auto *e = entry_for(prop, true))
        e->extra.fetch_or(1u << (id - STOCK_BITS), std::memory_order_acq_rel);
}

void clear_extra_both(uintptr_t prop, uintptr_t low_off, uint8_t id)
{
    if (!prop || id == 0xff || id >= cap::VEHICLES)
        return;
    if (id < STOCK_BITS) {
        *reinterpret_cast<uint32_t *>(prop + low_off) &= ~(1u << id);
        return;
    }
    if (auto *e = entry_for(prop, false))
        e->extra.fetch_and(~(1u << (id - STOCK_BITS)), std::memory_order_acq_rel);
}

constexpr uint8_t ROT_A_BYTES[] = {0x8b, 0x41, 0x14, 0x89, 0x41, 0x18, 0xc7, 0x41, 0x14, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t ROT_B_BYTES[] = {0x8b, 0x49, 0x14, 0x89, 0x48, 0x18, 0xc7, 0x40, 0x14, 0x00, 0x00, 0x00, 0x00};
constexpr uint8_t DTOR_BYTES[] = {0x41, 0x56, 0x56, 0x57, 0x53};

template <uintptr_t Rva> void on_rot_a(safetyhook::Context &c)
{
    const uint32_t cur = *reinterpret_cast<const uint32_t *>(c.rcx + 0x14u);
    c.rax = cur;
    *reinterpret_cast<uint32_t *>(c.rcx + 0x18u) = cur;
    *reinterpret_cast<uint32_t *>(c.rcx + 0x14u) = 0;
    rotate_high(c.rcx);
    c.rip = image_base() + Rva + sizeof ROT_A_BYTES;
}

template <uintptr_t Rva> void on_rot_b(safetyhook::Context &c)
{
    const uint32_t cur = *reinterpret_cast<const uint32_t *>(c.rcx + 0x14u);
    c.rcx = cur;
    *reinterpret_cast<uint32_t *>(c.rax + 0x18u) = cur;
    *reinterpret_cast<uint32_t *>(c.rax + 0x14u) = 0;
    rotate_high(c.rax);
    c.rip = image_base() + Rva + sizeof ROT_B_BYTES;
}

void on_mgr_dtor(safetyhook::Context &)
{
    for (auto &e : prop_table) {
        e.current.store(0, std::memory_order_relaxed);
        e.previous.store(0, std::memory_order_relaxed);
        e.extra.store(0, std::memory_order_relaxed);
        e.prop.store(0, std::memory_order_release);
    }
}

constexpr uint8_t BFC_SET[] = {0xb8, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe0, 0x80, 0xf9, 0xff, 0x0f, 0x44, 0xc5, 0x09, 0x46, 0x14};
void on_bfc_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    c.rax = id < STOCK_BITS ? (1ull << id) : 0ull;
    set_cur_both(c.rsi, id);
    c.rip = image_base() + 0x2f561f5u + sizeof BFC_SET;
}

constexpr uint8_t IN_TRACK_SPACE_SET[] = {0xbb, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe3, 0x48, 0x81, 0xf9, 0xff, 0x00,
                                          0x00, 0x00, 0x41, 0x0f, 0x44, 0xdb, 0x09, 0xdf, 0x89, 0x78, 0x14};
void on_in_track_space_set(safetyhook::Context &c)
{
    if (c.rcx < STOCK_BITS) {
        const uint32_t bit = 1u << static_cast<uint32_t>(c.rcx);
        c.rbx = bit;
        c.rdi = static_cast<uint32_t>(c.rdi) | bit;
    } else {
        c.rbx = 0;
        if (c.rcx < cap::VEHICLES)
            set_high_cur(c.rax, static_cast<uint8_t>(c.rcx));
    }
    *reinterpret_cast<uint32_t *>(c.rax + 0x14u) = static_cast<uint32_t>(c.rdi);
    c.rip = image_base() + 0x2f60e6cu + sizeof IN_TRACK_SPACE_SET;
}

constexpr uint8_t TRACK_SPACE_TRACKER_SET[] = {0xb8, 0x01, 0x00, 0x00, 0x00, 0x89, 0xd9, 0xd3, 0xe0, 0x80,
                                               0xfb, 0xff, 0x41, 0x0f, 0x44, 0xc7, 0x09, 0x46, 0x14};
void on_track_space_tracker_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rbx);
    c.rcx = static_cast<uint32_t>(c.rbx);
    c.rax = id < STOCK_BITS ? (1ull << id) : 0ull;
    set_cur_both(c.rsi, id);
    c.rip = image_base() + 0x2f60bd9u + sizeof TRACK_SPACE_TRACKER_SET;
}

constexpr uint8_t LAP_PROGRESS_SET[] = {0xd3, 0xe2, 0x80, 0xfb, 0xff, 0x41, 0x0f, 0x44, 0xd3, 0x09, 0x56, 0x14};
void on_lap_progress_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rbx);
    c.rdx = id < STOCK_BITS ? (1ull << id) : 0ull;
    set_cur_both(c.rsi, id);
    c.rip = image_base() + 0x2f6125fu + sizeof LAP_PROGRESS_SET;
}

constexpr uint8_t TIME_BELOW_SET[] = {0xb8, 0x01, 0x00, 0x00, 0x00, 0x89, 0xd9, 0xd3, 0xe0, 0x09, 0x46, 0x14};
void on_time_below_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rbx);
    c.rcx = static_cast<uint32_t>(c.rbx);
    c.rax = id < STOCK_BITS ? (1ull << id) : 0ull;
    set_cur_both(c.rsi, id);
    c.rip = image_base() + 0x2f623a1u + sizeof TIME_BELOW_SET;
}

constexpr uint8_t SHL_R11_9[] = {0x41, 0xbb, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe3};
template <uintptr_t Rva> void on_shl_r11_rax(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    if (id < STOCK_BITS) {
        c.r11 = 1ull << id;
    } else {
        c.r11 = 0;
        if (id != 0xff && id < cap::VEHICLES)
            set_high_cur(c.rax, id);
    }
    c.rip = image_base() + Rva + sizeof SHL_R11_9;
}

constexpr uint8_t BLOCKING_SET[] = {0xba, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe2, 0x80,
                                    0xf9, 0xff, 0x0f, 0x44, 0xd0, 0x09, 0x56, 0x14};
void on_blocking_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    c.rdx = id < STOCK_BITS ? (1ull << id) : 0ull;
    set_cur_both(c.rsi, id);
    c.rip = image_base() + 0x2f56f00u + sizeof BLOCKING_SET;
}

constexpr uint8_t NO_PROGRESSION_SET[] = {0x41, 0xbb, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe3, 0x80, 0xf9, 0xff,
                                          0x45, 0x0f, 0x44, 0xd9, 0x45, 0x09, 0xda, 0x44, 0x89, 0x50, 0x14};
void on_no_progression_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    if (id < STOCK_BITS) {
        const uint32_t bit = 1u << id;
        c.r11 = bit;
        c.r10 = static_cast<uint32_t>(c.r10) | bit;
    } else {
        c.r11 = 0;
        if (id != 0xff && id < cap::VEHICLES)
            set_high_cur(c.rax, id);
    }
    *reinterpret_cast<uint32_t *>(c.rax + 0x14u) = static_cast<uint32_t>(c.r10);
    c.rip = image_base() + 0x2f61474u + sizeof NO_PROGRESSION_SET;
}

constexpr uint8_t DRIHELP_SET[] = {0x41, 0xb9, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe1, 0x80,
                                   0xf9, 0xff, 0x45, 0x0f, 0x44, 0xc8, 0x44, 0x09, 0x4e, 0x14};
void on_drihelp_set(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    c.r9 = id < STOCK_BITS ? (1ull << id) : 0ull;
    set_cur_both(c.rsi, id);
    c.rip = image_base() + 0x2f5b535u + sizeof DRIHELP_SET;
}

constexpr uint8_t CONTACT_TIMER_PREV[] = {0x41, 0xb9, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe1, 0x80, 0xf9, 0xff,
                                          0x45, 0x89, 0xca, 0x45, 0x0f, 0x44, 0xd0, 0x44, 0x09, 0x56, 0x14, 0x80,
                                          0xf9, 0xff, 0x74, 0x17, 0x44, 0x23, 0x4e, 0x18, 0x74, 0x11};
void on_contact_timer_prev(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    set_cur_both(c.rsi, id);
    const bool was_prev = test_prev_both(c.rsi, id);
    c.r9 = 0;
    c.r10 = 0;
    c.rip = image_base() + (was_prev ? 0x2f5827eu : 0x2f5828fu);
}

constexpr uint8_t SLIDING2_PREV[] = {0x41, 0xba, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe2, 0x80, 0xf9, 0xff, 0x45, 0x89,
                                     0xd3, 0x44, 0x0f, 0x44, 0xda, 0x44, 0x09, 0x58, 0x14, 0x80, 0xf9, 0xff, 0x0f, 0x84,
                                     0x73, 0xfe, 0xff, 0xff, 0x44, 0x23, 0x50, 0x18, 0x0f, 0x84, 0x69, 0xfe, 0xff, 0xff};
void on_sliding2_prev(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    set_cur_both(c.rax, id);
    const bool was_prev = test_prev_both(c.rax, id);
    c.r10 = 0;
    c.r11 = 0;
    c.rip = image_base() + (was_prev ? 0x2f6199eu : 0x2f61807u);
}

constexpr uint8_t SPINNING2_PREV[] = {0x41, 0xba, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe2, 0x80, 0xf9, 0xff, 0x45, 0x89,
                                      0xd3, 0x44, 0x0f, 0x44, 0xda, 0x44, 0x09, 0x58, 0x14, 0x80, 0xf9, 0xff, 0x0f, 0x84,
                                      0x31, 0xff, 0xff, 0xff, 0x44, 0x23, 0x50, 0x18, 0x0f, 0x84, 0x27, 0xff, 0xff, 0xff};
void on_spinning2_prev(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    set_cur_both(c.rax, id);
    const bool was_prev = test_prev_both(c.rax, id);
    c.r10 = 0;
    c.r11 = 0;
    c.rip = image_base() + (was_prev ? 0x2f61e60u : 0x2f61d87u);
}

constexpr uint8_t CAR_TO_SCENERY_PREV[] = {0x41, 0xba, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe2, 0x80, 0xf9, 0xff,
                                           0x45, 0x89, 0xd3, 0x44, 0x0f, 0x44, 0xda, 0x44, 0x09, 0x58, 0x14, 0x80,
                                           0xf9, 0xff, 0x74, 0xa9, 0x44, 0x23, 0x50, 0x18, 0x74, 0xa3};
void on_car_to_scenery_prev(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    set_cur_both(c.rax, id);
    const bool was_prev = test_prev_both(c.rax, id);
    c.r10 = 0;
    c.r11 = 0;
    c.rip = image_base() + (was_prev ? 0x2f58d12u : 0x2f58cb5u);
}

constexpr uint8_t IN_PIT_EXIT_OR[] = {0x40, 0x84, 0xff, 0x45, 0x0f, 0x45, 0xda, 0x44, 0x09, 0x58, 0x14};
void on_in_pit_exit_or(safetyhook::Context &c)
{
    if (static_cast<uint8_t>(c.rdi) == 0)
        set_cur_both(c.rax, static_cast<uint8_t>(c.rcx));
    c.r11 = 0;
    c.rip = image_base() + 0x2f5fdd4u + sizeof IN_PIT_EXIT_OR;
}

constexpr uint8_t IN_PIT_EXIT_PREV[] = {0x41, 0xbb, 0x01, 0x00, 0x00, 0x00, 0x41, 0xd3, 0xe3, 0x80, 0xf9, 0xff, 0x74,
                                        0x08, 0x8b, 0x70, 0x18, 0x44, 0x21, 0xde, 0x75, 0x2b, 0x80, 0xf9, 0xff, 0x74,
                                        0x0c, 0x48, 0x8b, 0x70, 0x40, 0x8b, 0x76, 0x18, 0x44, 0x21, 0xde, 0x75, 0x1a};
void on_in_pit_exit_prev(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    const uintptr_t other = *reinterpret_cast<const uintptr_t *>(c.rax + 0x40u);
    const bool hit = test_prev_both(c.rax, id) || (other && test_prev_both(other, id));
    c.r11 = 0;
    c.rip = image_base() + (hit ? 0x2f5fe50u : 0x2f5fe36u);
}

constexpr uint8_t WRONG_WAY_CLR[] = {0x41, 0xf7, 0xd5, 0x44, 0x0f, 0x44, 0xed, 0x49, 0xc7, 0x46,
                                     0x0c, 0x00, 0x00, 0x00, 0x00, 0x44, 0x21, 0x6f, 0x48};
void on_wrong_way_clr(safetyhook::Context &c)
{
    *reinterpret_cast<uint64_t *>(c.r14 + 0xcu) = 0;
    clear_extra_both(c.rdi, 0x48u, static_cast<uint8_t>(c.rbx));
    c.r13 = 0;
    c.rip = image_base() + 0x2f5c59du + sizeof WRONG_WAY_CLR;
}

constexpr uint8_t WRONG_WAY_TEST[] = {0x41, 0xbd, 0x01, 0x00, 0x00, 0x00, 0x89, 0xd9, 0x41, 0xd3, 0xe5, 0x80, 0xfb, 0xff,
                                      0x74, 0x0c, 0x8b, 0x4f, 0x48, 0x44, 0x21, 0xe9, 0x0f, 0x85, 0x53, 0xff, 0xff, 0xff};
void on_wrong_way_test(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rbx);
    c.rcx = static_cast<uint32_t>(c.rbx);
    c.r13 = id < STOCK_BITS ? (1ull << id) : 0ull;
    const bool hit = test_extra_both(c.rdi, 0x48u, id);
    c.rip = image_base() + (hit ? 0x2f5c58bu : 0x2f5c638u);
}

constexpr uint8_t WRONG_WAY_OR[] = {0x80, 0xfb, 0xff, 0x45, 0x0f, 0x44, 0xec, 0x44, 0x09, 0x6f, 0x14};
void on_wrong_way_or(safetyhook::Context &c)
{
    set_cur_both(c.rdi, static_cast<uint8_t>(c.rbx));
    c.r13 = 0;
    c.rip = image_base() + 0x2f5c6dcu + sizeof WRONG_WAY_OR;
}

constexpr uint8_t DIST_CLR[] = {0xf7, 0xd7, 0x41, 0x0f, 0x44, 0xfa, 0xc7, 0x42, 0x08, 0x00, 0x00, 0x00, 0x00, 0x21, 0x78, 0x4c};
void on_dist_clr(safetyhook::Context &c)
{
    *reinterpret_cast<uint32_t *>(c.rdx + 8u) = 0;
    clear_extra_both(c.rax, 0x4cu, static_cast<uint8_t>(c.rcx));
    c.rdi = 0;
    c.rip = image_base() + 0x2f5a7d4u + sizeof DIST_CLR;
}

constexpr uint8_t DIST_SHL[] = {0xbf, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe7, 0x44, 0x8b, 0x70,
                                0x4c, 0x41, 0x0f, 0xa3, 0xf6, 0x40, 0x0f, 0x93, 0xc6};
void on_dist_shl(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    const bool has = test_extra_both(c.rax, 0x4cu, id);
    c.rdi = id < STOCK_BITS ? (1ull << id) : 0ull;
    c.r14 = *reinterpret_cast<const uint32_t *>(c.rax + 0x4cu);
    c.rsi = (c.rsi & ~0xffull) | (has ? 0ull : 1ull);
    c.rip = image_base() + 0x2f5a858u + sizeof DIST_SHL;
}

constexpr uint8_t DIST_OR[] = {0x80, 0xf9, 0xff, 0x41, 0x89, 0xfb, 0x45, 0x0f, 0x44, 0xd9, 0x44, 0x09, 0x58, 0x14, 0x80, 0xf9,
                               0xff, 0x0f, 0x84, 0xbc, 0xfe, 0xff, 0xff, 0x23, 0x78, 0x18, 0x0f, 0x84, 0xb3, 0xfe, 0xff, 0xff};
void on_dist_or(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    set_cur_both(c.rax, id);
    const bool was_prev = test_prev_both(c.rax, id);
    c.r11 = 0;
    c.rdi = 0;
    c.rip = image_base() + (was_prev ? 0x2f5a931u : 0x2f5a7e4u);
}

constexpr uint8_t BLOCKING_READ1[] = {0xba, 0x01, 0x00, 0x00, 0x00, 0x44, 0x89, 0xf1, 0xd3, 0xe2, 0x41, 0x80,
                                      0xfe, 0xff, 0x74, 0x0d, 0x48, 0x8b, 0x46, 0x68, 0x8b, 0x48, 0x14, 0xb0,
                                      0x01, 0x21, 0xd1, 0x75, 0x13, 0x41, 0x80, 0xfe, 0xff, 0x0f, 0x95, 0xc1,
                                      0x48, 0x8b, 0x46, 0x70, 0x85, 0x50, 0x14, 0x0f, 0x95, 0xc0, 0x20, 0xc8};
void on_blocking_read1(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.r14);
    const uintptr_t p68 = *reinterpret_cast<const uintptr_t *>(c.rsi + 0x68u);
    const uintptr_t p70 = *reinterpret_cast<const uintptr_t *>(c.rsi + 0x70u);
    const bool hit = (p68 && test_cur_both(p68, id)) || (p70 && test_cur_both(p70, id));
    c.rax = (c.rax & ~0xffull) | (hit ? 1ull : 0ull);
    c.rip = image_base() + 0x2f56af3u;
}

constexpr uint8_t BLOCKING_READ2[] = {0xba, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe2, 0x80, 0xf9, 0xff, 0x74, 0x10, 0x4c,
                                      0x8b, 0x4e, 0x68, 0x45, 0x8b, 0x51, 0x14, 0x41, 0xb1, 0x01, 0x41, 0x21, 0xd2,
                                      0x75, 0x16, 0x80, 0xf9, 0xff, 0x41, 0x0f, 0x95, 0xc2, 0x4c, 0x8b, 0x4e, 0x70,
                                      0x41, 0x85, 0x51, 0x14, 0x41, 0x0f, 0x95, 0xc1, 0x45, 0x20, 0xd1};
void on_blocking_read2(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    const uintptr_t p68 = *reinterpret_cast<const uintptr_t *>(c.rsi + 0x68u);
    const uintptr_t p70 = *reinterpret_cast<const uintptr_t *>(c.rsi + 0x70u);
    const bool hit = (p68 && test_cur_both(p68, id)) || (p70 && test_cur_both(p70, id));
    c.r9 = (c.r9 & ~0xffull) | (hit ? 1ull : 0ull);
    c.r10 = 1;
    c.rip = image_base() + 0x2f56d4eu;
}

constexpr uint8_t DRIHELP_READ[] = {0xbb, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe3, 0x80, 0xf9, 0xff, 0x74, 0x0f, 0x4c, 0x8b,
                                    0xb6, 0x08, 0x01, 0x00, 0x00, 0xb1, 0x05, 0x41, 0x23, 0x5e, 0x14, 0x75, 0x7d};
void on_drihelp_read(safetyhook::Context &c)
{
    const uint8_t id = static_cast<uint8_t>(c.rcx);
    const uintptr_t p108 = *reinterpret_cast<const uintptr_t *>(c.rsi + 0x108u);
    c.r14 = p108;
    const bool hit = p108 && test_cur_both(p108, id);
    c.rcx = 5;
    c.rbx = hit ? 1ull : 0ull;
    c.rip = image_base() + (hit ? 0x2f5b57cu : 0x2f5b4ffu);
}

constexpr uintptr_t WRONG_WAY_THUNK_RVA = 0x2f5c430;
constexpr uintptr_t DIST_THUNK_RVA = 0x2f5a750;
constexpr uint8_t WRONG_WAY_THUNK[] = {0xe9, 0x2b, 0x3c, 0x5c, 0x0c};
constexpr uint8_t DIST_THUNK[] = {0xe9, 0xab, 0x92, 0x5b, 0x0c};
constexpr uint8_t WRONG_WAY_SETTER_BODY[] = {0x48, 0x89, 0xc8, 0x0f, 0xb6, 0x4a, 0x10};
constexpr uint8_t DIST_SETTER_BODY[] = {0x48, 0x89, 0xc8, 0x0f, 0xb6, 0x4a, 0x10};

safetyhook::InlineHook *wrong_way_setter_hook = nullptr;
safetyhook::InlineHook *dist_setter_hook = nullptr;

uint64_t on_wrong_way_setter(uintptr_t prop, uintptr_t msg)
{
    uint8_t id = 0xff;
    if (swofty::mem::read(msg + 0x10u, id) && id >= STOCK_BITS) {
        set_extra_both(prop, 0x48u, id);
        return 0;
    }
    return wrong_way_setter_hook->call<uint64_t>(prop, msg);
}

uint64_t on_dist_setter(uintptr_t prop, uintptr_t msg)
{
    uint8_t id = 0xff;
    if (swofty::mem::read(msg + 0x10u, id) && id >= STOCK_BITS) {
        set_extra_both(prop, 0x4cu, id);
        return 0;
    }
    return dist_setter_hook->call<uint64_t>(prop, msg);
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    struct Spec {
        uintptr_t rva;
        std::span<const uint8_t> full;
        size_t stolen;
        safetyhook::MidHookFn cb;
    };
    const Spec specs[] = {
        {0x2f28c90u, DTOR_BYTES, 5, on_mgr_dtor},
        {0x2f55380u, ROT_A_BYTES, 6, on_rot_a<0x2f55380u>},
        {0x2f555b6u, ROT_A_BYTES, 6, on_rot_a<0x2f555b6u>},
        {0x2f559c8u, ROT_A_BYTES, 6, on_rot_a<0x2f559c8u>},
        {0x2f561b0u, ROT_A_BYTES, 6, on_rot_a<0x2f561b0u>},
        {0x2f569b4u, ROT_A_BYTES, 6, on_rot_a<0x2f569b4u>},
        {0x2f5737du, ROT_A_BYTES, 6, on_rot_a<0x2f5737du>},
        {0x2f580b0u, ROT_A_BYTES, 6, on_rot_a<0x2f580b0u>},
        {0x2f593e3u, ROT_A_BYTES, 6, on_rot_a<0x2f593e3u>},
        {0x2f5a086u, ROT_A_BYTES, 6, on_rot_a<0x2f5a086u>},
        {0x2f5aee0u, ROT_A_BYTES, 6, on_rot_a<0x2f5aee0u>},
        {0x2f5c520u, ROT_A_BYTES, 6, on_rot_a<0x2f5c520u>},
        {0x2f5e938u, ROT_A_BYTES, 6, on_rot_a<0x2f5e938u>},
        {0x2f5ede5u, ROT_A_BYTES, 6, on_rot_a<0x2f5ede5u>},
        {0x2f5f6b6u, ROT_A_BYTES, 6, on_rot_a<0x2f5f6b6u>},
        {0x2f60af3u, ROT_A_BYTES, 6, on_rot_a<0x2f60af3u>},
        {0x2f61193u, ROT_A_BYTES, 6, on_rot_a<0x2f61193u>},
        {0x2f6234du, ROT_A_BYTES, 6, on_rot_a<0x2f6234du>},
        {0x2f58c73u, ROT_B_BYTES, 6, on_rot_b<0x2f58c73u>},
        {0x2f5a77bu, ROT_B_BYTES, 6, on_rot_b<0x2f5a77bu>},
        {0x2f5fd9du, ROT_B_BYTES, 6, on_rot_b<0x2f5fd9du>},
        {0x2f60e18u, ROT_B_BYTES, 6, on_rot_b<0x2f60e18u>},
        {0x2f61433u, ROT_B_BYTES, 6, on_rot_b<0x2f61433u>},
        {0x2f61745u, ROT_B_BYTES, 6, on_rot_b<0x2f61745u>},
        {0x2f61d39u, ROT_B_BYTES, 6, on_rot_b<0x2f61d39u>},
        {0x2f6270bu, ROT_B_BYTES, 6, on_rot_b<0x2f6270bu>},
        {0x2f561f5u, BFC_SET, 5, on_bfc_set},
        {0x2f60e6cu, IN_TRACK_SPACE_SET, 5, on_in_track_space_set},
        {0x2f60bd9u, TRACK_SPACE_TRACKER_SET, 5, on_track_space_tracker_set},
        {0x2f6125fu, LAP_PROGRESS_SET, 5, on_lap_progress_set},
        {0x2f623a1u, TIME_BELOW_SET, 5, on_time_below_set},
        {0x2f62730u, SHL_R11_9, 6, on_shl_r11_rax<0x2f62730u>},
        {0x2f61871u, SHL_R11_9, 6, on_shl_r11_rax<0x2f61871u>},
        {0x2f61df1u, SHL_R11_9, 6, on_shl_r11_rax<0x2f61df1u>},
        {0x2f56f00u, BLOCKING_SET, 5, on_blocking_set},
        {0x2f61474u, NO_PROGRESSION_SET, 6, on_no_progression_set},
        {0x2f5b535u, DRIHELP_SET, 6, on_drihelp_set},
        {0x2f5825cu, CONTACT_TIMER_PREV, 6, on_contact_timer_prev},
        {0x2f61974u, SLIDING2_PREV, 6, on_sliding2_prev},
        {0x2f61e36u, SPINNING2_PREV, 6, on_spinning2_prev},
        {0x2f58cf0u, CAR_TO_SCENERY_PREV, 6, on_car_to_scenery_prev},
        {0x2f5fdd4u, IN_PIT_EXIT_OR, 7, on_in_pit_exit_or},
        {0x2f5fe0fu, IN_PIT_EXIT_PREV, 6, on_in_pit_exit_prev},
        {0x2f5c59du, WRONG_WAY_CLR, 7, on_wrong_way_clr},
        {0x2f5c61cu, WRONG_WAY_TEST, 6, on_wrong_way_test},
        {0x2f5c6dcu, WRONG_WAY_OR, 7, on_wrong_way_or},
        {0x2f5a7d4u, DIST_CLR, 6, on_dist_clr},
        {0x2f5a858u, DIST_SHL, 5, on_dist_shl},
        {0x2f5a911u, DIST_OR, 6, on_dist_or},
        {0x2f56ac3u, BLOCKING_READ1, 5, on_blocking_read1},
        {0x2f56d1cu, BLOCKING_READ2, 5, on_blocking_read2},
        {0x2f5b4e4u, DRIHELP_READ, 5, on_drihelp_read},
    };
    std::vector<exact_attach::ExactBytes> checks = {
        {WRONG_WAY_THUNK_RVA, WRONG_WAY_THUNK},
        {0xf520060u, WRONG_WAY_SETTER_BODY},
        {DIST_THUNK_RVA, DIST_THUNK},
        {0xf513a00u, DIST_SETTER_BODY},
    };
    std::vector<exact_attach::ExactHook> hooks;
    hooks.reserve(std::size(specs));
    for (const Spec &s : specs) {
        hooks.push_back({{s.rva, s.full.first(s.stolen)}, s.cb});
        if (s.full.size() > s.stolen)
            checks.push_back({s.rva + s.stolen, s.full.subspan(s.stolen)});
    }
    const cap::hooked::Extent ww_ext{image_base() + WRONG_WAY_THUNK_RVA, sizeof WRONG_WAY_THUNK, 0};
    const cap::hooked::Extent dt_ext{image_base() + DIST_THUNK_RVA, sizeof DIST_THUNK, 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&ww_ext, 1), claims().extents, a, b) ||
        cap::hooked::overlap(std::span(&dt_ext, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: setter thunk already claimed", NAME);
        return;
    }
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam VehicleHelper property masks"))
        return;
    auto h_ww =
        safetyhook::InlineHook::create(reinterpret_cast<void *>(ww_ext.at), reinterpret_cast<void *>(&on_wrong_way_setter));
    auto h_dt = safetyhook::InlineHook::create(reinterpret_cast<void *>(dt_ext.at), reinterpret_cast<void *>(&on_dist_setter));
    if (!h_ww || !h_dt) {
        swofty::log("[cap] %s refused: setter thunk detour failed", NAME);
        return;
    }
    wrong_way_setter_hook = new safetyhook::InlineHook(std::move(*h_ww));
    dist_setter_hook = new safetyhook::InlineHook(std::move(*h_dt));
    claims().add(NAME, "exact Steam WrongWay extra-mask setter thunk", ww_ext);
    claims().add(NAME, "exact Steam DistanceTravelled extra-mask setter thunk", dt_ext);
    swofty::log("[cap] %s attached: VehicleHelperSystem 32-bit property masks extended to %u vehicles", NAME, cap::VEHICLES);
}

} // namespace helper_property_masks_attach
