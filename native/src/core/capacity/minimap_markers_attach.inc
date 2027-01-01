// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Minimap car markers (minimap_markers_logic.hpp): Hud_MiniMapControl_Setup's marker loop (Steam 0x14381d450, `inc r15;
// cmp r15, 0x1a; je`) makes 26 markers into a vector that grows as it is pushed, and the name step (0x14381d825) skips
// a marker numbered past its 26-entry name table. The hooks run the loop to a marker per vehicle and give the markers
// past the table their names. A marker numbered past the session's vehicle count shows nothing, as the stock markers
// past a 20 or 22-car field do.
//
// SWOFTY_CAP_MINIMAP_MARKERS=1 turns it on (off by default), on the exact Steam 1.0.145 image.
namespace minimap_markers_attach {

namespace mm = cap::minimap_markers;

constexpr const char *NAME = "minimap markers";

std::atomic<bool> active{false};

constexpr uint8_t LOOP[] = {0x49, 0xff, 0xc7, 0x49, 0x83, 0xff, 0x1a};
constexpr uint8_t LOOP_BODY[] = {0x48, 0x8b, 0x0d, 0x9c, 0xa0, 0x48, 0x03};
constexpr uint8_t LOOP_DONE[] = {0x48, 0x8b, 0x44, 0x24, 0x58};
constexpr uint8_t NAME_STEP[] = {0x41, 0x0f, 0xb6, 0x45, 0x50};
constexpr uint8_t NAME_BOUND[] = {0x48, 0x83, 0xf8, 0x19, 0x0f, 0x87, 0xec, 0x00, 0x00, 0x00};
constexpr uint8_t NAME_USE[] = {0x48, 0x8b, 0x45, 0x20};
constexpr uintptr_t LOOP_RVA = 0x381d450, LOOP_BODY_RVA = 0x381d45d, LOOP_DONE_RVA = 0x381d302;
constexpr uintptr_t NAME_STEP_RVA = 0x381d825, NAME_BOUND_RVA = 0x381d82a, NAME_USE_RVA = 0x381d83e;

constexpr uint64_t MARKER_NUMBER = 0x50;

void loop(safetyhook::Context &c)
{
    c.r15 += 1;
    c.rip = image_base() + (c.r15 == mm::MARKERS ? LOOP_DONE_RVA : LOOP_BODY_RVA);
}

void name_step(safetyhook::Context &c)
{
    const size_t marker = *reinterpret_cast<const uint8_t *>(c.r13 + MARKER_NUMBER);
    if (marker < mm::STOCK_MARKERS || marker >= mm::MARKERS)
        return;
    c.rdi = mm::name_hash(marker);
    c.rip = image_base() + NAME_USE_RVA;
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_MINIMAP_MARKERS"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {LOOP_BODY_RVA, LOOP_BODY}, {LOOP_DONE_RVA, LOOP_DONE}, {NAME_BOUND_RVA, NAME_BOUND}, {NAME_USE_RVA, NAME_USE}};
    const exact_attach::ExactHook hooks[] = {{{LOOP_RVA, LOOP}, loop}, {{NAME_STEP_RVA, NAME_STEP}, name_step}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam minimap markers"))
        return;
    active.store(true, std::memory_order_release);
    swofty::log("[cap] %s attached: %zu markers, names past %zu from the stock pattern", NAME, mm::MARKERS, mm::STOCK_MARKERS);
}

} // namespace minimap_markers_attach
