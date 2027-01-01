// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Game_GarageCrewModule holds 32 GarageCrewInstance pointers at [this + 0x68..+0x167] (0x14038ceab: cmp r15, 0x20)
// and subscribes thunk 0x14038ccc0 (-> .trace 0x147c07730) to the message bus with context = this + 0x68 (0x14038d6a5).
// The callback loads r8d = byte [rdx + 0x10] (vehicle id) and reads rdi = [rcx + r8*8] with no bound, so a message for
// vehicle id >= 32 reads past the 32-slot array into non-null module fields and faults at [rdi + 0xa8].
//
// The inline hook on thunk 0x14038ccc0 substitutes a zeroed 256-slot pointer array for rcx when vehicle id >= 32 so the
// protected body reads rdi = 0 and takes its stock null branch to 0x147c0780b untouched. Two mid hooks in
// Game_GarageCrewModule_SpawnGarageCrew (0x14038966e and 0x1403899c5) also guard [module + id*8 + 0x68] for id >= 32.
//
// SWOFTY_CAP_GARAGE_CREW_SLOTS_CLAMP=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace garage_crew_slots_clamp_attach {

constexpr const char *NAME = "garage crew slots clamp";
constexpr const char *ENV = "SWOFTY_CAP_GARAGE_CREW_SLOTS_CLAMP";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_GARAGE_CREW_SLOTS_CLAMP"));

constexpr size_t STOCK_SLOTS = 32;
constexpr uintptr_t MSG_THUNK_RVA = 0x38ccc0;
constexpr uintptr_t MSG_BODY_CHECK_RVA = 0x7c07739;
constexpr uintptr_t SPAWN_READ_RVA = 0x38966e;
constexpr uintptr_t SPAWN_STORE_RVA = 0x3899c5;

constexpr uint8_t MSG_THUNK[] = {0xe9, 0x6b, 0xaa, 0x87, 0x07};
constexpr uint8_t MSG_BODY_CHECK[] = {0x44, 0x0f, 0xb6, 0x42, 0x10, 0x4a, 0x8b, 0x3c, 0xc1,
                                      0x48, 0x85, 0xff, 0x0f, 0x84, 0xc0, 0x00, 0x00, 0x00};
constexpr uint8_t SPAWN_READ[] = {0x48, 0x8b, 0x74, 0xc1, 0x68};
constexpr uint8_t SPAWN_STORE[] = {0x48, 0x89, 0x6c, 0xc8, 0x68};

const std::array<uintptr_t, 256> ZERO_SLOTS{};
safetyhook::InlineHook *msg_hook = nullptr;
std::atomic<bool> said_msg{};
std::atomic<bool> said_spawn{};

uint64_t on_message(uintptr_t slots, uintptr_t msg)
{
    uint8_t id = 0;
    if (swofty::mem::read(msg + 0x10, id) && id >= STOCK_SLOTS) {
        if (!said_msg.exchange(true))
            swofty::log("[cap] %s: vehicle %u message routed to null crew slot past the 32-slot array (logged once)", NAME,
                        unsigned(id));
        slots = reinterpret_cast<uintptr_t>(ZERO_SLOTS.data());
    }
    return msg_hook->call<uint64_t>(slots, msg);
}

void on_spawn_read(safetyhook::Context &c)
{
    if (c.rax < STOCK_SLOTS)
        c.rsi = *reinterpret_cast<const uintptr_t *>(c.rcx + c.rax * sizeof(uintptr_t) + 0x68u);
    else
        c.rsi = 0;
    c.rip = image_base() + SPAWN_READ_RVA + sizeof SPAWN_READ;
}

void on_spawn_store(safetyhook::Context &c)
{
    if (c.rcx < STOCK_SLOTS)
        *reinterpret_cast<uintptr_t *>(c.rax + c.rcx * sizeof(uintptr_t) + 0x68u) = c.rbp;
    else if (!said_spawn.exchange(true))
        swofty::log("[cap] %s: skipped storing garage crew instance for vehicle %llu past slot 31 (logged once)", NAME,
                    (unsigned long long)c.rcx);
    c.rip = image_base() + SPAWN_STORE_RVA + sizeof SPAWN_STORE;
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    const exact_attach::ExactBytes checks[] = {
        {MSG_THUNK_RVA, MSG_THUNK},
        {MSG_BODY_CHECK_RVA, MSG_BODY_CHECK},
    };
    for (const auto &b : checks)
        if (runtime::build_exe_sha() != cap::placement::STEAM_SHA || !exact_attach::matches(b)) {
            swofty::log("[cap] %s refused: exact Steam image check failed at 0x%llx", NAME,
                        (unsigned long long)(image_base() + b.rva));
            return;
        }
    const cap::hooked::Extent thunk_extent{image_base() + MSG_THUNK_RVA, sizeof MSG_THUNK, 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&thunk_extent, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: thunk 0x%llx is already claimed", NAME, (unsigned long long)thunk_extent.at);
        return;
    }
    const exact_attach::ExactHook mid_hooks[] = {
        {{SPAWN_READ_RVA, SPAWN_READ}, on_spawn_read},
        {{SPAWN_STORE_RVA, SPAWN_STORE}, on_spawn_store},
    };
    if (!exact_attach::attach(NAME, checks, mid_hooks, "exact Steam garage crew 32-slot guard"))
        return;
    void *const target = reinterpret_cast<void *>(thunk_extent.at);
    auto hook = safetyhook::InlineHook::create(target, reinterpret_cast<void *>(&on_message));
    if (!hook) {
        swofty::log("[cap] %s refused: detour at 0x%llx failed", NAME, (unsigned long long)thunk_extent.at);
        return;
    }
    msg_hook = new safetyhook::InlineHook(std::move(*hook));
    claims().add(NAME, "exact Steam garage crew message thunk", thunk_extent);
    swofty::log("[cap] %s attached: Game_GarageCrewModule clamps vehicle IDs >= %zu away from its 32-slot crew table", NAME,
                STOCK_SLOTS);
}

} // namespace garage_crew_slots_clamp_attach
