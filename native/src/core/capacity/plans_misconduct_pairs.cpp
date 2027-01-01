#include "core/capacity/wide_plan.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/capacity/plans_misconduct_pairs.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"
#include "core/runtime/loader/hook_install.hpp"

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <safetyhook.hpp>

#include <windows.h>

#include <atomic>
#include <cstring>
#include <iterator>

// The ignoring-blue-flag misconduct check (Steam vtable 0x14584f200, the "IgnoringBlueFlag" and "Has Unlapped" rules):
// Sess_MisconductManager_Ctor allocates it at 0xc00 bytes, align 0x10 (site_Sess_BlueFlagCheck_AllocSize), and builds it
// inline. It keeps a 27 x 27 float matrix of car pairs at +0x94 (row stride 27 floats), then its batch size (+0xbf8, the
// constructor and vtable slot 1 store 1) and batch start (+0xbfc) as its last bytes. Sess_Misconduct_UpdateTick
// (0x1435b5ae0) fills the rows of a batch, row r column c at [r * 27 + c] for every column below the car count, and
// reads [id_a * 27 + id_b] for a car pair. It bounds the batch's rows with `mov esi, 0x1a; sub esi, start` once
// start + size reaches 27, and the start runs up to the car count, so from 28 vehicles the row count underflows at a
// start of 27 and the row loop runs on over rows past the matrix, through the batch fields and past the owner (drive's
// run 20261212-202210-f1, a null vehicle at +0x242).
//
// The plan grows the owner in place: the matrix keeps +0x94 and becomes 64 x 64 (to +0x4094), and the 8 batch bytes move
// past it. The row bounds become 0x3f and 0x40, so with at most 64 vehicles the start stays below 64 and the row count
// never underflows; the two `lea` pairs that multiply by 27 (the row in the fill, id_a in the read) become mid hooks
// that multiply by 64 and step past the pair. Every other instruction that addresses the batch fields is a row: the
// constructor's store, slot 1's reset and the tick's six. Nothing else in the code reads the matrix (scans of +0x94
// with a scaled index and of +0xbf8/+0xbfc over every code section). The ready hook zeroes the grown bytes and the
// vacated batch bytes before the constructor runs, which leaves the matrix as the game's constructor does (unwritten
// rows read as 0 rather than heap bytes).
//
// SWOFTY_CAP_MISCONDUCT_PAIRS=1 turns it on (off by default), on Steam 1.0.145 only. With it applied the misconduct pair
// clamp (SWOFTY_CAP_MISCONDUCT_CLAMP) stands down. SWOFTY_CAP_MISCONDUCT_PAIRS_CHECK=1 logs the first row and the first
// pair read past 26, and a row or car count the matrix does not hold.

namespace swofty_core::capacity::misconduct_pairs {

namespace {

namespace cap = swofty_core::capacity;
using cap::Build;

constexpr const char *NAME = "misconduct pair matrix";
constexpr const char *ENV = "SWOFTY_CAP_MISCONDUCT_PAIRS";
constexpr const char *CHECK_ENV = "SWOFTY_CAP_MISCONDUCT_PAIRS_CHECK";
constexpr Build STEAM = Build::steam_1_0_145;

constexpr uint32_t STOCK_SIZE = 0xc00;
constexpr uint32_t MATRIX = 0x94, STOCK_SIDE = 27, SIDE = VEHICLES, CELL = 4;
constexpr uint32_t BATCH_SIZE = 0xbf8, BATCH_START = 0xbfc, TAIL = STOCK_SIZE - BATCH_SIZE;
constexpr uint32_t GROWN_END = MATRIX + SIDE * SIDE * CELL;
constexpr unsigned SIDE_SHIFT = 6;
static_assert(MATRIX + STOCK_SIDE * STOCK_SIDE * CELL == BATCH_SIZE && BATCH_START == BATCH_SIZE + 4);
static_assert(SIDE == 1u << SIDE_SHIFT);

constexpr Move MOVES[] = {{BATCH_SIZE, STOCK_SIZE, TAIL}};

constexpr cap::FnAt CTOR_BATCH[] = {{Build::steam_1_0_145, 0x358d891, "49 c7 86 f8 0b 00 00 01 00 00 00"}};
constexpr cap::FnAt RESET_BATCH[] = {{Build::steam_1_0_145, 0x35b537a, "48 c7 85 f8 0b 00 00 01 00 00 00"}};
constexpr cap::FnAt TICK_SIZE[] = {{Build::steam_1_0_145, 0x35b5b94, "41 8b 93 f8 0b 00 00"}};
constexpr cap::FnAt TICK_START[] = {{Build::steam_1_0_145, 0x35b5ba4, "45 8b 83 fc 0b 00 00"}};
constexpr cap::FnAt TICK_START_CLEAR[] = {{Build::steam_1_0_145, 0x35b5bb7, "41 c7 83 fc 0b 00 00 00 00 00 00"}};
constexpr cap::FnAt TICK_ROW_LIMIT[] = {{Build::steam_1_0_145, 0x35b5bcc, "be 1a 00 00 00"}};
constexpr cap::FnAt TICK_ROW_BOUND[] = {{Build::steam_1_0_145, 0x35b5bd4, "41 83 fa 1b"}};
constexpr cap::FnAt TICK_ROW[] = {{Build::steam_1_0_145, 0x35b5c11, "41 0f b6 ab fc 0b 00 00"}};
constexpr cap::FnAt TICK_SIZE_NEXT[] = {{Build::steam_1_0_145, 0x35b5e16, "41 8b 93 f8 0b 00 00"}};
constexpr cap::FnAt TICK_START_NEXT[] = {{Build::steam_1_0_145, 0x35b5e1d, "45 8b 83 fc 0b 00 00"}};
constexpr cap::FnAt TICK_START_STORE[] = {{Build::steam_1_0_145, 0x35b5e38, "41 89 93 fc 0b 00 00"}};
static_assert(cap::fn_table_ok(CTOR_BATCH) && cap::fn_table_ok(RESET_BATCH) && cap::fn_table_ok(TICK_SIZE) &&
              cap::fn_table_ok(TICK_START) && cap::fn_table_ok(TICK_START_CLEAR) && cap::fn_table_ok(TICK_ROW_LIMIT) &&
              cap::fn_table_ok(TICK_ROW_BOUND) && cap::fn_table_ok(TICK_ROW) && cap::fn_table_ok(TICK_SIZE_NEXT) &&
              cap::fn_table_ok(TICK_START_NEXT) && cap::fn_table_ok(TICK_START_STORE));

constexpr Accessor ACCESSORS[] = {
    {"site_Sess_BlueFlagCheck_AllocSize", Field::imm, STOCK_SIZE},
    {.site = "Sess_MisconductManager_Ctor+0x1351", .field = Field::disp, .old_value = BATCH_SIZE, .fn = {"<image>", CTOR_BATCH}},
    {.site = "blue flag check slot 1+0x2fa", .field = Field::disp, .old_value = BATCH_SIZE, .fn = {"<image>", RESET_BATCH}},
    {.site = "Sess_Misconduct_UpdateTick+0xb4", .field = Field::disp, .old_value = BATCH_SIZE, .fn = {"<image>", TICK_SIZE}},
    {.site = "Sess_Misconduct_UpdateTick+0xc4", .field = Field::disp, .old_value = BATCH_START, .fn = {"<image>", TICK_START}},
    {.site = "Sess_Misconduct_UpdateTick+0xd7",
     .field = Field::disp,
     .old_value = BATCH_START,
     .fn = {"<image>", TICK_START_CLEAR}},
    {.site = "Sess_Misconduct_UpdateTick+0xec",
     .field = Field::imm,
     .old_value = STOCK_SIDE - 1,
     .value = SIDE - 1,
     .fn = {"<image>", TICK_ROW_LIMIT}},
    {.site = "Sess_Misconduct_UpdateTick+0xf4",
     .field = Field::imm,
     .old_value = STOCK_SIDE,
     .value = SIDE,
     .fn = {"<image>", TICK_ROW_BOUND}},
    {.site = "Sess_Misconduct_UpdateTick+0x131", .field = Field::disp, .old_value = BATCH_START, .fn = {"<image>", TICK_ROW}},
    {.site = "Sess_Misconduct_UpdateTick+0x336",
     .field = Field::disp,
     .old_value = BATCH_SIZE,
     .fn = {"<image>", TICK_SIZE_NEXT}},
    {.site = "Sess_Misconduct_UpdateTick+0x33d",
     .field = Field::disp,
     .old_value = BATCH_START,
     .fn = {"<image>", TICK_START_NEXT}},
    {.site = "Sess_Misconduct_UpdateTick+0x358",
     .field = Field::disp,
     .old_value = BATCH_START,
     .fn = {"<image>", TICK_START_STORE}},
};

// The fill's `lea eax, [rax + rax*8]; lea r12d, [rax + rax*2]` (r12 = row * 27, the row in eax) and the read's
// `lea rcx, [rcx + rcx*8]; lea rcx, [rcx + rcx*2]` (id_a * 27): no branch lands inside either pair.
constexpr uintptr_t ROW_STRIDE_RVA = 0x35b5c77;
constexpr uint8_t ROW_STRIDE[] = {0x8d, 0x04, 0xc0, 0x44, 0x8d, 0x24, 0x40};
constexpr uintptr_t PAIR_STRIDE_RVA = 0x35b640f;
constexpr uint8_t PAIR_STRIDE[] = {0x48, 0x8d, 0x0c, 0xc9, 0x48, 0x8d, 0x0c, 0x49};
constexpr uintptr_t PAIR_ID_B = 0x38;

std::atomic<uint64_t> image{};
std::atomic<bool> checking{};
std::atomic<bool> said_row{}, said_pair{}, said_outside{};

void check_row(uint64_t row, uint64_t cars)
{
    if ((row >= SIDE - 1 || cars > SIDE) && !said_outside.exchange(true))
        swofty::log("[cap] %s check: row %llu with %llu cars is past the %u x %u matrix (logged once)", NAME,
                    (unsigned long long)row, (unsigned long long)cars, SIDE, SIDE);
    else if (row >= STOCK_SIDE && !said_row.exchange(true))
        swofty::log("[cap] %s check: row %llu of %llu cars filled at stride %u (logged once)", NAME, (unsigned long long)row,
                    (unsigned long long)cars, SIDE);
}

void row_stride(safetyhook::Context &c)
{
    const uint64_t row = c.rax & 0xffffffffu;
    c.r12 = row << SIDE_SHIFT;
    c.rip = image.load(std::memory_order_relaxed) + ROW_STRIDE_RVA + sizeof ROW_STRIDE;
    if (checking.load(std::memory_order_relaxed))
        check_row(row, c.rdi & 0xffffffffu);
}

void pair_stride(safetyhook::Context &c)
{
    const uint64_t a = c.rcx & 0xff;
    c.rcx = a << SIDE_SHIFT;
    c.rip = image.load(std::memory_order_relaxed) + PAIR_STRIDE_RVA + sizeof PAIR_STRIDE;
    if (!checking.load(std::memory_order_relaxed) || !swofty::mem::readable(uintptr_t(c.rbx + PAIR_ID_B), 1))
        return;
    const uint64_t b = *reinterpret_cast<const uint8_t *>(c.rbx + PAIR_ID_B);
    if ((a >= STOCK_SIDE || b >= STOCK_SIDE) && !said_pair.exchange(true))
        swofty::log("[cap] %s check: read the pair of vehicles %llu and %llu at cell %llu (logged once)", NAME,
                    (unsigned long long)a, (unsigned long long)b, (unsigned long long)((a << SIDE_SHIFT) + b));
}

struct Stride {
    const char *site;
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn fn;
};

constexpr Stride STRIDES[] = {{"Sess_Misconduct_UpdateTick+0x197 (row stride)", ROW_STRIDE_RVA, ROW_STRIDE, row_stride},
                              {"Sess_Misconduct_UpdateTick+0x92f (pair stride)", PAIR_STRIDE_RVA, PAIR_STRIDE, pair_stride}};

safetyhook::MidHook *place(const Stride &s)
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

safetyhook::MidHook *hooks[std::size(STRIDES)] = {};

bool prepare()
{
    if (!wide_plan::asked("misconduct pair matrix", ENV) || !wide_plan::on_steam("misconduct pair matrix"))
        return false;
    char check[2] = {};
    checking = GetEnvironmentVariableA(CHECK_ENV, check, sizeof check) == 1 && check[0] == '1';
    return true;
}

bool finish(uint64_t, uint64_t)
{
    image = game_image();
    for (size_t i = 0; i < std::size(STRIDES); i++) {
        hooks[i] = place(STRIDES[i]);
        if (hooks[i])
            continue;
        for (size_t j = 0; j < i; j++)
            (void)hooks[j]->disable();
        return false;
    }
    Layout l;
    if (!finishing_layout(plan, l))
        return false;
    swofty::log("[cap] %s: %u x %u floats from +0x%x, the batch size and start at +0x%x of 0x%x bytes; %zu rows, 2 stride "
                "hooks%s",
                NAME, SIDE, SIDE, MATRIX, l.offset[0], l.size, std::size(ACCESSORS),
                checking.load(std::memory_order_relaxed) ? ", check on" : "");
    return true;
}

}

const Plan plan{
    .name = "misconduct pair matrix",
    .owner = Owner::heap("site_Sess_BlueFlagCheck_AllocSize", STOCK_SIZE, GROWN_END),
    .moves = MOVES,
    .accessors = ACCESSORS,
    .finish = finish,
    .ready = "site_Sess_BlueFlagCheck_Allocated",
    .prepare = prepare,
    .ready_zero = {BATCH_SIZE, STOCK_SIZE},
};

}
