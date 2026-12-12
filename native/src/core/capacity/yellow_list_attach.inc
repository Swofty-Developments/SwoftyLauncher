// Included by relocate.cpp after exact_attach.inc, whose exact-site attach it uses.
//
// Sess_Flags_ApplyVehicleYellow (Steam 0x143584600) walks the vehicles and packs one int per vehicle with a session
// record ([record + 0x168], in vehicle order, index ebp) into a stack int[27] at rsp + 0x9c, the last local of its
// 0x108-byte frame; then, when the 27 differ from the copy at this + 0xd4c, it posts them as a list of ebp 16-byte
// entries and copies its locals to this + 0xd34. The store (+0x113) has no bound, so from the 28th vehicle it writes the
// saved registers and the return address. The list read (+0x430) reads past the array the same way.
//
// SWOFTY_CAP_YELLOW_LIST=1: entries 27 to 63 live in a per-thread side list. The store hook takes an entry past 26 into
// it and skips the game's store; the read hook gives the post loop that entry back and skips the game's read. The first
// 27 stay on the stack, so the comparison, the copy and every list of 27 or fewer are the game's own; an entry past 26
// that changes while the first 27 do not posts nothing, as the game's 27-int comparison decides. The masks the same
// loop builds with `shl r10d, cl` alias car n + 32 onto car n (the u32 mask class, not this guard's).
namespace yellow_list_attach {

namespace ea = exact_attach;

constexpr const char *NAME = "yellow list guard";
constexpr const char *ENV = "SWOFTY_CAP_YELLOW_LIST";
constexpr uint32_t STOCK = 27;
constexpr uintptr_t STORE = 0x3584713;
constexpr uintptr_t READ = 0x3584a30;
// mov dword ptr [rsp + rax*4 + 0x9c], r11d: the entry store, with the list index in rax.
constexpr uint8_t STORE_BYTES[] = {0x44, 0x89, 0x9c, 0x84, 0x9c, 0x00, 0x00, 0x00};
// mov r13d, dword ptr [rsp + rax*4 + 0x9c]: the post loop's read, with the list index in rax.
constexpr uint8_t READ_BYTES[] = {0x44, 0x8b, 0xac, 0x84, 0x9c, 0x00, 0x00, 0x00};
// The frame (sub rsp, 0x108) and the zeroing of the 27 ints (rsp + 0x9c to rsp + 0x108).
constexpr uint8_t FRAME[] = {0x48, 0x81, 0xec, 0x08, 0x01, 0x00, 0x00};
constexpr uint8_t ZERO_TAIL[] = {0xc7, 0x84, 0x24, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                 0x48, 0xc7, 0x84, 0x24, 0xfc, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

thread_local std::array<uint32_t, cap::VEHICLES + 1> side{};
std::atomic<bool> said = false;

uint32_t &slot(uint64_t index) { return side[index < cap::VEHICLES ? size_t(index) : cap::VEHICLES]; }

void store(safetyhook::Context &c)
{
    const uint64_t index = uint32_t(c.rax);
    if (index < STOCK)
        return;
    slot(index) = uint32_t(c.r11);
    c.rip = image_base() + STORE + sizeof STORE_BYTES;
    if (!said.exchange(true))
        swofty::log("[cap] %s: took yellow list entry %llu off the stack (the game's array holds %u; logged once)", NAME,
                    (unsigned long long)index, STOCK);
}

void read(safetyhook::Context &c)
{
    const uint64_t index = uint32_t(c.rax);
    if (index < STOCK)
        return;
    c.r13 = slot(index);
    c.rip = image_base() + READ + sizeof READ_BYTES;
}

void install()
{
    if (!ea::switched_on(ENV))
        return;
    const ea::ExactBytes checks[] = {{0x358460c, FRAME}, {0x3584650, ZERO_TAIL}};
    const ea::ExactHook hooks[] = {{{STORE, STORE_BYTES}, store}, {{READ, READ_BYTES}, read}};
    if (!ea::attach(NAME, checks, hooks, "exact Steam yellow list entry"))
        return;
    swofty::log("[cap] %s attached: yellow list entries 27 to %u live off the stack", NAME, cap::VEHICLES - 1);
}

} // namespace yellow_list_attach
