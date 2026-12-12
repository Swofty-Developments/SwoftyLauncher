// Included by relocate.cpp so the placement transaction shares its suspension, image and overlap machinery.
namespace placement_attach {

namespace gp = cap::placement;

struct ExactSite {
    uintptr_t rva;
    const char *stock;
};

struct DraftSite {
    uintptr_t rva;
    const char *stock;
    const char *body;
    bool trampoline;
    size_t gate_offset;
};

#include "core/capacity/placement_sites.inc"

constexpr uintptr_t OWNER_SLOT = 0x6097c88;
constexpr uintptr_t REQUEST_VTABLE = 0x57fc660;
constexpr uintptr_t RELEASE_SITE = 0x2f63740;
constexpr uintptr_t STOCK_RELEASE = 0xf5693c0;
constexpr uintptr_t COMPONENT_RELEASE = 0x3f9c440;
constexpr const char *PLAN = "GT3 Bahrain placement prototype";

struct Write {
    uintptr_t at;
    std::vector<uint8_t> old;
    std::vector<uint8_t> replacement;
};

std::atomic<uint8_t> registration_open = 0;
static_assert(sizeof(registration_open) == 1 && decltype(registration_open)::is_always_lock_free);
std::atomic<bool> attached = false;
std::mutex scope_lock;
uint64_t generation = 0;
gp::FixtureSession admitted = gp::FixtureSession::admit({}, 0, 0);

std::vector<uint8_t> hex(const char *s)
{
    std::vector<uint8_t> bytes;
    auto nibble = [](char c) -> unsigned { return unsigned(c <= '9' ? c - '0' : c - 'a' + 10); };
    for (; *s; s += 2)
        bytes.push_back(uint8_t((nibble(s[0]) << 4) | nibble(s[1])));
    return bytes;
}

bool matches(uintptr_t at, const std::vector<uint8_t> &bytes)
{
    return !bytes.empty() && swofty::mem::readable(at, bytes.size()) &&
           std::memcmp(reinterpret_cast<const void *>(at), bytes.data(), bytes.size()) == 0;
}

bool replace(uintptr_t at, const std::vector<uint8_t> &bytes)
{
    DWORD old = 0, ignored = 0;
    auto *target = reinterpret_cast<void *>(at);
    if (!VirtualProtect(target, bytes.size(), PAGE_EXECUTE_READWRITE, &old))
        return false;
    std::memcpy(target, bytes.data(), bytes.size());
    VirtualProtect(target, bytes.size(), old, &ignored);
    FlushInstructionCache(GetCurrentProcess(), target, bytes.size());
    return true;
}

uintptr_t owner()
{
    uintptr_t out = 0;
    swofty::mem::read(image_base() + OWNER_SLOT, out);
    return out;
}

gp::Requests requests(uintptr_t placement)
{
    return gp::Requests(reinterpret_cast<uintptr_t *>(placement + gp::REQUESTS_OFFSET), gp::REQUEST_COUNT);
}

bool game_code(uintptr_t at)
{
    MEMORY_BASIC_INFORMATION m{};
    return at >= image_base() && at < image_end() && VirtualQuery(reinterpret_cast<void *>(at), &m, sizeof m) &&
           m.State == MEM_COMMIT &&
           (m.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}

uintptr_t release(void *request, void *world)
{
    using Release = uintptr_t (*)(void *, void *);
    auto base = image_base();
    auto marker = reinterpret_cast<uintptr_t>(request);
    uint32_t slot = UINT32_MAX;
    uint8_t kind = UINT8_MAX;
    if (swofty::mem::read(marker + 0x18, slot) && swofty::mem::read(marker + 0x1c, kind)) {
        if (slot < gp::STOCK_SLOTS && kind < gp::KINDS)
            return reinterpret_cast<Release>(base + STOCK_RELEASE)(request, world);
        if (slot < cap::VEHICLES && kind < gp::KINDS) {
            const uintptr_t placement = owner();
            uint64_t active_generation;
            auto session = gp::FixtureSession::admit({}, 0, 0);
            {
                std::lock_guard<std::mutex> lock(scope_lock);
                active_generation = generation;
                session = admitted;
            }
            if (session.owns(placement, active_generation) && swofty::mem::readable(placement, gp::EXPANDED_SIZE)) {
                auto read = [](uintptr_t at, auto &value) { return swofty::mem::read(at, value); };
                auto dispatch = [](uintptr_t destroy, uintptr_t free, uintptr_t allocator, uintptr_t record) {
                    reinterpret_cast<void (*)(uintptr_t, uint32_t)>(destroy)(record, 0);
                    reinterpret_cast<void (*)(uintptr_t, uintptr_t)>(free)(allocator, record);
                };
                if (!gp::deactivate_steam_marker(requests(placement),
                                                 {placement, base + REQUEST_VTABLE, active_generation, session}, kind, slot,
                                                 marker, read, game_code, dispatch))
                    swofty::log("[cap] GT3 placement: high request release refused (kind %u, slot %u)", unsigned(kind), slot);
            }
        }
    }
    return reinterpret_cast<Release>(base + COMPONENT_RELEASE)(request, world);
}

bool permitted()
{
    char value[2]{};
    return GetEnvironmentVariableA("SWOFTY_CAP_GT3_PLACEMENT", value, sizeof value) == 1 && value[0] == '1';
}

void install()
{
    if (!permitted())
        return;
    if (runtime::build_exe_sha() != gp::STEAM_SHA || owner()) {
        swofty::log("[cap] %s refused: expected the pinned Steam image before placement construction", PLAN);
        return;
    }
    const uintptr_t base = image_base();
    std::vector<Write> proofs;
    std::vector<Write> pending;
    for (auto site : GT3_EXPECTED) {
        auto stock = hex(site.stock);
        if (!matches(base + site.rva, stock)) {
            swofty::log("[cap] %s refused: instruction 0x%llx differs from the pinned image", PLAN, (unsigned long long)site.rva);
            return;
        }
        proofs.push_back({base + site.rva, std::move(stock), {}});
    }

    const uintptr_t arena = allocate_near(GRANULE);
    if (!arena)
        return;
    uintptr_t next = arena;
    auto redirect = [&](Write &p, const std::vector<uint8_t> &body, uintptr_t resume) {
        auto *stub = reinterpret_cast<uint8_t *>(next);
        std::memcpy(stub, body.data(), body.size());
        std::memcpy(stub + body.size(), JUMP_ABS, sizeof JUMP_ABS);
        std::memcpy(stub + body.size() + sizeof JUMP_ABS, &resume, sizeof resume);
        const int64_t delta = int64_t(next) - int64_t(p.at + 5);
        if (p.old.size() < 5 || delta < INT32_MIN || delta > INT32_MAX)
            return false;
        const int32_t displacement = int32_t(delta);
        p.replacement.assign(p.old.size(), 0x90);
        p.replacement[0] = 0xe9;
        std::memcpy(p.replacement.data() + 1, &displacement, sizeof displacement);
        next += body.size() + sizeof JUMP_ABS + sizeof resume;
        return true;
    };
    auto discard = [&] { VirtualFree(reinterpret_cast<void *>(arena), 0, MEM_RELEASE); };
    for (auto site : GT3_PATCHES) {
        Write p{base + site.rva, hex(site.stock), {}};
        auto body = hex(site.body);
        if (site.gate_offset) {
            auto gate = reinterpret_cast<uintptr_t>(&registration_open);
            std::memcpy(body.data() + site.gate_offset, &gate, sizeof gate);
        }
        if (site.trampoline) {
            if (!redirect(p, body, p.at + p.old.size())) {
                discard();
                return;
            }
        } else {
            p.replacement = std::move(body);
        }
        pending.push_back(std::move(p));
    }
    Write end{base + RELEASE_SITE, hex("e97b5c600c"), {}};
    if (!redirect(end, {}, reinterpret_cast<uintptr_t>(&release))) {
        discard();
        return;
    }
    pending.push_back(std::move(end));
    std::vector<cap::hooked::Extent> extents;
    for (auto &p : pending) {
        cap::hooked::Extent one{p.at, uint32_t(p.old.size()), 0};
        size_t a = 0, b = 0;
        std::span<const cap::hooked::Extent> current(&one, 1);
        if (p.old.size() != p.replacement.size() || cap::hooked::overlap(current, extents, a, b) ||
            cap::hooked::overlap(current, claims().extents, a, b)) {
            discard();
            swofty::log("[cap] %s refused: overlapping write or binding at 0x%llx", PLAN, (unsigned long long)p.at);
            return;
        }
        extents.push_back(one);
    }
    DWORD protection = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(arena), GRANULE, PAGE_EXECUTE_READ, &protection)) {
        discard();
        return;
    }
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(arena), next - arena);

    bool ready = freeze() && !owner_made(base + OWNER_SLOT);
    for (const auto &p : proofs)
        ready = ready && std::memcmp(reinterpret_cast<const void *>(p.at), p.old.data(), p.old.size()) == 0;
    for (size_t i = 0; ready && i < frozen.count; i++) {
        CONTEXT ctx{};
        ctx.ContextFlags = CONTEXT_CONTROL;
        ready = GetThreadContext(frozen.threads[i], &ctx) != 0;
        for (const auto &p : pending)
            ready = ready && !(ctx.Rip >= p.at && ctx.Rip - p.at < p.old.size());
    }
    size_t written = 0;
    if (ready)
        for (; written < pending.size(); ++written)
            if (!replace(pending[written].at, pending[written].replacement))
                break;
    const bool committed = written == pending.size();
    bool restored = true;
    if (!committed)
        while (written) {
            const auto &p = pending[--written];
            restored = replace(p.at, p.old) && restored;
        }
    if (!restored)
        TerminateProcess(GetCurrentProcess(), 83);
    if (committed)
        attached.store(true, std::memory_order_release);
    thaw();
    if (!committed) {
        discard();
        swofty::log("[cap] %s refused before publication", PLAN);
        return;
    }
    for (auto e : extents)
        claims().add(PLAN, "exact Steam site", e);
    swofty::log("[cap] %s: %zu sites attached together; high registration waits for an admitted fixture", PLAN, pending.size());
}

} // namespace placement_attach
