// Included by relocate.cpp to share the code-first Steam image and existing relocation-claim ledger.
//
// Car_Read_F1TyreDamage (0x144659b00, slot 2 of the tyre damage data, vtable 0x145bfaec0) runs from
// Car_Assets_CreateSystemForPerformanceMode as Car_Chassis_Build makes a car's systems. Its wheel loop loads the data's
// +0x10 (a block whose first eight qwords are the four wheels' nodes, each looked up as "x0_tyre_<corner>") and tests
// [block + wheel*8] at 0x14465a395. The 40-car GT3 run 20261212-232926-f1 found +0x10 null while it built
// g3_f2901 (handling eaid://swy_gt3_vehicle_package/teams/g3_f2901/handling/) and faulted reading 0x0. The same
// block is read again at 0x14465c7c6, so a skip of the one test is not enough.
//
// The guard diagnoses the fault: with +0x10 null it logs once per handling path the car's handling path, the tyre
// damage model name at +0x18, the wheel lookup's context string and how many distinct handling paths were read before,
// then leaves the read at 0x14465d808, the exit its own null-reader paths take (0x14465a3af, 0x14465a3d7). A car with
// the block reads as the game does.
//
// SWOFTY_CAP_TYRE_DAMAGE_NODES_GUARD=1 turns it on (off by default).
namespace tyre_damage_nodes_guard_attach {

constexpr const char *NAME = "tyre damage nodes guard";

constexpr uint8_t BLOCK_LOAD[] = {0x49, 0x8b, 0x44, 0x24, 0x10};
constexpr uint8_t WHEEL_INDEX[] = {0x4c, 0x63, 0xac, 0x24, 0x80, 0x00, 0x00, 0x00};
constexpr uint8_t NODE_TEST[] = {0x4a, 0x83, 0x3c, 0xe8, 0x00, 0x75, 0x08};
constexpr uint8_t READ_EXIT[] = {0x89, 0xd8, 0xc5, 0xf8, 0x28, 0xb4, 0x24, 0x00, 0x02, 0x00, 0x00};
constexpr uintptr_t BLOCK_LOAD_RVA = 0x465a388;
constexpr uintptr_t WHEEL_INDEX_RVA = 0x465a38d;
constexpr uintptr_t NODE_TEST_RVA = 0x465a395;
constexpr uintptr_t READ_EXIT_RVA = 0x465d808;
constexpr uintptr_t SAVED_REGS = 0x238;
constexpr size_t SAVED_COUNT = 8;
constexpr uintptr_t HANDLING_PATH = 0x20;
constexpr uintptr_t MODEL_NAME = 0x18;
constexpr size_t SEEN_MAX = 64;

std::mutex seen_lock;
uint64_t seen[SEEN_MAX];
size_t seen_count;
uint64_t refused[SEEN_MAX];
size_t refused_count;

uint64_t path_key(const std::string &s)
{
    uint64_t h = 0xcbf29ce484222325ull;
    for (unsigned char ch : s)
        h = (h ^ ch) * 0x100000001b3ull;
    return h;
}

bool note(uint64_t *keys, size_t &count, uint64_t key)
{
    if (std::find(keys, keys + count, key) != keys + count || count == SEEN_MAX)
        return false;
    keys[count++] = key;
    return true;
}

std::string text_at(uintptr_t at, size_t most)
{
    std::string s;
    for (size_t i = 0; i < most; i++) {
        char ch = 0;
        if (!swofty::mem::read(at + i, ch) || !ch)
            break;
        s.push_back(ch >= 0x20 && ch < 0x7f ? ch : '?');
    }
    return s;
}

std::string handling_path(uintptr_t rsp)
{
    for (size_t i = 0; i < SAVED_COUNT; i++) {
        uintptr_t saved = 0, path = 0;
        if (!swofty::mem::read(rsp + SAVED_REGS + i * 8, saved) || !saved || !swofty::mem::read(saved + HANDLING_PATH, path) ||
            !path)
            continue;
        std::string s = text_at(path, 160);
        if (s.rfind("eaid://", 0) == 0)
            return s;
    }
    return {};
}

void block_load(safetyhook::Context &c)
{
    uintptr_t block = 0;
    const bool readable = swofty::mem::read(c.r12 + 0x10, block);
    const std::string path = handling_path(c.rsp);
    std::lock_guard<std::mutex> lock(seen_lock);
    if (!path.empty())
        note(seen, seen_count, path_key(path));
    if (readable && block)
        return;
    c.rip = image_base() + READ_EXIT_RVA;
    const std::string key = path.empty() ? "?" : path;
    if (!note(refused, refused_count, path_key(key)))
        return;
    swofty::log("[cap] %s: no wheel node block for handling %s (tyre damage model '%s', lookup '%s', %zu handling paths "
                "read so far); the tyre damage read is left (logged once per handling path)",
                NAME, key.c_str(), text_at(c.r12 + MODEL_NAME, 32).c_str(), text_at(c.rdi, 32).c_str(), seen_count);
}

void install()
{
    if (!exact_attach::switched_on("SWOFTY_CAP_TYRE_DAMAGE_NODES_GUARD"))
        return;
    const exact_attach::ExactBytes checks[] = {
        {WHEEL_INDEX_RVA, WHEEL_INDEX}, {NODE_TEST_RVA, NODE_TEST}, {READ_EXIT_RVA, READ_EXIT}};
    const exact_attach::ExactHook hooks[] = {{{BLOCK_LOAD_RVA, BLOCK_LOAD}, block_load}};
    if (!exact_attach::attach(NAME, checks, hooks, "exact Steam tyre damage wheel node read"))
        return;
    swofty::log("[cap] %s attached: a tyre damage read with no wheel node block logs the car's handling and is left", NAME);
}

} // namespace tyre_damage_nodes_guard_attach
