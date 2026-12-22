#include "core/guards/engine/blank_element_logic.hpp"
#include "core/guards/mid_hook.hpp"
#include "core/runtime/runtime.hpp"

#include <windows.h>

#include <safetyhook.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>

// Blank UI element guard (re/db/functions.tsv Vm_Instantiate_ElementDefTree).
//
// The UI builds a screen's elements from a tree of definitions, asking a table of factories for the one that handles a
// definition's 16-byte type name and calling it with no check that there is one. A definition whose slot was never
// filled has an empty type name, so the lookup misses and the call reads address 0: ACCESS_VIOLATION at
// F1_25.exe+0x4165afd on Steam build 26566308, seen while a race session built its HUD.
//
// At the miss (r13 = the factory) the guard takes the function's own return, whose result still holds no element, the
// same answer the builder's callers already skip. The one element is missing and the rest of the screen builds.
//
// The site is found by byte scan and the return is checked byte for byte before the hook goes in.
// SWOFTY_BLANK_ELEMENT_GUARD=0 turns it off.

namespace {

namespace be = runtime::blank_element;

const runtime::Sig S_FACTORY{"site_Ui_ElementFactoryCall",
                             "45 31 ED 48 89 D9 E8 ?? ?? ?? ?? 49 8B 45 00 4C 89 E9 FF 50 08 48 89 C3",
                             0x416352d,
                             runtime::Sig::addr,
                             0,
                             0xb,
                             0};

uintptr_t exit_at = 0;
be::Tally tally;
safetyhook::MidHook h_factory;

void factory_call(safetyhook::Context &c)
{
    if (!be::has_no_factory(c.r13))
        return;
    if (tally.first())
        swofty::log("[session] blank UI element: a definition with no known type was left out of a screen instead of "
                    "faulting");
    c.rip = exit_at;
}

uintptr_t site()
{
    uintptr_t at = runtime::find(S_FACTORY, "blank UI element guard", "session");
    if (!at || !be::is_exit(reinterpret_cast<const void *>(at + be::EXIT_FROM_SITE))) {
        swofty::log("[session] blank UI element guard off: needs %s and the return after it, which this build does not "
                    "resolve",
                    S_FACTORY.what);
        return 0;
    }
    exit_at = at + be::EXIT_FROM_SITE;
    return at;
}

const swofty_core::guards::MidHookSpec spec{
    .name = "[session] blank UI element guard",
    .env = "SWOFTY_BLANK_ELEMENT_GUARD",
    .site = site,
    .destination = factory_call,
    .hook = h_factory,
    .armed = "a UI definition with no known type is left out of its screen instead of faulting",
};

}

SWOFTY_MID_HOOK_GUARD(blank_element, "blank UI element guard", spec)
