// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// The vehicle ghost system's update (vtable slot 25, 0x142f20060) sorts the session's vehicles into two lists on its
// stack, each 27 pointers with the count right after (rsp+0x20 counted at +0xf8, rsp+0x100 counted at +0x1d8), and
// pushes with no bound. The 28th push in a list writes a vehicle pointer over that list's count, and the next push
// writes far past the frame. The hooks sit on the two pushes and, once a list holds 27, skip the push and its count
// increment, so the cars past the 27th in a list are left out of that pass; they belong to a later port of the update
// with lists of 64.
//
// SWOFTY_CAP_GHOST_LIST_CLAMP=1 turns it on (off by default).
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
        swofty::log("[cap] %s: list %zu of the ghost update is full at %llu; the cars past the %lluth are left out of it",
                    NAME, list, (unsigned long long)ENTRIES, (unsigned long long)ENTRIES);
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

struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn callback;
};

void install()
{
    char enabled[2]{};
    if (GetEnvironmentVariableA("SWOFTY_CAP_GHOST_LIST_CLAMP", enabled, sizeof enabled) != 1 || enabled[0] != '1')
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    const auto same = [](uintptr_t rva, std::span<const uint8_t> bytes) {
        const uintptr_t at = image_base() + rva;
        return swofty::mem::readable(at, bytes.size()) &&
               !std::memcmp(reinterpret_cast<const void *>(at), bytes.data(), bytes.size());
    };
    if (!same(AFTER_FIRST_RVA, AFTER_FIRST) || !same(AFTER_SECOND_RVA, AFTER_SECOND)) {
        swofty::log("[cap] %s refused: the code after the pushes differs", NAME);
        return;
    }
    const std::array<Site, 2> sites{{{PUSH_FIRST_RVA, PUSH_FIRST, push_first}, {PUSH_SECOND_RVA, PUSH_SECOND, push_second}}};
    std::array<cap::hooked::Extent, 2> extents{};
    for (size_t i = 0; i < sites.size(); ++i) {
        extents[i] = {image_base() + sites[i].rva, static_cast<uint32_t>(sites[i].bytes.size()), 0};
        size_t a = 0, b = 0;
        if (!same(sites[i].rva, sites[i].bytes) ||
            cap::hooked::overlap(std::span(extents).subspan(i, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: site 0x%llx differs or is claimed", NAME, (unsigned long long)extents[i].at);
            return;
        }
    }
    std::array<safetyhook::MidHook, 2> staged;
    for (size_t i = 0; i < sites.size(); ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), sites[i].callback,
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != sites[i].bytes.size()) {
            swofty::log("[cap] %s refused: hook window differs at 0x%llx", NAME, (unsigned long long)extents[i].at);
            return;
        }
        staged[i] = std::move(*hook);
    }
    bool enabled_all = true;
    for (auto &hook : staged)
        if (!hook.enable()) {
            enabled_all = false;
            break;
        }
    if (!enabled_all) {
        for (auto &hook : staged)
            (void)hook.disable();
        // A worker can still be in a disabled hook's trampoline.
        for (auto &hook : staged)
            held_ready().push_back(std::move(hook));
        swofty::log("[cap] %s refused: both hooks must enable", NAME);
        return;
    }
    for (size_t i = 0; i < sites.size(); ++i) {
        claims().add(NAME, "exact Steam vehicle ghost update list push", extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    swofty::log("[cap] %s attached: the ghost update's two lists stop at %llu cars", NAME, (unsigned long long)ENTRIES);
}

} // namespace ghost_list_clamp_attach
