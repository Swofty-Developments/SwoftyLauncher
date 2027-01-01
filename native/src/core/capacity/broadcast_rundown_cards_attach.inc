// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Broadcast grid rundown cards (broadcast_rundown_cards_logic.hpp): the setup's driver row loop (Steam 0x1415ad344,
// `cmp r13, 0x1a; je`) makes 26 rows into a vector that grows as it is pushed, each named "driver_%d" into a 12-byte
// buffer and created with get-or-create, so a row past 26 is made the way the stock rows are. The hook runs the loop
// to a row per car of the session's car list (+0x3f8, the list slot 12 counts), rounded up to a whole pole pair. The
// rundown clamp (broadcast_rundown_clamp_attach.inc) stays attached with it: its checks read the live row count, so
// they skip nothing while the rows cover the cars, and still skip a car or pair whose row is missing.
//
// SWOFTY_CAP_BROADCAST_RUNDOWN_CARDS=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace broadcast_rundown_cards_attach {

namespace rc = cap::broadcast_rundown_cards;

constexpr const char *NAME = "broadcast grid rundown cards";

constexpr uint8_t LOOP[] = {0x49, 0x83, 0xfd, 0x1a, 0x0f, 0x84, 0xd6, 0x03, 0x00, 0x00};
constexpr uint8_t LOOP_BODY[] = {0xba, 0x0c, 0x00, 0x00, 0x00};
constexpr uint8_t LOOP_DONE[] = {0x48, 0x8b, 0x86, 0xf8, 0x02, 0x00, 0x00};
constexpr uint8_t CAR_LIST[] = {0x48, 0x8b, 0x86, 0xf8, 0x03, 0x00, 0x00, 0x4c, 0x8b, 0xb0, 0x08,
                                0x01, 0x00, 0x00, 0x48, 0x8b, 0x90, 0x10, 0x01, 0x00, 0x00};
constexpr uintptr_t LOOP_RVA = 0x15ad344, LOOP_BODY_RVA = 0x15ad34e, LOOP_DONE_RVA = 0x15ad724, CAR_LIST_RVA = 0x15ad83b;

constexpr uint64_t SESSION = 0x3f8;
constexpr uint64_t CARS_BEGIN = 0x108;
constexpr uint64_t CARS_END = 0x110;

std::atomic<bool> reported{};

size_t cars_of(uintptr_t vm)
{
    const auto session = *reinterpret_cast<const uintptr_t *>(vm + SESSION);
    if (!session)
        return 0;
    const auto first = *reinterpret_cast<const uintptr_t *>(session + CARS_BEGIN);
    const auto end = *reinterpret_cast<const uintptr_t *>(session + CARS_END);
    return end > first ? (end - first) / sizeof(uintptr_t) : 0;
}

void loop(safetyhook::Context &c)
{
    const size_t cars = cars_of(c.rsi);
    const size_t cards = rc::cards_for(cars);
    c.rip = image_base() + (c.r13 >= cards ? LOOP_DONE_RVA : LOOP_BODY_RVA);
    if (cards > rc::STOCK_CARDS && c.r13 == cards && !reported.exchange(true))
        swofty::log("[cap] %s: %zu driver rows for %zu cars (logged once)", NAME, cards, cars);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_BROADCAST_RUNDOWN_CARDS"))
        return;
    const exact_attach::ExactBytes checks[] = {{LOOP_BODY_RVA, LOOP_BODY}, {LOOP_DONE_RVA, LOOP_DONE}, {CAR_LIST_RVA, CAR_LIST}};
    const exact_attach::ExactHook hooks[] = {{{LOOP_RVA, LOOP}, loop}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam broadcast grid rundown cards"))
        return;
    swofty::log("[cap] %s attached: a driver row per car up to %u, the stock %zu up to %zu cars", NAME, cap::VEHICLES,
                rc::STOCK_CARDS, rc::STOCK_CARDS);
}

} // namespace broadcast_rundown_cards_attach
