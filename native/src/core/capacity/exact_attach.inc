// Included by relocate.cpp ahead of the guards that patch fixed sites of the exact Steam image with mid hooks (every
// *_attach.inc but placement_attach.inc): their site checks, the shared install of a set of mid hooks against the
// relocation claim ledger, their switches and the extended offline Grand Prix test. `what` labels the hooks' claims.
namespace exact_attach {

namespace sb = cap::session_bounds;

struct ExactBytes {
    uintptr_t rva;
    std::span<const uint8_t> bytes;
};

struct ExactHook {
    ExactBytes window;
    safetyhook::MidHookFn callback;
};

int64_t extended_gp_entrants()
{
    const auto entrants = runtime::replay_grid::session_vehicles.load(std::memory_order_relaxed);
    if (!sb::extended_grid(entrants))
        return 0;
    return swofty_core::apply::moments::session_mode_track().first == "grand_prix" ? entrants : 0;
}

bool switched_on(const char *env) { return runtime::env_switch::on(env); }

std::string live_bytes(uintptr_t at, size_t n)
{
    std::string out;
    char hex[3];
    for (size_t i = 0; i < n && i < 32 && swofty::mem::readable(at + i, 1); ++i) {
        std::snprintf(hex, sizeof hex, "%02x", *reinterpret_cast<const uint8_t *>(at + i));
        out += hex;
    }
    return out;
}

bool matches(const ExactBytes &b)
{
    const uintptr_t at = image_base() + b.rva;
    return swofty::mem::readable(at, b.bytes.size()) &&
           !std::memcmp(reinterpret_cast<const void *>(at), b.bytes.data(), b.bytes.size());
}

bool attach(const char *name, std::span<const ExactBytes> checks, std::span<const ExactHook> hooks,
            const char *what = "exact Steam site")
{
    if (runtime::build_exe_sha() != cap::placement::STEAM_SHA) {
        swofty::log("[cap] %s refused: exact Steam image required", name);
        return false;
    }
    for (const ExactBytes &b : checks)
        if (!matches(b)) {
            swofty::log("[cap] %s refused: the code at 0x%llx differs (live bytes %s)", name,
                        (unsigned long long)(image_base() + b.rva), live_bytes(image_base() + b.rva, b.bytes.size()).c_str());
            return false;
        }
    std::vector<cap::hooked::Extent> extents(hooks.size());
    for (size_t i = 0; i < hooks.size(); ++i) {
        const ExactBytes &w = hooks[i].window;
        extents[i] = {image_base() + w.rva, static_cast<uint32_t>(w.bytes.size()), 0};
        size_t a = 0, b = 0;
        if (!matches(w) || cap::hooked::overlap(std::span(extents).subspan(i, 1), claims().extents, a, b)) {
            swofty::log("[cap] %s refused: site 0x%llx differs or is claimed (live bytes %s)", name,
                        (unsigned long long)extents[i].at, live_bytes(extents[i].at, w.bytes.size()).c_str());
            return false;
        }
    }
    std::vector<safetyhook::MidHook> staged;
    for (size_t i = 0; i < hooks.size(); ++i) {
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(extents[i].at), hooks[i].callback,
                                                safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != hooks[i].window.bytes.size()) {
            swofty::log("[cap] %s refused: hook window differs at 0x%llx", name, (unsigned long long)extents[i].at);
            return false;
        }
        staged.push_back(std::move(*hook));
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
        swofty::log("[cap] %s refused: not every hook enabled", name);
        return false;
    }
    for (size_t i = 0; i < staged.size(); ++i) {
        claims().add(name, what, extents[i]);
        held_ready().push_back(std::move(staged[i]));
    }
    return true;
}

} // namespace exact_attach
