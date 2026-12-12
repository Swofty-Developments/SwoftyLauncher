// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Session result rows (result_rows_logic.hpp): Game_Entrants_BuildResultRowsWithBestLap (Steam 0x140beaed0) appends a
// 0x1c-byte row per entrant to a 26-row block with no bound. It fills the weekend results history's race blocks (+0x2c0
// + k * 0x2e0, from the .trace handler of finalised race results) and the results table's stack block.
// Game_SessionResults_PopulateTable (0x141836b70, frame 0x11c8) gets its rows at rsp+0x3d0 (count rsp+0x6a8) either
// from that builder or from GetRaceResultRows (0x140beadb0), which copies a history block, copies them to rsp+0xe80
// (count rsp+0x1158), walks them into heap entries that keep a pointer to their row, and looks entrants up in them.
//
// The history's race blocks are also written by the save loader (0x140becf60, "race_data") and the network reader
// (0x140bebfd0), each appending a row with no bound, and read by the save writer (0x140bec950) and the network writer
// (0x140beb610).
//
// The hooks: each append (the builder's, the save loader's, the network reader's) keeps its row in the core and leaves
// the block's rows past its own alone (the block's count still counts every car); each copy of more rows than a block
// holds copies the block's rows and gives the destination the core's rows; the table's walk and lookup and the save
// writer read the core's contiguous rows. The network writer is not ported: it logs once when it meets a block with
// more rows than it holds.
//
// SWOFTY_CAP_RESULT_ROWS=1 turns it on (off by default), on the exact Steam 1.0.145 image. SWOFTY_CAP_RESULT_ROWS_TEST=<n>
// (diagnostics, 1 to 25) keeps only n rows in each block, so a stock field takes every path above and a reader the hooks
// miss shows stale rows.
namespace result_rows_attach {

namespace rr = cap::result_rows;

constexpr const char *NAME = "session result rows";

std::mutex lock;
rr::Shadows<32> shadows;
size_t limit = rr::STOCK_ROWS;
std::atomic<uint64_t> most{rr::STOCK_ROWS};
std::atomic<bool> active{false}, lost{false}, send_met{false};
thread_local uintptr_t walk = 0;
thread_local uintptr_t save_object = 0;
thread_local bool save_redirected = false;
thread_local std::array<uint8_t, rr::ROWS * rr::ROW> save_rows;

constexpr uint8_t APPEND[] = {0x48, 0x8b, 0x96, 0xd8, 0x02, 0x00, 0x00};
constexpr uint8_t APPEND_COUNT[] = {0x48, 0xff, 0x86, 0xd8, 0x02, 0x00, 0x00};
constexpr uint8_t APPEND_NEXT[] = {0x49, 0x83, 0xc6, 0x08, 0x4d, 0x39, 0xfe};
constexpr uint8_t STORED_COPY[] = {0x48, 0x8d, 0x0c, 0xc0, 0x4c, 0x8d, 0x04, 0x49};
constexpr uint8_t STORED_DONE[] = {0xeb, 0xab};
constexpr uint8_t TABLE_COPY[] = {0x48, 0x8d, 0xb4, 0x24, 0x80, 0x0e, 0x00, 0x00};
constexpr uint8_t TABLE_COUNT[] = {0x48, 0x89, 0x9c, 0x24, 0x58, 0x11, 0x00, 0x00};
constexpr uint8_t TABLE_END[] = {0x4e, 0x8d, 0x3c, 0x34, 0x49, 0x81, 0xc7, 0x80, 0x0e, 0x00, 0x00};
constexpr uint8_t TABLE_WALK[] = {0x31, 0xed};
constexpr uint8_t BEST_COPY[] = {0x48, 0x8d, 0x8c, 0x24, 0x80, 0x0e, 0x00, 0x00};
constexpr uint8_t BEST_COUNT[] = {0x48, 0x89, 0xb4, 0x24, 0x58, 0x11, 0x00, 0x00};
constexpr uint8_t LOOKUP[] = {0x48, 0x8b, 0x8c, 0x24, 0x58, 0x11, 0x00, 0x00};
constexpr uint8_t LOOKUP_DONE[] = {0x4c, 0x89, 0xcd};
constexpr uint8_t SAVE_ROWS[] = {0x4b, 0x8d, 0x04, 0xff, 0x48, 0x8d, 0x04, 0x40};
constexpr uint8_t SAVE_NEXT[] = {0x48, 0x81, 0xc7, 0xe0, 0x02, 0x00, 0x00};
constexpr uint8_t LOAD_ROW[] = {0x4c, 0x8b, 0x44, 0x24, 0x40};
constexpr uint8_t LOAD_DONE[] = {0x48, 0x8b, 0x54, 0x24, 0x58};
constexpr uint8_t READ_ROW[] = {0x49, 0x8b, 0x8e, 0xd8, 0x02, 0x00, 0x00};
constexpr uint8_t READ_COUNT[] = {0x49, 0xff, 0x86, 0xd8, 0x02, 0x00, 0x00};
constexpr uint8_t READ_NEXT[] = {0x41, 0xff, 0xc4};
constexpr uint8_t SEND[] = {0x48, 0x8d, 0x59, 0x30, 0x48, 0x81, 0xc1, 0xd0, 0x08, 0x00, 0x00};
constexpr uintptr_t APPEND_RVA = 0xbeaf2a, APPEND_COUNT_RVA = 0xbeaf65, APPEND_NEXT_RVA = 0xbeaf6c;
constexpr uintptr_t STORED_COPY_RVA = 0xbeaeb6, STORED_DONE_RVA = 0xbeaec9;
constexpr uintptr_t TABLE_COPY_RVA = 0x1837373, TABLE_COUNT_RVA = 0x1837389;
constexpr uintptr_t TABLE_END_RVA = 0x18373a2, TABLE_WALK_RVA = 0x18373ad;
constexpr uintptr_t BEST_COPY_RVA = 0x183772f, BEST_COUNT_RVA = 0x1837744;
constexpr uintptr_t LOOKUP_RVA = 0x1837b00, LOOKUP_DONE_RVA = 0x1837b73;
constexpr uintptr_t SAVE_ROWS_RVA = 0xbecb9f, SAVE_NEXT_RVA = 0xbeca76;
constexpr uintptr_t LOAD_ROW_RVA = 0xbed2e8, LOAD_DONE_RVA = 0xbed32c;
constexpr uintptr_t READ_ROW_RVA = 0xbec8ac, READ_COUNT_RVA = 0xbec8fa, READ_NEXT_RVA = 0xbec901;
constexpr uintptr_t SEND_RVA = 0xbeb629;

constexpr uint64_t TABLE_ROWS = 0x3d0, TABLE_ROWS_COPY = 0xe80, TABLE_COPY_COUNT = 0x1158;
constexpr uint64_t LOOKUP_SPILL = 0x78, LOOKUP_KIND = 0x128;
constexpr uint32_t KIND_INDEX = 0x10;
constexpr uint64_t HISTORY_BLOCKS = 0x2c0, SEND_BLOCKS = 0x30, HISTORY_BLOCK = 0x2e0, HISTORY_RACES = 3;
constexpr uint64_t LOAD_COUNT = 0x40, LOAD_BLOCK = 0x48;
constexpr uint64_t READ_SPILL = 0x38, READ_POSITION = 0x4c, READ_STATUS = 0x60;

uint64_t count_of(uintptr_t block) { return *reinterpret_cast<const uint64_t *>(block + rr::COUNT_OFFSET); }

void note(uint64_t rows)
{
    uint64_t seen = most.load(std::memory_order_relaxed);
    while (rows > seen && !most.compare_exchange_weak(seen, rows, std::memory_order_relaxed)) {
    }
    if (rows > seen)
        swofty::log("[cap] %s: a block holds %llu rows, the rows from %zu in the core", NAME, (unsigned long long)rows, limit);
}

void note_lost(uint64_t count, size_t rows)
{
    if (!lost.exchange(true))
        swofty::log("[cap] %s: a copy of %llu rows kept %zu, the core did not see the rest appended (logged once)", NAME,
                    (unsigned long long)count, rows);
}

bool keep_row(uintptr_t block, uint64_t at, const uint8_t *row)
{
    std::lock_guard<std::mutex> g(lock);
    rr::Shadow *s = at ? shadows.find(block) : nullptr;
    return rr::append(s ? *s : shadows.take(block), at, row, limit);
}

void append(safetyhook::Context &c)
{
    const uintptr_t block = c.rsi;
    const uint64_t at = count_of(block);
    if (at >= rr::ROWS) {
        c.rip = image_base() + APPEND_NEXT_RVA;
        return;
    }
    uint8_t row[rr::ROW] = {};
    const uint32_t fields[] = {uint32_t(c.r13), uint32_t(c.rbx), uint32_t(c.rbp), uint32_t(c.rcx)};
    std::memcpy(row, fields, sizeof fields);
    std::memcpy(row + 0x10, &c.xmm0.f32[0], sizeof(float));
    const uint16_t team = uint16_t(c.rax);
    std::memcpy(row + 0x18, &team, sizeof team);
    if (keep_row(block, at, row))
        return;
    note(at + 1);
    c.rip = image_base() + APPEND_COUNT_RVA;
}

void load_row(safetyhook::Context &c)
{
    const uintptr_t block = *reinterpret_cast<const uintptr_t *>(c.rsp + LOAD_BLOCK);
    uint64_t &count = **reinterpret_cast<uint64_t *const *>(c.rsp + LOAD_COUNT);
    const uint64_t at = count;
    if (at >= rr::ROWS) {
        c.rip = image_base() + LOAD_DONE_RVA;
        return;
    }
    uint8_t row[rr::ROW] = {};
    const uint32_t fields[] = {uint32_t(c.rbx), uint32_t(c.rdi), uint32_t(c.r14)};
    std::memcpy(row, fields, sizeof fields);
    std::memcpy(row + 0xc, &c.xmm6.f32[0], sizeof(float));
    std::memcpy(row + 0x10, &c.xmm7.f32[0], sizeof(float));
    row[0x18] = uint8_t(c.r12);
    row[0x19] = uint8_t(c.rax);
    if (keep_row(block, at, row))
        return;
    count = at + 1;
    note(at + 1);
    c.rip = image_base() + LOAD_DONE_RVA;
}

void read_row(safetyhook::Context &c)
{
    const uintptr_t block = c.r14;
    const uint64_t at = count_of(block);
    if (at < rr::ROWS) {
        uint8_t row[rr::ROW] = {};
        const uint32_t fields[] = {uint32_t(c.rax), uint32_t(uint8_t(c.r11)), uint32_t(uint8_t(c.r13)),
                                   uint32_t(c.r15), uint32_t(c.r10),          uint32_t(c.r9)};
        std::memcpy(row, fields, sizeof fields);
        row[0x18] = *reinterpret_cast<const uint8_t *>(c.rsp + READ_POSITION);
        row[0x19] = *reinterpret_cast<const uint8_t *>(c.rsp + READ_STATUS);
        if (keep_row(block, at, row))
            return;
        note(at + 1);
    }
    *reinterpret_cast<uint32_t *>(c.rsp + READ_SPILL) = uint32_t(c.r10);
    c.rip = image_base() + (at < rr::ROWS ? READ_COUNT_RVA : READ_NEXT_RVA);
}

size_t copy_rows(uintptr_t from, uintptr_t to, uint64_t count, uintptr_t *rows)
{
    size_t n;
    {
        std::lock_guard<std::mutex> g(lock);
        const rr::Shadow *core = shadows.find(from);
        rr::Shadow &into = shadows.take(to);
        n = rr::copy(reinterpret_cast<const uint8_t *>(from), core, count, reinterpret_cast<uint8_t *>(to), into, limit);
        if (rows)
            *rows = reinterpret_cast<uintptr_t>(into.rows.data());
    }
    if (n < count)
        note_lost(count, n);
    note(n);
    return n;
}

void stored_copy(safetyhook::Context &c)
{
    if (c.rax <= limit)
        return;
    const size_t n = copy_rows(c.rdx, c.rsi, c.rax, nullptr);
    *reinterpret_cast<uint64_t *>(c.rsi + rr::COUNT_OFFSET) = n;
    c.rip = image_base() + STORED_DONE_RVA;
}

void table_copy(safetyhook::Context &c)
{
    if (c.rbx <= limit)
        return;
    uintptr_t rows = 0;
    const size_t n = copy_rows(c.r15, c.rsp + TABLE_ROWS_COPY, c.rbx, &rows);
    c.rbx = n;
    c.r14 = n * rr::ROW;
    c.rsi = rows;
    walk = rows;
    c.rip = image_base() + TABLE_COUNT_RVA;
}

void table_end(safetyhook::Context &c)
{
    if (!walk || c.rsi != walk)
        return;
    walk = 0;
    c.r15 = c.rsi + c.r14;
    c.rip = image_base() + TABLE_WALK_RVA;
}

void best_copy(safetyhook::Context &c)
{
    if (c.rsi <= limit)
        return;
    c.rsi = copy_rows(c.rsp + TABLE_ROWS, c.rsp + TABLE_ROWS_COPY, c.rsi, nullptr);
    c.rip = image_base() + BEST_COUNT_RVA;
}

void lookup(safetyhook::Context &c)
{
    const uint64_t count = *reinterpret_cast<const uint64_t *>(c.rsp + TABLE_COPY_COUNT);
    if (count <= limit)
        return;
    const uintptr_t block = c.rsp + TABLE_ROWS_COPY;
    const bool index_only = *reinterpret_cast<const uint32_t *>(c.rsp + LOOKUP_KIND) == KIND_INDEX;
    uintptr_t rows = block;
    rr::Found f;
    {
        std::lock_guard<std::mutex> g(lock);
        const rr::Shadow *s = shadows.find(block);
        uint64_t rows_in = limit;
        if (s && s->count >= count) {
            rows = reinterpret_cast<uintptr_t>(s->rows.data());
            rows_in = count;
        }
        f = rr::find(reinterpret_cast<const uint8_t *>(rows), count, rows_in, uint8_t(c.rsi), uint16_t(c.rax), index_only);
    }
    *reinterpret_cast<uint32_t *>(c.rsp + LOOKUP_SPILL) = uint32_t(c.rbp);
    c.r12 = uint32_t(f.value);
    c.rcx = count;
    c.rdx = f.at * rr::ROW;
    c.r8 = rows + c.rdx + 2;
    c.rip = image_base() + LOOKUP_DONE_RVA;
}

uintptr_t save_rows_base() { return reinterpret_cast<uintptr_t>(save_rows.data()) - HISTORY_BLOCKS; }

void save_block_rows(safetyhook::Context &c)
{
    save_redirected = false;
    const uint64_t count = c.r15;
    if (count <= limit)
        return;
    const uintptr_t block = c.rdi;
    size_t n;
    {
        std::lock_guard<std::mutex> g(lock);
        n = rr::view(reinterpret_cast<const uint8_t *>(block), count, shadows.find(block), limit, save_rows.data());
    }
    if (n < count)
        note_lost(count, n);
    c.r15 = n;
    if (n <= limit)
        return;
    save_object = c.rsi;
    save_redirected = true;
    c.rsi = save_rows_base();
}

void save_next_block(safetyhook::Context &c)
{
    if (!save_redirected)
        return;
    save_redirected = false;
    if (c.rsi == save_rows_base())
        c.rsi = save_object;
}

void send(safetyhook::Context &c)
{
    const uintptr_t blocks = c.rcx + SEND_BLOCKS;
    for (uint64_t k = 0; k < HISTORY_RACES; k++) {
        const uint64_t count = count_of(blocks + k * HISTORY_BLOCK);
        if (count > limit && !send_met.exchange(true))
            swofty::log("[cap] %s: the network writer reads race block %llu holding %llu rows, past the block's %zu "
                        "(logged once)",
                        NAME, (unsigned long long)k, (unsigned long long)count, limit);
    }
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_RESULT_ROWS"))
        return;
    char test[8] = {};
    if (GetEnvironmentVariableA("SWOFTY_CAP_RESULT_ROWS_TEST", test, sizeof test) > 0) {
        size_t n = 0;
        for (const char *p = test; *p >= '0' && *p <= '9' && n < rr::STOCK_ROWS; p++)
            n = n * 10 + size_t(*p - '0');
        if (n >= 1 && n < rr::STOCK_ROWS)
            limit = n;
    }
    const exact_attach::ExactBytes checks[] = {{APPEND_COUNT_RVA, APPEND_COUNT}, {APPEND_NEXT_RVA, APPEND_NEXT},
                                               {STORED_DONE_RVA, STORED_DONE},   {TABLE_COUNT_RVA, TABLE_COUNT},
                                               {TABLE_WALK_RVA, TABLE_WALK},     {BEST_COUNT_RVA, BEST_COUNT},
                                               {LOOKUP_DONE_RVA, LOOKUP_DONE},   {LOAD_DONE_RVA, LOAD_DONE},
                                               {READ_COUNT_RVA, READ_COUNT},     {READ_NEXT_RVA, READ_NEXT}};
    const exact_attach::ExactHook hooks[] = {{{APPEND_RVA, APPEND}, append},
                                             {{STORED_COPY_RVA, STORED_COPY}, stored_copy},
                                             {{TABLE_COPY_RVA, TABLE_COPY}, table_copy},
                                             {{TABLE_END_RVA, TABLE_END}, table_end},
                                             {{BEST_COPY_RVA, BEST_COPY}, best_copy},
                                             {{LOOKUP_RVA, LOOKUP}, lookup},
                                             {{SAVE_ROWS_RVA, SAVE_ROWS}, save_block_rows},
                                             {{SAVE_NEXT_RVA, SAVE_NEXT}, save_next_block},
                                             {{LOAD_ROW_RVA, LOAD_ROW}, load_row},
                                             {{READ_ROW_RVA, READ_ROW}, read_row},
                                             {{SEND_RVA, SEND}, send}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam session result rows"))
        return;
    most.store(limit, std::memory_order_relaxed);
    active.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: result blocks hold up to %u rows, the rows from %zu in the core%s", NAME, cap::VEHICLES,
                limit, limit < rr::STOCK_ROWS ? " (test)" : "");
}

} // namespace result_rows_attach
