// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The session system keeps a table of network results at +0x168: a vector of 0x30-byte entries (vtable 0x1457e4bc0 in
// the KB) that its constructor (Steam 0x142cd9b80) fills with exactly 26 defaults. Game_GameSession_Create (Steam
// 0x142cee9c0, KB name Game_Network_FoundNetresultID) builds one SessionResult row per entrant, sets each to eActive and
// then reads the table by the row's vehicle id with no bound (0x142cf074b: entry = [sys+0x168] + id * 0x30, decoded when
// its byte +0xc is set). From 27 cars the rows of ids 26 and up read past the table's 0x4e0-byte block. Where that heap
// byte is set, Sess_Result_DecodeVehicleResult gives the row the garbage as its status, laps and times, and the game
// clears the byte past the block. The HUD's numCars counts only eActive and eFinished rows, so drive's 28-car run read
// "25 / 27" on the grid (run 20261212-220025-f1). The hook skips the decode for a row whose entry lies past the table's
// end. In an offline session every entry the table holds is a default with +0xc clear, so the skipped rows keep the
// eActive the game gave them, as rows 0 to 25 do.
//
// The network handler (Game_Network_HandleSessionSystemMessage, 0x142ce69da) writes entries by id the same way; it runs
// only online and is left alone.
//
// SWOFTY_CAP_NETRESULT_BOUND=1 turns it on (off by default).
namespace netresult_bound_attach {

constexpr const char *NAME = "session netresult bound";
constexpr uint64_t ENTRY = 0x30;
constexpr uint64_t TABLE = 0x168, TABLE_END = 0x170;

constexpr uint8_t ROW_READ[] = {0x48, 0x8b, 0x96, 0x68, 0x01, 0x00, 0x00};
constexpr uint8_t ROW_TEST[] = {0x4b, 0x8d, 0x1c, 0x64, 0x48, 0xc1, 0xe3, 0x04, 0x80, 0x7c,
                                0x1a, 0x0c, 0x00, 0x0f, 0x84, 0x57, 0xff, 0xff, 0xff};
constexpr uint8_t NEXT_ROW[] = {0x49, 0x83, 0xc5, 0x08};
constexpr uintptr_t ROW_READ_RVA = 0x2cf074b;
constexpr uintptr_t ROW_TEST_RVA = 0x2cf0752;
constexpr uintptr_t NEXT_ROW_RVA = 0x2cf06bc;

std::atomic<bool> said{};

void row_read(safetyhook::Context &c)
{
    const uint64_t begin = *reinterpret_cast<const uint64_t *>(c.rsi + TABLE);
    const uint64_t end = *reinterpret_cast<const uint64_t *>(c.rsi + TABLE_END);
    const uint64_t id = c.r12 & 0xff;
    if (end >= begin && (id + 1) * ENTRY <= end - begin)
        return;
    c.rip = image_base() + NEXT_ROW_RVA;
    if (!said.exchange(true))
        swofty::log("[cap] %s: vehicle %llu has no netresult entry (the table holds %llu); its row keeps eActive (logged "
                    "once)",
                    NAME, (unsigned long long)id, (unsigned long long)((end - begin) / ENTRY));
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_NETRESULT_BOUND"))
        return;
    const exact_attach::ExactBytes checks[] = {{ROW_TEST_RVA, ROW_TEST}, {NEXT_ROW_RVA, NEXT_ROW}};
    const exact_attach::ExactHook hooks[] = {{{ROW_READ_RVA, ROW_READ}, row_read}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam session netresult read"))
        return;
    swofty::log("[cap] %s attached: session rows past the netresult table skip its decode", NAME);
}

} // namespace netresult_bound_attach
