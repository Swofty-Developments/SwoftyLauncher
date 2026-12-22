#include "core/guards/mid_hook.hpp"
#include "core/guards/session/option_condition_logic.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>
#include <mutex>
#include <string>

// Option restriction condition guard (the walk of an option's restriction conditions at F1_25.exe+0x2abe790 on Steam
// build 26566308).
//
// An option holds the conditions that switch a group of restrictions on in a vector of 0x48 byte entries at +0x148,
// each a variant of a bit mask of the option's values or a range of them (index at +0x28). Setting the option walks
// them and throws std::bad_variant_access on any other index, which nothing catches: one session faulted so about 10 s
// after a replay was opened. Which option it was, and how the entry got that way, is not known. The game's own parser
// only writes 0 and 1.
//
// The hook is on the load of the index. On another one the walk continues at its own step to the next entry, the way it
// leaves a condition whose state has not changed: the entry, its applied flag and its group's count are left alone, and
// no register or stack slot the loop reads later is set on the way there. Each entry is logged once.
//
// SWOFTY_OPTION_CONDITION_GUARD=0 turns it off.

namespace {

namespace oc = runtime::option_condition;

const runtime::Sig S_KIND{"site_Game_Option_ConditionKind",
                          "49 83 C5 48 49 39 ED 0F 84 ?? ?? ?? ?? C4 C1 78 10 45 20 C5 F8 29 44 24 50 0F B6 44 24 58 83 F8 01 "
                          "74 ?? 85 C0 0F 85",
                          0x2abe808,
                          runtime::Sig::addr,
                          0,
                          0,
                          0};
constexpr uintptr_t KIND_LOAD = 0x19;

safetyhook::MidHook h_kind;
uintptr_t next_entry = 0;
std::mutex lock;
oc::Seen seen;

std::string option_name(uintptr_t option, int &id)
{
    id = -1;
    uintptr_t slot = swofty::api && swofty::api->resolve ? swofty::api->resolve("g_Game_OptionsStore") : 0, store = 0,
              begin = 0, end = 0;
    if (!slot || !swofty::mem::read(slot, store) || !swofty::mem::read(store + oc::STORE_OPTIONS, begin) ||
        !swofty::mem::read(store + oc::STORE_OPTIONS_END, end) || !begin || end <= begin ||
        (end - begin) / oc::STORE_STRIDE > oc::MAX_OPTIONS)
        return "unknown";
    for (uintptr_t at = begin; at < end; at += oc::STORE_STRIDE) {
        uintptr_t held = 0, text = 0;
        if (!swofty::mem::read(at + oc::STORE_OPTION, held) || held != option)
            continue;
        id = int((at - begin) / oc::STORE_STRIDE);
        std::string out;
        if (swofty::mem::read(at, text))
            for (size_t i = 0; i < oc::MAX_NAME; i++) {
                char ch = 0;
                if (!swofty::mem::read(text + i, ch) || ch < 0x20 || ch > 0x7e)
                    break;
                out += ch;
            }
        return out.empty() ? "unnamed" : out;
    }
    return "unknown";
}

void condition_kind(safetyhook::Context &c)
{
    const uint8_t kind = *reinterpret_cast<const uint8_t *>(c.rsp + oc::STACK_KIND);
    if (oc::known_kind(kind))
        return;
    c.rip = next_entry;
    const uintptr_t option = *reinterpret_cast<const uintptr_t *>(c.rsp + oc::STACK_OPTION), entry = c.r13;
    {
        std::lock_guard<std::mutex> g(lock);
        if (!seen.fresh(option, entry))
            return;
    }
    uintptr_t begin = 0, end = 0;
    swofty::mem::read(option + oc::OPTION_ENTRIES, begin);
    swofty::mem::read(option + oc::OPTION_ENTRIES_END, end);
    int id = -1;
    const std::string name = option_name(option, id);
    swofty::log("[options] option %s (id %d): restriction %s has condition kind %u, which the game faults on; skipped. "
                "Add-on restriction lift on this option: %s. Replay: %s",
                name.c_str(), id, oc::index_text(oc::index_of(entry, begin, end)).c_str(), unsigned(kind),
                oc::lifted.has(option), oc::replay.text(int64_t(GetTickCount64())).c_str());
}

uintptr_t site()
{
    uintptr_t at = runtime::find(S_KIND, "restriction condition guard", "options");
    if (!at) {
        swofty::log("[options] restriction condition guard off: this build does not resolve the condition walk");
        return 0;
    }
    next_entry = at;
    return at + KIND_LOAD;
}

const swofty_core::guards::MidHookSpec spec{
    .name = "[options] restriction condition guard",
    .env = "SWOFTY_OPTION_CONDITION_GUARD",
    .site = site,
    .destination = condition_kind,
    .hook = h_kind,
    .armed = "a restriction condition of an unknown kind is skipped instead of faulting",
};

}

SWOFTY_MID_HOOK_GUARD(option_condition, "restriction condition guard", spec)
