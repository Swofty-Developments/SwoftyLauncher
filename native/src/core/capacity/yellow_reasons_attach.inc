// Included by relocate.cpp after exact_attach.inc, whose exact-site attach it uses.
//
// The yellow flag state is the object at +0x40 of Sess_Flags (the 0x1d38-byte rules object at GameModule+0x2a8). It
// holds a reason per car (int[27] at +0x130, owner +0x170) and a 27x27 int pair matrix (+0x19c, owner +0x1dc, row
// 0x6c). Sess_Flags_UpdateYellowReasons (Steam 0x14356fee0, from the rules update, vtable slot 25 at 0x14356d6b0)
// walks the session's vehicle records ([this+0x78]+0x88) and its vehicle indices ([this+0x80]) and indexes both by the
// record's id ([record+0x38]). Five walks check the id against 27 with std::array::at, which throws (an unhandled C++
// exception at session start on a grid of 28). Others have no check: the diagonal store, the pair matrix row of the
// inner car, the per-index reason pass, the rules update's row and reason clears. Sess_Flags_ApplyVehicleYellow
// (0x143584600) walks the indices too, into u32 masks.
//
// SWOFTY_CAP_YELLOW_REASONS=1 (Steam 1.0.145 only) takes the cars at or past 27 out of the yellow flag walks: each walk
// steps past such a car before it reads the reason or the matrix, the per-index passes skip its index, a flag post
// naming it reads no reason, ApplyVehicleYellow stops at its index, and the rules update leaves its row and reason
// alone. Those cars raise no yellow and get none from the reasons; the game's own incident distance test (0x143571e7b)
// still flags a car near an incident. Every car below 27 runs the game's own code, and a grid of 27 or fewer never
// leaves it. The 27 bit loops over the incident bitsets are bounded by the game.
// SWOFTY_CAP_YELLOW_REASONS_TEST_CAP=n (tests only, 1 to 26) takes the cars from n on out instead, so a stock grid runs
// the skips. SWOFTY_CAP_YELLOW_REASONS_CHECK=1 then reads the pair matrix at each update: every row and column of a car
// taken out must stay zero (`[cap] yellow reasons check`).
//
// Once the yellow flags plan grew the flags and the pair matrix to 64 cars (plans_yellow_flags.cpp, which requires this
// switch), only the mask walk and ApplyVehicleYellow keep their skips: their stack masks and the 33-column rows stay 27
// cars wide. The other sites are the plan's (its accessors patch several of them), and the check does not run.
//
// The mask walk's skip still makes the walk's stores for the car (0x143570d96 to 0x143570efb), so the car's
// VehicleController ([[this+0x68]+0x70][id]) is reset each update as the game resets every car below 27: bits 8, 16,
// 19 and 21 of +0x17c from the walk's network masks (eax, ecx, r8d, r9d: one bit per car below 32, from the 33-column
// rows), the yellow mask +0x168 from its stack mask (int[27] at rsp+0xe4; 0 past it, and both halves once the ai
// yellow plan widened the mask), and below 27 bit 12 of the car's +0x40 and +0x44 in the table at [this+0xd8] (from ecx
// and edx). Without it a car's yellow mask kept every bit the nearby walk ORs into it once the plan holds 64 cars.
namespace yellow_reasons_attach {

namespace ea = exact_attach;

constexpr const char *NAME = "yellow reasons guard";
constexpr const char *ENV = "SWOFTY_CAP_YELLOW_REASONS";
constexpr uint64_t STOCK = 27;
constexpr uint64_t VEHICLE_ID = 0x38;
constexpr uint64_t NO_VEHICLE = 0xff;
constexpr uint64_t MATRIX = 0x19c;
constexpr uint64_t ROW = 0x6c;
constexpr uint64_t ZF = 0x40;

// The walks' continue points, by the RVA of the hook that skips to them.
constexpr uintptr_t REASON_WALK = 0x35704f7;
constexpr uintptr_t REASON_NEXT = 0x35704e0;
constexpr uintptr_t DIAGONAL_WALK = 0x35705d5;
constexpr uintptr_t DIAGONAL_NEXT = 0x35705c5;
constexpr uintptr_t INDEX_PASS = 0x3570b00;
constexpr uintptr_t INDEX_NEXT = 0x3570b32;
constexpr uintptr_t MASK_WALK = 0x3570d96;
constexpr uintptr_t MASK_NEXT = 0x3570d80;
constexpr uintptr_t PAIR_OUTER = 0x3570f30;
constexpr uintptr_t PAIR_OUTER_NEXT = 0x3570f00;
constexpr uintptr_t PAIR_INNER = 0x3570f8d;
constexpr uintptr_t PAIR_INNER_NEXT = 0x3570f76;
constexpr uintptr_t NEAR_OUTER = 0x3571680;
constexpr uintptr_t NEAR_OUTER_NEXT = 0x3571670;
constexpr uintptr_t NEAR_INNER = 0x35716c9;
constexpr uintptr_t NEAR_INNER_NEXT = 0x35716c0;
constexpr uintptr_t POST_REASON = 0x3571aba;
constexpr uintptr_t POST_REASON_NEXT = 0x3571ac6;
constexpr uintptr_t INDEX_REASON = 0x3571d13;
constexpr uintptr_t INDEX_REASON_NEXT = 0x3571d1b;
constexpr uintptr_t APPLY_WALK = 0x3584730;
constexpr uintptr_t APPLY_DONE = 0x35847c1;
constexpr uintptr_t ROW_CLEAR = 0x356d840;
constexpr uintptr_t ROW_CLEAR_NEXT = 0x356d87d;
constexpr uintptr_t REASON_CLEAR = 0x356d8c8;
constexpr uintptr_t REASON_CLEAR_NEXT = 0x356d8d7;
constexpr uintptr_t MATRIX_BASE_RVA = 0x3570206;

// movzx r9d, byte ptr [r9 + 0x38]: the reason walk's id, before its at().
constexpr uint8_t REASON_WALK_BYTES[] = {0x45, 0x0f, 0xb6, 0x49, 0x38};
// test byte ptr [r14 + 0x32], 0x20: the diagonal walk, before both its paths.
constexpr uint8_t DIAGONAL_WALK_BYTES[] = {0x41, 0xf6, 0x46, 0x32, 0x20};
// mov r8, [rcx + 0x70]; mov r8, [r8 + rdx*8]: the per-index reason pass, index rdx.
constexpr uint8_t INDEX_PASS_BYTES[] = {0x4c, 0x8b, 0x41, 0x70, 0x4d, 0x8b, 0x04, 0xd0};
// mov rdi, [rsi + 0x68]; movzx r14d, byte ptr [rbx + 0x38]: the mask write-back walk.
constexpr uint8_t MASK_WALK_BYTES[] = {0x48, 0x8b, 0x7e, 0x68, 0x44, 0x0f, 0xb6, 0x73, 0x38};
// mov rax, [rsp + 0x38]: the pair walk's outer car, before its diagonal read.
constexpr uint8_t PAIR_OUTER_BYTES[] = {0x48, 0x8b, 0x44, 0x24, 0x38};
// mov r15, [r12]; xor ebx, ebx: the pair walk's inner car, whose id is the matrix row.
constexpr uint8_t PAIR_INNER_BYTES[] = {0x4d, 0x8b, 0x3c, 0x24, 0x31, 0xdb};
// mov r9, [rsi + 0x68]; movzx ecx, byte ptr [r8 + 0x38]: the nearby walk's outer car.
constexpr uint8_t NEAR_OUTER_BYTES[] = {0x4c, 0x8b, 0x4e, 0x68, 0x41, 0x0f, 0xb6, 0x48, 0x38};
// mov rdi, [r9]; movzx ebx, byte ptr [rdi + 0x38]: the nearby walk's inner car.
constexpr uint8_t NEAR_INNER_BYTES[] = {0x49, 0x8b, 0x39, 0x0f, 0xb6, 0x5f, 0x38};
// movzx eax, byte ptr [rdi + rbx*8 + 0x11]: a flag post's car. The hook moves only this instruction.
constexpr uint8_t POST_REASON_BYTES[] = {0x0f, 0xb6, 0x44, 0xdf, 0x11};
// mov eax, [rsi + rax*4 + 0x130]: the flag post's reason, which the skip passes over.
constexpr uintptr_t POST_REASON_READ = 0x3571abf;
constexpr uint8_t POST_REASON_READ_BYTES[] = {0x8b, 0x84, 0x86, 0x30, 0x01, 0x00, 0x00};
// cmp dword ptr [rsi + rdi*4 + 0x130], 3: the per-index flag pass's reason, index rdi, read by sete r8b.
constexpr uint8_t INDEX_REASON_BYTES[] = {0x83, 0xbc, 0xbe, 0x30, 0x01, 0x00, 0x00, 0x03};
// mov r10, [rsi + 0x78]; movzx r9d, cl: ApplyVehicleYellow's index walk, index cl.
constexpr uint8_t APPLY_WALK_BYTES[] = {0x4c, 0x8b, 0x56, 0x78, 0x44, 0x0f, 0xb6, 0xc9};
// movzx ecx, byte ptr [rax + 0x38]; imul rcx, rcx, 0x6c: the rules update's row clear.
constexpr uint8_t ROW_CLEAR_BYTES[] = {0x0f, 0xb6, 0x48, 0x38, 0x48, 0x6b, 0xc9, 0x6c};
// movzx ecx, byte ptr [rax + 0x38]; mov dword ptr [rbx + rcx*4 + 0x170], 0: the rules update's reason clear.
constexpr uint8_t REASON_CLEAR_BYTES[] = {0x0f, 0xb6, 0x48, 0x38, 0xc7, 0x84, 0x8b, 0x70,
                                          0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// lea rdi, [rsi + 0x19c]: the matrix base the walks index.
constexpr uint8_t MATRIX_BASE[] = {0x48, 0x8d, 0xbe, 0x9c, 0x01, 0x00, 0x00};

uint64_t held = STOCK;
bool checking = false;
// One first-skip line per walk, so a run shows which walks meet a car past the cap.
constexpr size_t WALKS = 13;
std::atomic<bool> said[WALKS]{}, check_said{};
std::atomic<uint64_t> skipped{}, checked{}, nonzero{};

uint8_t byte_at(uintptr_t at) { return *reinterpret_cast<const uint8_t *>(at); }

uintptr_t pointer_at(uintptr_t at) { return *reinterpret_cast<const uintptr_t *>(at); }

uint8_t id_of(uintptr_t record) { return byte_at(record + VEHICLE_ID); }

void leave(safetyhook::Context &c, uintptr_t to, uint64_t id, const char *walk, size_t which)
{
    c.rip = image_base() + to;
    skipped.fetch_add(1, std::memory_order_relaxed);
    if (which < WALKS && !said[which].exchange(true))
        swofty::log("[cap] %s: left vehicle %llu out of the yellow flags (%s; logged once per walk)", NAME,
                    (unsigned long long)id, walk);
}

void check(uintptr_t flags)
{
    if (!checking || held >= STOCK)
        return;
    const auto *matrix = reinterpret_cast<const uint32_t *>(flags + MATRIX);
    uint64_t found = 0;
    for (uint64_t row = 0; row < STOCK; ++row)
        for (uint64_t col = 0; col < STOCK; ++col)
            if ((row >= held || col >= held) && matrix[row * (ROW / sizeof(uint32_t)) + col] && !found++ &&
                !check_said.exchange(true))
                swofty::log("[cap] yellow reasons check: pair %llu,%llu of a car taken out is 0x%x", (unsigned long long)row,
                            (unsigned long long)col, matrix[row * (ROW / sizeof(uint32_t)) + col]);
    if (found)
        nonzero.fetch_add(1, std::memory_order_relaxed);
    const uint64_t n = checked.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n == 1 || n == 100 || n == 10000 || n == 1000000)
        swofty::log("[cap] yellow reasons check: %llu updates read, %llu with a nonzero pair of a car past %llu; %llu "
                    "skips",
                    (unsigned long long)n, (unsigned long long)nonzero.load(std::memory_order_relaxed),
                    (unsigned long long)held - 1, (unsigned long long)skipped.load(std::memory_order_relaxed));
}

void reason_walk(safetyhook::Context &c)
{
    const uint64_t id = id_of(c.r9);
    if (id >= held)
        leave(c, REASON_NEXT, id, "reason walk", 0);
}

void diagonal_walk(safetyhook::Context &c)
{
    const uint64_t id = id_of(c.r14);
    if (id >= held)
        leave(c, DIAGONAL_NEXT, id, "diagonal walk", 1);
}

void index_pass(safetyhook::Context &c)
{
    if (!c.rdx)
        check(c.rsi);
    if (c.rdx >= held)
        leave(c, INDEX_NEXT, c.rdx, "reason pass by index", 2);
}

constexpr uint64_t AI_SYSTEM = 0x68;
constexpr uint64_t CONTROLLERS = 0x70;
constexpr uint64_t CONTROLLERS_END = 0x78;
constexpr uint64_t CONTROLLER_FLAGS = 0x17c;
constexpr uint64_t YELLOW_MASK = 0x168;
constexpr uint64_t STACK_MASKS = 0xe4;
constexpr uint64_t CAR_TABLE = 0xd8;
constexpr uint64_t CAR_TABLE_ROWS = 0x40;
constexpr uint32_t NETWORK_BIT = 12;
constexpr uint64_t MASK_BITS = 32;
bool wide_yellow_mask = false;

bool named(uint64_t mask, uint64_t id) { return id < MASK_BITS && ((uint32_t(mask) >> id) & 1u); }

void put_bit(uint32_t &word, uint32_t bit, bool on) { word = (word & ~(1u << bit)) | (uint32_t(on) << bit); }

void mask_stores(const safetyhook::Context &c, uint64_t id)
{
    const uintptr_t ai = pointer_at(c.rsi + AI_SYSTEM);
    const uintptr_t begin = pointer_at(ai + CONTROLLERS);
    const uintptr_t end = pointer_at(ai + CONTROLLERS_END);
    if (end < begin || id >= (end - begin) / sizeof(uintptr_t))
        return;
    const uintptr_t controller = pointer_at(begin + id * sizeof(uintptr_t));
    if (!controller)
        return;
    auto *flags = reinterpret_cast<uint32_t *>(controller + CONTROLLER_FLAGS);
    uint32_t f = *flags;
    put_bit(f, 8, named(c.rax, id));
    put_bit(f, 16, named(c.rcx, id));
    put_bit(f, 19, named(c.r8, id));
    put_bit(f, 21, named(c.r9, id));
    *flags = f;
    const uint32_t mask = id < STOCK ? *reinterpret_cast<const uint32_t *>(c.rsp + STACK_MASKS + id * sizeof(uint32_t)) : 0;
    if (wide_yellow_mask)
        *reinterpret_cast<uint64_t *>(controller + YELLOW_MASK) = mask;
    else
        *reinterpret_cast<uint32_t *>(controller + YELLOW_MASK) = mask;
    const uintptr_t table = pointer_at(c.rsi + CAR_TABLE);
    if (id >= STOCK || !table)
        return;
    auto *row = reinterpret_cast<uint32_t *>(table + CAR_TABLE_ROWS + id * 2 * sizeof(uint32_t));
    put_bit(row[0], NETWORK_BIT, named(c.rcx, id));
    put_bit(row[1], NETWORK_BIT, named(c.rdx, id));
}

void mask_walk(safetyhook::Context &c)
{
    const uint64_t id = id_of(c.rbx);
    if (id >= held && id != NO_VEHICLE)
        mask_stores(c, id);
    if (id >= held)
        leave(c, MASK_NEXT, id, "mask walk, its controller stores made in core", 3);
}

void pair_outer(safetyhook::Context &c)
{
    const uint64_t id = id_of(pointer_at(pointer_at(c.rsp + 0x38)));
    if (id >= held)
        leave(c, PAIR_OUTER_NEXT, id, "pair walk", 4);
}

void pair_inner(safetyhook::Context &c)
{
    const uint64_t id = id_of(pointer_at(c.r12));
    if (id >= held)
        leave(c, PAIR_INNER_NEXT, id, "pair walk row", 5);
}

void near_outer(safetyhook::Context &c)
{
    const uint64_t id = id_of(c.r8);
    if (id >= held)
        leave(c, NEAR_OUTER_NEXT, id, "nearby walk", 6);
}

void near_inner(safetyhook::Context &c)
{
    const uint64_t id = id_of(pointer_at(c.r9));
    if (id >= held)
        leave(c, NEAR_INNER_NEXT, id, "nearby walk row", 7);
}

void post_reason(safetyhook::Context &c)
{
    const uint64_t id = byte_at(c.rdi + c.rbx * 8 + 0x11);
    if (id < held || id == NO_VEHICLE)
        return;
    c.rax = 0;
    leave(c, POST_REASON_NEXT, id, "flag post", 8);
}

void index_reason(safetyhook::Context &c)
{
    if (c.rdi < held)
        return;
    c.rflags &= ~ZF;
    leave(c, INDEX_REASON_NEXT, c.rdi, "flag pass by index", 9);
}

void apply_walk(safetyhook::Context &c)
{
    const uint64_t index = c.rcx & 0xff;
    if (index >= held)
        leave(c, APPLY_DONE, index, "apply vehicle yellow", 10);
}

void row_clear(safetyhook::Context &c)
{
    const uint64_t id = id_of(c.rax);
    if (id >= STOCK)
        leave(c, ROW_CLEAR_NEXT, id, "rules update row clear", 11);
}

void reason_clear(safetyhook::Context &c)
{
    const uint64_t id = id_of(c.rax);
    if (id < STOCK)
        return;
    c.rcx = id;
    leave(c, REASON_CLEAR_NEXT, id, "rules update reason clear", 12);
}

struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn fn;
};

constexpr Site SITES[] = {
    {REASON_WALK, REASON_WALK_BYTES, reason_walk},    {DIAGONAL_WALK, DIAGONAL_WALK_BYTES, diagonal_walk},
    {INDEX_PASS, INDEX_PASS_BYTES, index_pass},       {MASK_WALK, MASK_WALK_BYTES, mask_walk},
    {PAIR_OUTER, PAIR_OUTER_BYTES, pair_outer},       {PAIR_INNER, PAIR_INNER_BYTES, pair_inner},
    {NEAR_OUTER, NEAR_OUTER_BYTES, near_outer},       {NEAR_INNER, NEAR_INNER_BYTES, near_inner},
    {POST_REASON, POST_REASON_BYTES, post_reason},    {INDEX_REASON, INDEX_REASON_BYTES, index_reason},
    {APPLY_WALK, APPLY_WALK_BYTES, apply_walk},       {ROW_CLEAR, ROW_CLEAR_BYTES, row_clear},
    {REASON_CLEAR, REASON_CLEAR_BYTES, reason_clear},
};

bool test_cap()
{
    char value[16]{};
    DWORD n = GetEnvironmentVariableA("SWOFTY_CAP_YELLOW_REASONS_TEST_CAP", value, sizeof value);
    if (!n)
        return true;
    unsigned cars = 0;
    auto r = std::from_chars(value, value + (n < sizeof value ? n : 0), cars);
    if (n >= sizeof value || r.ec != std::errc{} || r.ptr != value + n || cars < 1 || cars >= STOCK) {
        swofty::log("[cap] %s refused: SWOFTY_CAP_YELLOW_REASONS_TEST_CAP must be 1 to %llu", NAME,
                    (unsigned long long)STOCK - 1);
        return false;
    }
    held = cars;
    swofty::log("[cap] %s: TEST ONLY: cars from %u on are taken out of the yellow flags, where the game holds %llu; never "
                "set it outside a test",
                NAME, cars, (unsigned long long)STOCK);
    return true;
}

constexpr Site GROWN_SITES[] = {
    {MASK_WALK, MASK_WALK_BYTES, mask_walk},
    {APPLY_WALK, APPLY_WALK_BYTES, apply_walk},
};

void install()
{
    if (!ea::switched_on(ENV))
        return;
    if (!test_cap())
        return;
    const bool grown = swofty_core::capacity::yellow_flags::grown();
    wide_yellow_mask = swofty_core::capacity::applied(swofty_core::capacity::ai_yellow::plan);
    checking = !grown && ea::switched_on("SWOFTY_CAP_YELLOW_REASONS_CHECK");
    const ea::ExactBytes checks[] = {{MATRIX_BASE_RVA, MATRIX_BASE}, {POST_REASON_READ, POST_REASON_READ_BYTES}};
    const std::span<const Site> sites = grown ? std::span<const Site>(GROWN_SITES) : std::span<const Site>(SITES);
    std::array<ea::ExactHook, std::size(SITES)> hooks{};
    for (size_t i = 0; i < sites.size(); ++i)
        hooks[i] = {{sites[i].rva, sites[i].bytes}, sites[i].fn};
    const auto checked = grown ? std::span<const ea::ExactBytes>() : std::span<const ea::ExactBytes>(checks);
    const auto hooked = std::span<const ea::ExactHook>(hooks).first(sites.size());
    if (!ea::attach(NAME, checked, hooked, "exact Steam yellow flag walk"))
        return;
    swofty::log("[cap] %s attached: %zu walk sites take the cars from %llu on out of the yellow flags%s%s%s", NAME, sites.size(),
                (unsigned long long)held, grown ? " (the yellow flags plan holds the rest)" : "",
                wide_yellow_mask ? "; the yellow mask reset is 64-bit" : "", checking ? "; check on" : "");
}

} // namespace yellow_reasons_attach
