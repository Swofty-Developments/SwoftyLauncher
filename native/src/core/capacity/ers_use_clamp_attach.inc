// Included by relocate.cpp after exact_attach.inc, to share the code-first Steam image and existing relocation-claim ledger.
//
// The ERS use data system keeps two per-car tables inline in its children: 0x30-byte entries from +0x30 with the count
// at +0x540 (vtable 0x1457931e0, builders in slots 8 and 10), and 0x10-byte entries from +0x28 with the count at +0x1d8.
// Each holds 27 entries and its builder sets the count from the vehicle list, (end - begin) / 8 & 0xff, then fills the
// entries up to the count. With 28 cars and the safety car, entry 27 lands on the count and the byte loop index wraps
// forever on session enter. The hooks sit on the count stores and clamp the count to 27, so the cars past 26 get no ERS
// use entry; the entries past 26 belong to a later extension of those children. When the ERS use data plan applied
// (plans_ers_use_data.cpp), the 0x30-byte builders run as ports over extended entries and their thunks no longer reach
// the bodies these hooks sit in, so only the 0x10-byte table's store is clamped. The 0x10-byte table's child (owner
// +0x2e8) has a message handler (Steam 0x1425226b0) that finds a car pair's first car with a walk bounded by the count,
// then its second car (message +0x18) with no bound; a car past the clamped entries walks off the table into the count
// (run 20261212-212350-f1, 66 s after the start). A hook on that second walk looks the car up below the count and
// leaves the message alone when the car has no entry.
//
// SWOFTY_CAP_ERS_USE_CLAMP=1 turns it on (off by default).
namespace ers_use_clamp_attach {

constexpr const char *NAME = "ERS use data count clamp";
constexpr uint32_t ENTRIES = 27;
// The 0x10-byte table's builder (Steam 0x14c9cf560) appends one more entry after its fill, the first of the list at
// +0x1e8 (+0x170 to +0x1c8: entry `count` gets it, then the count goes up by one). Clamped to 27, that append writes
// entry 27, the count and the vehicle list pointer at +0x1e0; clamped to 26 it takes the last entry.
constexpr std::array<uint32_t, 3> LIMIT{ENTRIES, ENTRIES, ENTRIES - 1};

std::array<std::atomic<bool>, 3> reported{};

template <size_t SITE> void clamp_count(safetyhook::Context &c)
{
    const uint32_t count = uint32_t(c.rcx);
    if (count <= LIMIT[SITE])
        return;
    c.rcx = LIMIT[SITE];
    if (!reported[SITE].exchange(true))
        swofty::log("[cap] %s: a vehicle list of %u at site %zu, more than the %u entries the builder may fill; the cars "
                    "past entry %u get no ERS use entry",
                    NAME, count, SITE, LIMIT[SITE], LIMIT[SITE] - 1);
}

constexpr uintptr_t NARROW_ENTRIES = 0x28;
constexpr uintptr_t NARROW_STRIDE = 0x10;
constexpr uintptr_t NARROW_COUNT = 0x1d8;
constexpr uintptr_t PAIR_SECOND_ID = 0x18;
constexpr uintptr_t COMPONENT_VEHICLE = 0x58;
constexpr uintptr_t VEHICLE_ID = 0xe8;
constexpr uintptr_t PAIR_DONE_RVA = 0x2522961;
constexpr uint8_t PAIR_DONE[] = {0x31, 0xc0, 0xc5, 0xf8, 0x28, 0x74, 0x24, 0x30};
constexpr uintptr_t PAIR_FIRST_COUNT_RVA = 0x25226c7;
constexpr uint8_t PAIR_FIRST_COUNT[] = {0x44, 0x8b, 0x81, 0xd8, 0x01, 0x00, 0x00};
constexpr uintptr_t PAIR_SECOND_WALK_RVA = 0x2522750;
constexpr uint8_t PAIR_SECOND_WALK[] = {0x49, 0xff, 0xc0, 0x4c, 0x8b, 0x1e, 0x4d, 0x8b, 0x5b, 0x58};

std::atomic<bool> said_pair{};

void pair_second(safetyhook::Context &c)
{
    const uint8_t id = *reinterpret_cast<const uint8_t *>(c.rdx + PAIR_SECOND_ID);
    const uint32_t count = std::min(*reinterpret_cast<const uint32_t *>(c.rcx + NARROW_COUNT), ENTRIES);
    for (uint32_t i = 0; i < count; ++i) {
        const uintptr_t component = *reinterpret_cast<const uintptr_t *>(c.rcx + NARROW_ENTRIES + i * NARROW_STRIDE);
        const uintptr_t vehicle = *reinterpret_cast<const uintptr_t *>(component + COMPONENT_VEHICLE);
        if (*reinterpret_cast<const uint8_t *>(vehicle + VEHICLE_ID) == id)
            return;
    }
    c.rip = image_base() + PAIR_DONE_RVA;
    if (!said_pair.exchange(true))
        swofty::log("[cap] %s: left a car pair message for vehicle %u alone, it has no entry among the %u (logged once)", NAME,
                    unsigned(id), count);
}

constexpr uint8_t STORE_WIDE[] = {0x89, 0x8e, 0x40, 0x05, 0x00, 0x00};
constexpr uint8_t STORE_NARROW[] = {0x89, 0x8e, 0xd8, 0x01, 0x00, 0x00};
constexpr uint8_t PAIR_SECOND_READ[] = {0x44, 0x0f, 0xb6, 0x52, 0x18};
struct Site {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
    safetyhook::MidHookFn callback;
    bool grown_by_plan;
};
constexpr std::array<Site, 4> SITES{{
    {0xcc2685f, STORE_WIDE, clamp_count<0>, true},
    {0xcc283ff, STORE_WIDE, clamp_count<1>, true},
    {0xc9cf5d2, STORE_NARROW, clamp_count<2>, false},
    {0x2522724, PAIR_SECOND_READ, pair_second, false},
}};

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_ERS_USE_CLAMP"))
        return;
    const bool grown = cap::applied(cap::ers_use_data::plan);
    std::array<exact_attach::ExactHook, SITES.size()> hooks{};
    size_t n = 0;
    for (const Site &site : SITES)
        if (!grown || !site.grown_by_plan)
            hooks[n++] = {{site.rva, site.bytes}, site.callback};
    const exact_attach::ExactBytes checks[] = {
        {PAIR_DONE_RVA, PAIR_DONE}, {PAIR_FIRST_COUNT_RVA, PAIR_FIRST_COUNT}, {PAIR_SECOND_WALK_RVA, PAIR_SECOND_WALK}};
    if (!exact_attach::attach(NAME, checks, std::span(hooks.data(), n), "exact Steam ERS use count store"))
        return;
    if (grown)
        swofty::log("[cap] %s attached: the ERS use data plan extends the 0x30-byte tables, so only the 0x10-byte "
                    "table's builder keeps its fill at 26 and its append at 27, and its pair handler skips cars without an entry",
                    NAME);
    else
        swofty::log("[cap] %s attached: the 0x30-byte tables' builders keep their counts at 27, the 0x10-byte table's "
                    "its fill at 26 and its append at 27, and its pair handler skips cars without an entry",
                    NAME);
}

} // namespace ers_use_clamp_attach
