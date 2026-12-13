#include "core/capacity/cache_plan.hpp"

#include "core/capacity/port.hpp"
#include "core/capacity/relocate.hpp"

#include <swofty/mixin.hpp>

#include <utility>
#include <vector>

namespace swofty_core::capacity::cache_plan {

void clear(const Plan &p, uint64_t owner, std::atomic<bool> &seen, const char *who, const char *what)
{
    if (!owner || owner != ext::latest(p) || !ext::clear(p, 0, owner))
        return;
    if (!seen.exchange(true))
        swofty::log("[cap] %s: the %s cleared the cache extension of owner 0x%llx (logged once)", who, what,
                    (unsigned long long)owner);
}

bool finish(const Plan &p, const char *who, std::span<const Reset> resets, std::span<const port::Port> ports,
            std::span<const port::ForeignExtension> foreign)
{
    std::vector<safetyhook::MidHook> hooks;
    hooks.reserve(resets.size());
    for (const Reset &r : resets) {
        const runtime::Sig &site = *r.sig;
        const uintptr_t at = runtime::find(site, who, "cap");
        if (!at || at != swofty::api->module_base() + site.rva)
            return false;
        auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), r.callback, safetyhook::MidHook::StartDisabled);
        if (!hook || hook->original_bytes().size() != r.length || !claim_hook(p, site.what, at, r.length))
            return false;
        hooks.push_back(std::move(*hook));
    }
    for (auto &hook : hooks)
        if (!hook.enable())
            return false; // The hooks' destructors disable any hook already enabled.
    if (!ports.empty() && !port::apply_ports(p, 0, ports, foreign))
        return false;
    static auto *installed = new std::vector<std::vector<safetyhook::MidHook>>();
    installed->push_back(std::move(hooks));
    return true;
}

}
