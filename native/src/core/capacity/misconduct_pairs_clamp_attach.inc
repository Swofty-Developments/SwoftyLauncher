// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The misconduct object keeps a 27 x 27 float matrix of car pairs at +0x94 (row stride 27 floats), right before its
// batch size (+0xbf8) and batch start (+0xbfc). Sess_Misconduct_UpdateTick (0x1435b5ae0) fills a batch of rows below 26
// and, for each row, every column up to the session's vehicle count, so past 27 vehicles the last row's columns write
// over the batch fields and the next tick walks rows of a garbage start (a null vehicle at +0x242). The same tick reads
// the matrix at [id_a * 27 + id_b] for car pairs (0x1435b641e). Its batch advance (0x1435b5e2c) wraps the start at the
// vehicle count, so past 27 vehicles the start reaches 27, `26 - start` underflows into a runaway row count and the rows
// past 26 write beyond the matrix. The hooks stop a row's columns at 27, wrap the batch start to 0 once it reaches 26,
// and treat a pair with an id from 27 on as no pair, so the cars past 26 stay out of the pair checks until a plan grows
// the matrix.
//
// SWOFTY_CAP_MISCONDUCT_CLAMP=1 turns it on (off by default). When the misconduct pair matrix plan applied
// (plans_misconduct_pairs.cpp, SWOFTY_CAP_MISCONDUCT_PAIRS=1) the matrix holds 64 cars and the clamp stands down.
namespace misconduct_pairs_clamp_attach {

constexpr const char *NAME = "misconduct pair clamp";
constexpr uint64_t SLOTS = 27;
constexpr uint64_t VEHICLE_ID = 0x38;
constexpr uint64_t ROW_LIMIT = 26;

constexpr uint8_t COLUMN[] = {0x41, 0x80, 0xfd, 0xff, 0x74, 0xe6};
constexpr uint8_t ROW_DONE[] = {0x41, 0xfe, 0xc6};
constexpr uint8_t PAIR_READ[] = {0x41, 0x0f, 0xb6, 0x4d, 0x38};
constexpr uint8_t PAIR_SECOND[] = {0x0f, 0xb6, 0x53, 0x38};
constexpr uint8_t PAIR_NEXT[] = {0x49, 0x83, 0xc4, 0x30};
constexpr uint8_t BATCH_ADVANCE[] = {0x41, 0x01, 0xd0, 0x31, 0xd2, 0x41, 0x39, 0xf8, 0x41, 0x0f, 0x42, 0xd0};
constexpr uint8_t BATCH_STORE[] = {0x41, 0x89, 0x93, 0xfc, 0x0b, 0x00, 0x00};
constexpr uintptr_t COLUMN_RVA = 0x35b5d03;
constexpr uintptr_t ROW_DONE_RVA = 0x35b5c00;
constexpr uintptr_t PAIR_READ_RVA = 0x35b640a;
constexpr uintptr_t PAIR_SECOND_RVA = 0x35b6417;
constexpr uintptr_t PAIR_NEXT_RVA = 0x35b6350;
constexpr uintptr_t BATCH_ADVANCE_RVA = 0x35b5e2c;
constexpr uintptr_t BATCH_STORE_RVA = 0x35b5e38;

std::atomic<bool> said_column{}, said_pair{}, said_batch{};

uint64_t id_of(uintptr_t vehicle) { return *reinterpret_cast<const uint8_t *>(vehicle + VEHICLE_ID); }

void column(safetyhook::Context &c)
{
    const uint64_t col = c.r13 & 0xff;
    if (col < SLOTS)
        return;
    c.rip = image_base() + ROW_DONE_RVA;
    if (!said_column.exchange(true))
        swofty::log("[cap] %s: a pair row stops at column %llu (the matrix holds %llu cars; logged once)", NAME,
                    (unsigned long long)col, (unsigned long long)SLOTS);
}

void batch_store(safetyhook::Context &c)
{
    const uint64_t start = c.rdx & 0xffffffff;
    if (start < ROW_LIMIT)
        return;
    c.rdx = 0;
    if (!said_batch.exchange(true))
        swofty::log("[cap] %s: wrapped the batch start %llu to 0 (the matrix fills rows below %llu; logged once)", NAME,
                    (unsigned long long)start, (unsigned long long)ROW_LIMIT);
}

void pair_read(safetyhook::Context &c)
{
    const uint64_t a = id_of(c.r13), b = id_of(c.rbx);
    if (a < SLOTS && b < SLOTS)
        return;
    c.rip = image_base() + PAIR_NEXT_RVA;
    if (!said_pair.exchange(true))
        swofty::log("[cap] %s: left the pair of vehicles %llu and %llu out of the misconduct checks (logged once)", NAME,
                    (unsigned long long)a, (unsigned long long)b);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_MISCONDUCT_CLAMP"))
        return;
    if (cap::applied(cap::misconduct_pairs::plan)) {
        swofty::log("[cap] %s stands down: the misconduct pair matrix plan holds %u cars", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{ROW_DONE_RVA, ROW_DONE},
                                               {PAIR_SECOND_RVA, PAIR_SECOND},
                                               {PAIR_NEXT_RVA, PAIR_NEXT},
                                               {BATCH_ADVANCE_RVA, BATCH_ADVANCE}};
    const exact_attach::ExactHook hooks[] = {{{COLUMN_RVA, COLUMN}, column},
                                             {{BATCH_STORE_RVA, BATCH_STORE}, batch_store},
                                             {{PAIR_READ_RVA, PAIR_READ}, pair_read}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam misconduct pair matrix"))
        return;
    swofty::log("[cap] %s attached: the pair matrix keeps the cars below %llu and the batch start below %llu", NAME,
                (unsigned long long)SLOTS, (unsigned long long)ROW_LIMIT);
}

} // namespace misconduct_pairs_clamp_attach
