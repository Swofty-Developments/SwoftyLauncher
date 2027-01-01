// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The vehicle ghost system's update (vtable slot 25, 0x142f20060) sorts the session's vehicles into two lists on its
// stack, each 27 pointers with the count right after (rsp+0x20 counted at +0xf8, rsp+0x100 counted at +0x1d8), and
// pushes with no bound. The 28th push in a list writes a vehicle pointer over that list's count, and the next push
// writes far past the frame. The hooks sit on the two pushes and, once a list holds 27, skip the push and its count
// increment, so the cars past the 27th in a list are left out of that pass; they belong to a later port of the update
// with lists of 64.
//
// SWOFTY_CAP_GHOST_LIST_CLAMP=1 turns it on (off by default). When the ghost lists hooks attached
// (ghost_lists_attach.inc, SWOFTY_CAP_GHOST_LISTS=1) the lists hold 64 cars and the clamp stands down.
namespace ghost_list_clamp_attach {

constexpr const char *NAME = "vehicle ghost list clamp";
constexpr uint64_t ENTRIES = 27;

constexpr uint8_t PUSH_FIRST[] = {0x4c, 0x89, 0x74, 0xfc, 0x20};
constexpr uint8_t PUSH_SECOND[] = {0x4c, 0x89, 0xb4, 0xdc, 0x00, 0x01, 0x00, 0x00};
constexpr uint8_t AFTER_FIRST[] = {0x45, 0x84, 0xc0};
constexpr uint8_t AFTER_SECOND[] = {0xe9, 0xf8, 0xfe, 0xff, 0xff};
constexpr uintptr_t PUSH_FIRST_RVA = 0x2f201b7;
constexpr uintptr_t PUSH_SECOND_RVA = 0x2f201d8;
constexpr uintptr_t AFTER_FIRST_RVA = 0x2f201cf;
constexpr uintptr_t AFTER_SECOND_RVA = 0x2f201f3;

std::array<std::atomic<bool>, 2> reported{};

void say(size_t list)
{
    if (!reported[list].exchange(true))
        swofty::log("[cap] %s: list %zu of the ghost update is full at %llu cars; the cars past it are left out", NAME, list,
                    (unsigned long long)ENTRIES);
}

void push_first(safetyhook::Context &c)
{
    if (c.rdi < ENTRIES)
        return;
    c.rip = image_base() + AFTER_FIRST_RVA;
    say(0);
}

void push_second(safetyhook::Context &c)
{
    if (c.rbx < ENTRIES)
        return;
    c.rip = image_base() + AFTER_SECOND_RVA;
    say(1);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_GHOST_LIST_CLAMP"))
        return;
    if (ghost_lists_attach::active.load(std::memory_order_acquire)) {
        swofty::log("[cap] %s stands down: the ghost lists hooks hold %u cars per list", NAME, cap::VEHICLES);
        return;
    }
    const exact_attach::ExactBytes checks[] = {{AFTER_FIRST_RVA, AFTER_FIRST}, {AFTER_SECOND_RVA, AFTER_SECOND}};
    const exact_attach::ExactHook hooks[] = {{{PUSH_FIRST_RVA, PUSH_FIRST}, push_first},
                                             {{PUSH_SECOND_RVA, PUSH_SECOND}, push_second}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam vehicle ghost update list push"))
        return;
    swofty::log("[cap] %s attached: the ghost update's two lists stop at %llu cars", NAME, (unsigned long long)ENTRIES);
}

} // namespace ghost_list_clamp_attach
