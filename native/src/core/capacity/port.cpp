#include "core/capacity/port.hpp"

#include "core/capacity/relocate.hpp"
#include "core/runtime/build.hpp"

#include <windows.h>

#include <swofty/mem.hpp>
#include <swofty/mixin.hpp>

#include <cstdint>
#include <cstring>
#include <vector>

namespace swofty_core::capacity::port {

namespace {

constexpr uint8_t UNW_FLAGS_SHIFT = 3;

bool refuse(const Plan &p, const char *site, const char *why)
{
    swofty::log("[cap] %s: port %s: %s", p.name, site ? site : "?", why);
    return false;
}

// The wide offsets a port's copy runs on 64 bits: none while its gate says no.
std::span<const uint16_t> widened(const Port &pt)
{
    return pt.wide_when && !pt.wide_when() ? std::span<const uint16_t>{} : pt.wide;
}

struct Placed {
    const Port *port = nullptr;
    size_t set = 0;
    uint64_t thunk = 0;
    uint64_t body = 0;
    uint64_t at = 0;
    DWORD unwind = 0;
};

}

bool apply_ports(const Plan &p, std::span<const PortSet> sets)
{
    struct Gap {
        bool known = false;
        int64_t gap = 0;
        uint64_t *stray = nullptr;
    };
    std::vector<Gap> gaps(p.extensions.size());
    auto table_of = [&](const PortSet &set, size_t x, SiteTable &t) {
        if (x < gaps.size()) {
            Gap &g = gaps[x];
            if (!g.known && !finishing_extension(p, x, g.gap, g.stray))
                return false;
            g.known = true;
            t = {&p.extensions[x], g.gap, g.stray};
            return true;
        }
        const size_t fx = x - gaps.size();
        if (fx >= set.foreign.size() || !set.foreign[fx].plan)
            return false;
        const Plan &fp = *set.foreign[fx].plan;
        const size_t fe = set.foreign[fx].extension;
        int64_t gap = 0;
        uint64_t *stray = nullptr;
        if (fe >= fp.extensions.size() || !applied_extension(fp, fe, gap, stray))
            return false;
        t = {&fp.extensions[fe], gap, stray};
        return true;
    };
    Layout layout;
    if (!finishing_layout(p, layout))
        return refuse(p, nullptr, "ports are placed from the plan's finish only");
    size_t count = 0;
    for (size_t k = 0; k < sets.size(); k++) {
        const bool no_extension = sets[k].extension == NO_EXTENSION;
        SiteTable t;
        if (!no_extension && !table_of(sets[k], sets[k].extension, t))
            return refuse(p, nullptr, "a port set names an extension the plan does not have");
        for (const Port &pt : sets[k].ports) {
            if (no_extension && !pt.sites.empty() && pt.site_extensions.empty())
                return refuse(p, pt.site, "a port with extension sites is in a set with no extension");
            for (uint8_t x : pt.site_extensions)
                if (!table_of(sets[k], x, t))
                    return refuse(p, pt.site, "a site names an extension the plan does not have");
            for (const Rewrite &r : pt.rewrites)
                if (move_of(p, r.from) < 0 || moved(p, layout, r.from) != r.to)
                    return refuse(p, pt.site, "a rewrite does not name a field the plan moves, or not to where it moves it");
        }
        count += sets[k].ports.size();
    }
    if (!count)
        return true;
    const Build running = runtime::running_build();
    const uint64_t image = game_image();
    std::vector<Placed> placed;
    placed.reserve(count);
    uint64_t total = 0;
    size_t framed = 0;
    for (size_t k = 0; k < sets.size(); k++)
        for (const Port &pt : sets[k].ports) {
            const FnAt *row = fn_at(pt.fn, running);
            if (!is_image(pt.fn) || !row)
                return refuse(p, pt.site, "the port has no thunk for the running build");
            const uint64_t thunk = image + row->offset;
            const bool readable = swofty::mem::readable(uintptr_t(thunk), hooked::JUMP);
            FnResolved r = fn_resolve(pt.fn, running, image, readable ? reinterpret_cast<const uint8_t *>(thunk) : nullptr,
                                      readable ? hooked::JUMP : 0);
            if (r.error)
                return refuse(p, pt.site, r.error);
            const uint64_t body = jump_target(reinterpret_cast<const uint8_t *>(thunk), thunk);
            DWORD64 base = 0;
            PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(DWORD64(body), &base, nullptr);
            if (pt.leaf ? f != nullptr
                        : !f || base != image || base + f->BeginAddress != body || f->EndAddress - f->BeginAddress != pt.length)
                return refuse(p, pt.site,
                              pt.leaf ? "its thunk's target is covered by .pdata, so it is no leaf"
                                      : "its thunk's target is not a function of the length the port names");
            if (!swofty::mem::readable(uintptr_t(body), pt.length) ||
                fnv1a(reinterpret_cast<const uint8_t *>(body), pt.length) != pt.hash)
                return refuse(p, pt.site, "the body's bytes are not the ones the port was made from");
            DWORD unwind_data = 0;
            if (!pt.leaf) {
                const uint8_t *unwind = reinterpret_cast<const uint8_t *>(image + f->UnwindData);
                if (!swofty::mem::readable(uintptr_t(unwind), 2) || (unwind[0] >> UNW_FLAGS_SHIFT) != 0)
                    return refuse(p, pt.site, "its unwind info chains or names a handler");
                for (uint16_t s : pt.sites)
                    if (s < unwind[1])
                        return refuse(p, pt.site, "a site lies in the body's prologue");
                for (uint16_t s : pt.wide)
                    if (s < unwind[1])
                        return refuse(p, pt.site, "a wide offset lies in the body's prologue");
                unwind_data = f->UnwindData;
                framed++;
            }
            placed.push_back({&pt, k, thunk, body, total, unwind_data});
            total += footprint(pt);
        }
    const uint64_t block = near_image(total);
    if (!block)
        return refuse(p, nullptr, "no memory within rip-relative reach of the image for the ports");
    auto release = [&] { VirtualFree(reinterpret_cast<void *>(block), 0, MEM_RELEASE); };
    std::memset(reinterpret_cast<void *>(block), 0xcc, total);
    size_t sites = 0, rewrites = 0, runs = 0, imms = 0;
    for (const Placed &pl : placed) {
        const uint64_t to = block + pl.at, stubs = to + align16(pl.port->length);
        std::vector<SiteTable> tables(pl.port->sites.size());
        for (size_t k = 0; k < tables.size(); k++)
            (void)table_of(sets[pl.set], pl.port->site_extensions.empty() ? sets[pl.set].extension : pl.port->site_extensions[k],
                           tables[k]);
        Built b = clone(reinterpret_cast<const uint8_t *>(pl.body), pl.port->length, pl.body, reinterpret_cast<uint8_t *>(to), to,
                        pl.port->sites, tables, reinterpret_cast<uint8_t *>(stubs), stubs, pl.port->rewrites, widened(*pl.port),
                        pl.port->imms);
        if (!b.ok) {
            release();
            return refuse(p, pl.port->site, b.error);
        }
        sites += pl.port->sites.size();
        rewrites += pl.port->rewrites.size();
        imms += pl.port->imms.size();
        runs += b.widened;
    }
    DWORD old = 0;
    if (!VirtualProtect(reinterpret_cast<void *>(block), total, PAGE_EXECUTE_READ, &old)) {
        release();
        return refuse(p, nullptr, "the ports could not be made executable");
    }
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void *>(block), total);
    RUNTIME_FUNCTION *table = framed ? new RUNTIME_FUNCTION[framed] : nullptr;
    for (size_t i = 0, n = 0; i < placed.size(); i++) {
        if (placed[i].port->leaf)
            continue;
        table[n].BeginAddress = DWORD(block + placed[i].at - image);
        table[n].EndAddress = DWORD(block + placed[i].at + placed[i].port->length - image);
        table[n].UnwindData = placed[i].unwind;
        n++;
    }
    if (table && !RtlAddFunctionTable(table, DWORD(framed), image)) {
        delete[] table;
        release();
        return refuse(p, nullptr, "the ports' unwind entries could not be registered");
    }
    std::vector<Retarget> jumps;
    jumps.reserve(placed.size());
    for (const Placed &pl : placed)
        jumps.push_back({pl.port->site, pl.thunk, block + pl.at});
    if (!retarget_jumps(p, jumps)) {
        if (table) {
            RtlDeleteFunctionTable(table);
            delete[] table;
        }
        release();
        return false;
    }
    for (const Placed &pl : placed)
        swofty::log("[cap] %s: port %s: thunk 0x%llx -> copy 0x%llx of body 0x%llx (%zu sites, %zu moved fields, %zu wide "
                    "offsets%s, %zu immediates)",
                    p.name, pl.port->site, (unsigned long long)pl.thunk, (unsigned long long)(block + pl.at),
                    (unsigned long long)pl.body, pl.port->sites.size(), pl.port->rewrites.size(), widened(*pl.port).size(),
                    pl.port->wide.size() && widened(*pl.port).empty() ? ", widening off" : "", pl.port->imms.size());
    swofty::log("[cap] %s: %zu ports of protected bodies live at 0x%llx, %zu extension sites, %zu moved fields, %zu wide "
                "runs, %zu immediates",
                p.name, placed.size(), (unsigned long long)block, sites, rewrites, runs, imms);
    return true;
}

bool apply_ports(const Plan &p, size_t x, std::span<const Port> ports, std::span<const ForeignExtension> foreign)
{
    const PortSet set{x, ports, foreign};
    return apply_ports(p, std::span<const PortSet>(&set, 1));
}

}
