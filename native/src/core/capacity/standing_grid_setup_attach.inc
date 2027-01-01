// Included by relocate.cpp after placement_attach.inc to share the placement owner and admission state.
//
// Game_GridSetup_SetupStartingGrid (0x1412107a0) builds and sorts up to 64 entrant entries in its 0x600-byte stack buffer
// (0x18 bytes per entrant, count at +0x600), then calls thunk 0x1412105b0 (-> .trace 0x14a3b4bb0) with r8 = placement + 0x988
// to write each entrant's vehicle ID into the grid-owner table. The protected writer drops grid positions >= 32
// (0x14a3b4d36: cmp r13d, 0x1f; ja), leaving the enlarged placement owner's high owner tail (+0xae0 + 32..63) at 0xff so
// PlaceVehiclesOnGrid skips grid slots 32..63 and leaves those cars at their pre-creation transforms.
//
// When GT3 placement high-slot registration is open and r8 is placement + 0x988, the detour on 0x1412105b0 clears the high
// owner tail, runs the stock writer for positions 0..31, and populates positions 32..63 in placement + 0xae0 + slot from
// the same sorted entrant list. A paired detour on FindVehicleGridSlot's thunk 0x142f367d0 (-> .trace 0x14f32a450) extends
// reverse vehicle-to-grid-slot lookups across slots 32..63 when searching placement + 0x988.
//
// SWOFTY_CAP_STANDING_GRID_SETUP=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace standing_grid_setup_attach {

constexpr const char *NAME = "standing grid setup";
constexpr const char *ENV = "SWOFTY_CAP_STANDING_GRID_SETUP";
static_assert(runtime::env_switch::reaches_game("SWOFTY_CAP_STANDING_GRID_SETUP"));

constexpr size_t STOCK_SLOTS = 32;
constexpr uintptr_t STOCK_OWNER_OFFSET = 0x988;
constexpr uintptr_t HIGH_OWNER_BASE = 0xae0;
constexpr uintptr_t FILL_THUNK_RVA = 0x12105b0;
constexpr uintptr_t FILL_BODY_HEAD_RVA = 0xa3b4bc0;
constexpr uintptr_t FILL_BODY_BOUND_RVA = 0xa3b4d36;
constexpr uintptr_t FIND_SLOT_THUNK_RVA = 0x2f367d0;
constexpr uintptr_t FIND_SLOT_TAIL_RVA = 0xf32a5ea;

constexpr uint8_t FILL_THUNK[] = {0xe9, 0xfb, 0x45, 0x1a, 0x09};
constexpr uint8_t FILL_BODY_HEAD[] = {0x48, 0x8b, 0x82, 0x00, 0x06, 0x00, 0x00, 0x48,
                                      0x85, 0xc0, 0x0f, 0x84, 0x7c, 0x01, 0x00, 0x00};
constexpr uint8_t FILL_BODY_BOUND[] = {0x41, 0x83, 0xfd, 0x1f, 0x0f, 0x87, 0xb3, 0xfe, 0xff, 0xff};
constexpr uint8_t FIND_SLOT_THUNK[] = {0xe9, 0x7b, 0x3c, 0x3f, 0x0c};
constexpr uint8_t FIND_SLOT_TAIL[] = {0x31, 0xc0, 0x38, 0x51, 0x1f, 0x0f, 0x95, 0xd0, 0xf7, 0xd8, 0x83, 0xc8, 0x1f, 0xc3};

safetyhook::InlineHook *fill_hook = nullptr;
safetyhook::InlineHook *find_slot_hook = nullptr;

struct EntrantList {
    uintptr_t allocator = 0;
    uintptr_t begin = 0;
    uintptr_t end = 0;
};

uint8_t &owner_slot(uintptr_t placement, size_t slot)
{
    return *reinterpret_cast<uint8_t *>(placement + (slot < STOCK_SLOTS ? STOCK_OWNER_OFFSET : HIGH_OWNER_BASE) + slot);
}

void on_fill_grid(uintptr_t grid_setup, uintptr_t sorted_entries, uintptr_t grid_out)
{
    const uintptr_t placement = placement_attach::owner();
    const bool extended = placement_attach::registration_open.load(std::memory_order_acquire) != 0 && placement != 0 &&
                          grid_out == placement + STOCK_OWNER_OFFSET &&
                          swofty::mem::readable(placement, cap::placement::EXPANDED_SIZE);
    if (extended)
        std::memset(reinterpret_cast<void *>(placement + HIGH_OWNER_BASE + STOCK_SLOTS), 0xff, cap::VEHICLES - STOCK_SLOTS);

    fill_hook->call<void>(grid_setup, sorted_entries, grid_out);

    if (!extended || !sorted_entries)
        return;
    uint64_t entry_count = 0;
    uintptr_t entrants_mgr = 0;
    if (!swofty::mem::read(sorted_entries + 0x600, entry_count) || entry_count <= STOCK_SLOTS ||
        !swofty::mem::read(grid_setup + 0x270, entrants_mgr) || !entrants_mgr)
        return;
    if (entry_count > cap::VEHICLES)
        entry_count = cap::VEHICLES;

    uintptr_t mgr_vt = 0, get_entrants_fn = 0;
    if (!swofty::mem::read(entrants_mgr, mgr_vt) || !swofty::mem::read(mgr_vt + 0x1c8, get_entrants_fn) || !get_entrants_fn)
        return;

    EntrantList list{};
    reinterpret_cast<void (*)(uintptr_t, EntrantList *)>(get_entrants_fn)(entrants_mgr, &list);

    size_t grid_pos = 0;
    size_t high_written = 0;
    for (size_t i = 0; i < entry_count && grid_pos < cap::VEHICLES; ++i) {
        uint32_t key = 0;
        if (!swofty::mem::read(sorted_entries + i * 0x18, key))
            break;
        uintptr_t matched = 0;
        if ((key & 0xffff0000u) != 0x3fff0000u && list.begin && list.end > list.begin) {
            const uint16_t want_hi = static_cast<uint16_t>(key >> 16);
            const uint8_t want_lo = static_cast<uint8_t>(key & 0xffu);
            for (uintptr_t p = list.begin; p < list.end; p += sizeof(uintptr_t)) {
                uintptr_t ent = 0;
                uint16_t ent_hi = 0;
                uint8_t ent_lo = 0;
                if (swofty::mem::read(p, ent) && ent && swofty::mem::read(ent + 0x52, ent_hi) &&
                    swofty::mem::read(ent + 0x50, ent_lo) && ent_hi == want_hi && ent_lo == want_lo) {
                    matched = ent;
                    break;
                }
            }
        }
        if (!matched)
            continue;
        uint8_t vid = 0xff;
        if (swofty::mem::read(matched + 0x82, vid) && grid_pos >= STOCK_SLOTS) {
            for (size_t s = 0; s < cap::VEHICLES; ++s) {
                if (s != grid_pos && owner_slot(placement, s) == vid) {
                    owner_slot(placement, s) = owner_slot(placement, grid_pos);
                    break;
                }
            }
            owner_slot(placement, grid_pos) = vid;
            ++high_written;
        }
        ++grid_pos;
    }

    if (list.begin && list.allocator) {
        uintptr_t alloc_vt = 0, free_fn = 0;
        if (swofty::mem::read(list.allocator, alloc_vt) && swofty::mem::read(alloc_vt + 0x38, free_fn) && free_fn)
            reinterpret_cast<void (*)(uintptr_t, uintptr_t)>(free_fn)(list.allocator, list.begin);
    }

    if (high_written)
        swofty::log("[cap] %s: assigned %zu standing-grid slots (%zu in high slots 32..63)", NAME, grid_pos, high_written);
}

int32_t on_find_slot(uintptr_t grid_ptr, uint8_t vehicle_id)
{
    const int32_t stock = find_slot_hook->call<int32_t>(grid_ptr, vehicle_id);
    if (stock >= 0)
        return stock;
    if (placement_attach::registration_open.load(std::memory_order_acquire) != 0) {
        const uintptr_t placement = placement_attach::owner();
        if (placement && grid_ptr == placement + STOCK_OWNER_OFFSET &&
            swofty::mem::readable(placement, cap::placement::EXPANDED_SIZE)) {
            const auto *high = reinterpret_cast<const uint8_t *>(placement + HIGH_OWNER_BASE);
            for (size_t s = STOCK_SLOTS; s < cap::VEHICLES; ++s)
                if (high[s] == vehicle_id)
                    return static_cast<int32_t>(s);
        }
    }
    return -1;
}

void install()
{
    if (!exact_attach::switched_on(ENV))
        return;
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", NAME);
        return;
    }
    const exact_attach::ExactBytes checks[] = {
        {FILL_THUNK_RVA, FILL_THUNK},           {FILL_BODY_HEAD_RVA, FILL_BODY_HEAD}, {FILL_BODY_BOUND_RVA, FILL_BODY_BOUND},
        {FIND_SLOT_THUNK_RVA, FIND_SLOT_THUNK}, {FIND_SLOT_TAIL_RVA, FIND_SLOT_TAIL},
    };
    for (const auto &b : checks)
        if (!exact_attach::matches(b)) {
            swofty::log("[cap] %s refused: code at 0x%llx differs", NAME, (unsigned long long)(image_base() + b.rva));
            return;
        }
    const cap::hooked::Extent fill_ext{image_base() + FILL_THUNK_RVA, sizeof FILL_THUNK, 0};
    const cap::hooked::Extent find_ext{image_base() + FIND_SLOT_THUNK_RVA, sizeof FIND_SLOT_THUNK, 0};
    size_t a = 0, b = 0;
    if (cap::hooked::overlap(std::span(&fill_ext, 1), claims().extents, a, b) ||
        cap::hooked::overlap(std::span(&find_ext, 1), claims().extents, a, b)) {
        swofty::log("[cap] %s refused: thunk already claimed", NAME);
        return;
    }
    auto h_fill = safetyhook::InlineHook::create(reinterpret_cast<void *>(fill_ext.at), reinterpret_cast<void *>(&on_fill_grid));
    if (!h_fill) {
        swofty::log("[cap] %s refused: detour at 0x%llx failed", NAME, (unsigned long long)fill_ext.at);
        return;
    }
    auto h_find = safetyhook::InlineHook::create(reinterpret_cast<void *>(find_ext.at), reinterpret_cast<void *>(&on_find_slot));
    if (!h_find) {
        swofty::log("[cap] %s refused: detour at 0x%llx failed", NAME, (unsigned long long)find_ext.at);
        return;
    }
    fill_hook = new safetyhook::InlineHook(std::move(*h_fill));
    find_slot_hook = new safetyhook::InlineHook(std::move(*h_find));
    claims().add(NAME, "exact Steam standing grid setup fill thunk", fill_ext);
    claims().add(NAME, "exact Steam standing grid find slot thunk", find_ext);
    swofty::log("[cap] %s attached: SetupStartingGrid and FindVehicleGridSlot span up to %u standing-grid slots", NAME,
                cap::VEHICLES);
}

} // namespace standing_grid_setup_attach
