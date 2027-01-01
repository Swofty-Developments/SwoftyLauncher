#include "core/capacity/wide_plan.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/env_switch.hpp"

#include <swofty/mixin.hpp>

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <utility>

namespace swofty_core::capacity::wide_plan {

bool asked(const char *plan, const char *env)
{
    char value[runtime::env_switch::VALUE];
    if (runtime::env_switch::read(env, value))
        return true;
    swofty::log("[cap] %s: %s is %s, not 1, so the plan is refused", plan, env, value);
    return false;
}

bool on_steam(const char *plan)
{
    if (runtime::running_build() == Build::steam_1_0_145)
        return true;
    swofty::log("[cap] %s: Steam 1.0.145 only, so the plan is refused", plan);
    return false;
}

bool steam_only(const Plan &p) { return asked(p.name, p.env) && on_steam(p.name); }

std::optional<safetyhook::MidHook> mid(const Plan &p, const runtime::Sig &sig, size_t length, safetyhook::MidHookFn fn)
{
    const uint64_t base = swofty::api->module_base();
    const uintptr_t at = runtime::find(sig, p.name, "cap");
    if (!at || at != base + sig.rva)
        return std::nullopt;
    auto hook = safetyhook::MidHook::create(reinterpret_cast<void *>(at), fn, safetyhook::MidHook::StartDisabled);
    if (!hook || hook->original_bytes().size() != length || !claim_hook(p, sig.what, at, length)) {
        swofty::log("[cap] %s: the hook at %s (0x%llx) did not install over %zu bytes", p.name, sig.what, (unsigned long long)at,
                    length);
        return std::nullopt;
    }
    return std::move(*hook);
}

bool keep(std::span<safetyhook::MidHook> hooks)
{
    for (safetyhook::MidHook &h : hooks)
        if (!h.enable())
            return false;
    for (safetyhook::MidHook &h : hooks)
        new safetyhook::MidHook(std::move(h));
    return true;
}

void fill_upper(const Plan &p, uint64_t owner, std::span<const uint32_t> at, uint32_t value, std::atomic<bool> &seen,
                const char *what)
{
    if (!owner)
        return;
    for (uint32_t offset : at)
        std::memcpy(reinterpret_cast<uint8_t *>(owner) + offset, &value, sizeof value);
    if (seen.exchange(true))
        return;
    char offsets[96] = {};
    size_t len = 0;
    for (size_t i = 0; i < at.size() && len < sizeof offsets; i++) {
        int n = std::snprintf(offsets + len, sizeof offsets - len, "%s+0x%x", i ? ", " : "", at[i]);
        len += n > 0 ? size_t(n) : 0;
    }
    if (value)
        swofty::log("[cap] %s: %s 0x%llx: upper halves %s set to 0x%x (logged once)", p.name, what, (unsigned long long)owner,
                    offsets, value);
    else
        swofty::log("[cap] %s: %s 0x%llx: upper halves %s zeroed (logged once)", p.name, what, (unsigned long long)owner,
                    offsets);
}

void zero_upper(const Plan &p, uint64_t owner, std::span<const uint32_t> at, std::atomic<bool> &seen, const char *what)
{
    fill_upper(p, owner, at, 0, seen, what);
}

}
