// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The broadcast grid rundown's view model keeps its driver card rows in a vector of 0x158-byte rows at +0x318: one row
// before the cards and one per card node of the UI layout (the setup's loop at 0x1415ad344 binds 26 named cards), so
// a stock grid fills it. Game_UI_BroadcastGridRundownViewModel_Setup (0x1415acf20) then walks the session's cars and
// takes row index + 1 for each car's index; it checks the index against the row count but not the + 1, so a car past
// the cards reads the row after the vector's end and calls through it. The hook sits on the row index and skips a car
// whose row is past the end, so the rundown omits the cars past its cards until the UI has a card per car.
//
// Game_GridRundown_AnimatePole (0x1415abf60, from slot 10's messages) animates the pair of cards at pair p = [+0x42c]:
// it walks rows 0..2p-1 and reads rows 2p+1 and 2p+2 with no bound. Slot 12 (0x1415aea00) advances p while the
// session's car count is above 2p+2, so 27 cars or more take p to 13 and the reads past the end. The second hook,
// after the prologue, sends a pair whose second row is past the end straight to the epilogue (nothing is built yet).
//
// SWOFTY_CAP_BROADCAST_RUNDOWN_CLAMP=1 turns it on (off by default), and so does SWOFTY_CAP_BROADCAST_RUNDOWN_CARDS=1:
// with a row per car the checks skip nothing, and they still skip a car or pair past the rows.
namespace broadcast_rundown_clamp_attach {

constexpr const char *NAME = "broadcast grid rundown clamp";
constexpr uint64_t ROWS = 0x318;
constexpr uint64_t ROW_SIZE = 0x158;

constexpr uint8_t ROW_INDEX[] = {0xff, 0xc0, 0x48, 0x69, 0xe8, 0x58, 0x01, 0x00, 0x00};
constexpr uint8_t ROWS_LOAD[] = {0x4c, 0x8b, 0xae, 0x18, 0x03, 0x00, 0x00, 0x48, 0x8b, 0x8e, 0x20, 0x03, 0x00, 0x00};
constexpr uint8_t NEXT_CAR[] = {0x49, 0x83, 0xc6, 0x08};
constexpr uintptr_t ROW_INDEX_RVA = 0x15ad904;
constexpr uintptr_t ROWS_LOAD_RVA = 0x15ad8e6;
constexpr uintptr_t NEXT_CAR_RVA = 0x15ad8bc;

constexpr uint64_t PAIR = 0x42c;
constexpr uint8_t POLE_PAIR[] = {0x44, 0x8b, 0xb9, 0x2c, 0x04, 0x00, 0x00};
constexpr uint8_t POLE_EPILOGUE[] = {0xc5, 0xf8, 0x28, 0xb4, 0x24, 0x80, 0x00, 0x00,
                                     0x00, 0x48, 0x81, 0xc4, 0x98, 0x00, 0x00, 0x00};
constexpr uintptr_t POLE_PAIR_RVA = 0x15abf7f;
constexpr uintptr_t POLE_EPILOGUE_RVA = 0x15ac720;

std::atomic<bool> reported{}, pole_reported{};

uint64_t rows_of(uintptr_t vm)
{
    const auto first = *reinterpret_cast<const uintptr_t *>(vm + ROWS);
    const auto end = *reinterpret_cast<const uintptr_t *>(vm + ROWS + 8);
    return end > first ? (end - first) / ROW_SIZE : 0;
}

void row_index(safetyhook::Context &c)
{
    const uint64_t rows = rows_of(c.rsi);
    const uint64_t index = uint32_t(c.rax);
    if (index + 1 < rows)
        return;
    c.rip = image_base() + NEXT_CAR_RVA;
    if (!reported.exchange(true))
        swofty::log("[cap] %s: left car index %llu out of the grid rundown (%llu rows; logged once)", NAME,
                    (unsigned long long)index, (unsigned long long)rows);
}

void pole_pair(safetyhook::Context &c)
{
    const uint64_t rows = rows_of(c.rcx);
    const uint64_t pair = *reinterpret_cast<const uint32_t *>(c.rcx + PAIR);
    if (2 * pair + 2 < rows)
        return;
    c.rip = image_base() + POLE_EPILOGUE_RVA;
    if (!pole_reported.exchange(true))
        swofty::log("[cap] %s: left pair %llu out of the pole animation (%llu rows; logged once)", NAME, (unsigned long long)pair,
                    (unsigned long long)rows);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_BROADCAST_RUNDOWN_CLAMP") &&
        !exact_attach::switched_on("SWOFTY_CAP_BROADCAST_RUNDOWN_CARDS"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {ROWS_LOAD_RVA, ROWS_LOAD}, {NEXT_CAR_RVA, NEXT_CAR}, {POLE_EPILOGUE_RVA, POLE_EPILOGUE}};
    const exact_attach::ExactHook hooks[] = {{{ROW_INDEX_RVA, ROW_INDEX}, row_index}, {{POLE_PAIR_RVA, POLE_PAIR}, pole_pair}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam broadcast grid rundown row"))
        return;
    swofty::log("[cap] %s attached: the rundown skips cars and pole pairs whose row is past its cards", NAME);
}

} // namespace broadcast_rundown_clamp_attach
