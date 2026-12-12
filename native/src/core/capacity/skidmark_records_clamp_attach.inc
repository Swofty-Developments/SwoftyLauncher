// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Render_Skidmarks_Update (0x144722010) keeps a record of 0xb10 bytes per car in the block at [this+0x41a0], which
// holds 32 records (Render_Skidmarks_Init clears 0x16200 bytes, and the update's own clear loop stops there). Its car
// loop runs to the live vehicle count times 0xb10 and writes +0xb00 and +0xb04 of each car's record, so with 32 cars
// and the safety car car 32 writes past the block (lane ai's census, build/ai/out/rank2.tsv). The hook on the loop's
// end keeps it at 32 records, so the cars from 32 on lay no skidmarks until a plan grows the block.
//
// SWOFTY_CAP_SKIDMARK_RECORDS_CLAMP=1 turns it on (off by default). When the skidmark records plan applied
// (plans_skidmark_records.cpp, SWOFTY_CAP_SKIDMARK_RECORDS=1) the block holds 64 records and the clamp stands down.
namespace skidmark_records_clamp_attach {

constexpr const char *NAME = "skidmark records clamp";
constexpr uint64_t RECORDS = 32;

constexpr uint8_t LOOP_END[] = {0x4c, 0x69, 0xf0, 0x10, 0x0b, 0x00, 0x00};
constexpr uint8_t RECORD_READ[] = {0x48, 0x8b, 0x86, 0xa0, 0x41, 0x00, 0x00};
constexpr uint8_t RECORD_STATE[] = {0x42, 0xc7, 0x84, 0x20, 0x00, 0x0b, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00};
constexpr uint8_t RECORD_NEXT[] = {0x49, 0x81, 0xc4, 0x10, 0x0b, 0x00, 0x00};
constexpr uint8_t CLEAR_END[] = {0x48, 0x81, 0xc7, 0x10, 0x0b, 0x00, 0x00, 0x48, 0x81, 0xff, 0x00, 0x62, 0x01, 0x00};
constexpr uintptr_t LOOP_END_RVA = 0x4722390;
constexpr uintptr_t RECORD_READ_RVA = 0x47223c0;
constexpr uintptr_t RECORD_STATE_RVA = 0x47223c7;
constexpr uintptr_t RECORD_NEXT_RVA = 0x47223f7;
constexpr uintptr_t CLEAR_END_RVA = 0x47222cf;

std::atomic<bool> said{};

void loop_end(safetyhook::Context &c)
{
    if (c.rax <= RECORDS)
        return;
    if (!said.exchange(true))
        swofty::log("[cap] %s: %llu cars, the skidmark block holds %llu records; the cars from %llu lay none (logged once)", NAME,
                    (unsigned long long)c.rax, (unsigned long long)RECORDS, (unsigned long long)RECORDS);
    c.rax = RECORDS;
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_SKIDMARK_RECORDS_CLAMP"))
        return;
    if (cap::applied(cap::skidmark_records::plan)) {
        swofty::log("[cap] %s stands down: the skidmark records plan holds %u records", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{RECORD_READ_RVA, RECORD_READ},
                                               {RECORD_STATE_RVA, RECORD_STATE},
                                               {RECORD_NEXT_RVA, RECORD_NEXT},
                                               {CLEAR_END_RVA, CLEAR_END}};
    const exact_attach::ExactHook hooks[] = {{{LOOP_END_RVA, LOOP_END}, loop_end}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam skidmark car loop"))
        return;
    swofty::log("[cap] %s attached: the car loop stops at %llu records", NAME, (unsigned long long)RECORDS);
}

} // namespace skidmark_records_clamp_attach
