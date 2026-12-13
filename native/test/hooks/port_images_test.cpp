// Every Port of the capacity plans (ports_*.inc) against the game executables, the checks port::apply_ports makes in
// the game short of placing anything: the thunk's bytes are its row's, its jump lands on a body that .pdata covers
// with the port's length (or that no entry covers, for a leaf), the body hashes to the port's FNV-1a, its unwind info
// neither chains nor names a handler and no site or wide offset lies in its prologue, and port::clone copies it with
// its sites on the plan's extension tables, its rewrites, wide offsets and immediates. Each port is checked on every
// build it has a row for and an executable here.
//
// Each block below includes a plan's ports_*.inc in that plan's namespace with the context the plan's .cpp gives it
// (sites, counts and extensions the .inc names but does not define), copied from that .cpp; a copy that drifts makes
// the check refuse the port. port_images_test.py runs this with the executables it finds and fails when a ports_*.inc
// is not included here.
//
//   port_images_test kb=<F1_25.exe> steam_1_0_145=<F1_25.exe>

#include "core/capacity/pit_system_pairs.hpp"
#include "core/capacity/plans_ai_masks.hpp"
#include "core/capacity/plans_pit.hpp"
#include "core/capacity/plans_pit_crew.hpp"
#include "core/capacity/port_logic.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

namespace swofty_core::capacity::ai_masks {
bool live() { return true; }
}

namespace swofty_core::capacity::pit {
namespace cap = swofty_core::capacity;
namespace {
using cap::Build;
using cap::FnAt;
using port::Port;
using port::PortImm;
#include "core/capacity/ports_pit_crew.inc"
#include "core/capacity/ports_pit_manager.inc"
#include "core/capacity/ports_pit_system.inc"
}
constexpr Extension CREW_EXTENSIONS[] = {{.name = "car cache", .base = CREW_CACHE, .stride = 8, .cap = CREW_CACHE_SLOTS}};
constexpr Extension SYSTEM_EXTENSIONS[] = {SYSTEM_PAIR_EXTENSION};
constexpr Extension MANAGER_EXTENSIONS[] = {MANAGER_RECORDS, MANAGER_BOX_RECORDS, MANAGER_BOX_HANDLES, MANAGER_BOX_SPLINES};
}

namespace swofty_core::capacity::vehicle_helper {
namespace {
#include "core/capacity/ports_vehicle_helper.inc"
}
constexpr Extension EXTENSIONS[] = {{.name = "per-vehicle cache", .base = 0xa0, .stride = 8, .cap = 27}};
constexpr Extension EXTENSIONS_WITH_CREW[] = {
    {.name = "per-vehicle cache", .base = 0xa0, .stride = 8, .cap = 27},
    {.name = "car cache", .base = pit::CREW_CACHE, .stride = 8, .cap = pit::CREW_CACHE_SLOTS},
};
}

namespace swofty_core::capacity::vehicle_caches {
namespace {
#include "core/capacity/ports_vehicle_caches.inc"
}
constexpr Extension FORMATION_EXTENSIONS[] = {{.name = "per-vehicle cache", .base = 0x130, .stride = 8, .cap = 27}};
}

namespace swofty_core::capacity::ers_use_data {
namespace {
using port::Port;
constexpr uint16_t MONITOR_SITES[] = {0x91, 0x9c, 0xa2};
constexpr uint16_t TRACKER_SITES[] = {0x34};
#include "core/capacity/ports_ers_use_data.inc"
}
constexpr Extension EXTENSIONS[] = {
    {.name = "stuck monitor", .base = 0x4f0 + 0x30, .stride = 0x30, .cap = 27, .step_at = 0x24},
    {.name = "overtake tracker", .base = 0xa50 + 0x30, .stride = 8, .cap = 32},
};
}

namespace swofty_core::capacity::steering_wheel {
namespace cap = swofty_core::capacity;
namespace {
using port::Port;
using port::Rewrite;
constexpr uint32_t COUNT = 0x1180;
constexpr int32_t NEW_COUNT = int32_t(0x70 + VEHICLES * 0xa8);
#include "core/capacity/ports_steering_wheel.inc"
}
}

namespace swofty_core::capacity::ai_masks {
namespace {
#include "core/capacity/ports_ai_masks.inc"
}
}

namespace swofty_core::capacity::ai_neighbours {
namespace {
#include "core/capacity/ports_ai_neighbours.inc"
}
}

namespace swofty_core::capacity::engine_modes {
namespace cap = swofty_core::capacity;
namespace {
using cap::Build;
using port::Port;
using port::PortImm;
constexpr uint32_t RECORD = 0x20, STOCK_RECORDS = 26;
constexpr uint32_t STOCK_BYTES = STOCK_RECORDS * RECORD, GROWN_BYTES = VEHICLES * RECORD;
constexpr uint32_t WALK_START = 0x4c, WALK_STEP = 0x40;
constexpr uint32_t WALK_END = WALK_START + STOCK_RECORDS / 2 * WALK_STEP, GROWN_WALK_END = WALK_START + VEHICLES / 2 * WALK_STEP;
#include "core/capacity/ports_engine_modes.inc"
}
}

namespace swofty_core::capacity::skidmark_records {
namespace cap = swofty_core::capacity;
namespace {
using cap::Build;
using port::Port;
using port::PortImm;
constexpr uint32_t STOCK_SIZE = 32 * 0xb10, GROWN_SIZE = VEHICLES * 0xb10;
#include "core/capacity/ports_skidmark_records.inc"
}
}

namespace {

namespace cap = swofty_core::capacity;
namespace port = swofty_core::capacity::port;
using cap::Build;
using cap::Extension;
using port::Port;

struct Group {
    const char *plan;
    std::span<const Extension> extensions;
    size_t set;
    std::span<const Port> ports;
};

const Group GROUPS[] = {
    {"pit crew", cap::pit::CREW_EXTENSIONS, 0, cap::pit::CREW_PORTS_KB},
    {"pit crew", cap::pit::CREW_EXTENSIONS, 0, cap::pit::CREW_PORTS_STEAM},
    {"pit system", cap::pit::SYSTEM_EXTENSIONS, 0, cap::pit::SYSTEM_PORTS_KB},
    {"pit system", cap::pit::SYSTEM_EXTENSIONS, 0, cap::pit::SYSTEM_PORTS_STEAM},
    {"pit manager", cap::pit::MANAGER_EXTENSIONS, cap::pit::MANAGER_BOX_RECORDS_X, cap::pit::BOX_PORTS_KB},
    {"pit manager", cap::pit::MANAGER_EXTENSIONS, cap::pit::MANAGER_BOX_RECORDS_X, cap::pit::BOX_PORTS_STEAM},
    {"pit manager", cap::pit::MANAGER_EXTENSIONS, cap::pit::MANAGER_RECORDS_X, cap::pit::STATUS_PORTS_KB},
    {"pit manager", cap::pit::MANAGER_EXTENSIONS, cap::pit::MANAGER_RECORDS_X, cap::pit::STATUS_PORTS_STEAM},
    {"vehicle helper", cap::vehicle_helper::EXTENSIONS, 0, cap::vehicle_helper::CACHE_PORTS},
    {"vehicle helper", cap::vehicle_helper::EXTENSIONS_WITH_CREW, 0, cap::vehicle_helper::CACHE_PORT_0_CREW},
    {"vehicle caches", cap::vehicle_caches::FORMATION_EXTENSIONS, 0, cap::vehicle_caches::FORMATION_PORTS},
    {"ers use data", cap::ers_use_data::EXTENSIONS, 0, cap::ers_use_data::MONITOR_PORTS},
    {"ers use data", cap::ers_use_data::EXTENSIONS, 1, cap::ers_use_data::TRACKER_PORTS},
    {"steering wheel", {}, port::NO_EXTENSION, cap::steering_wheel::PORTS},
    {"ai masks", {}, port::NO_EXTENSION, cap::ai_masks::PORTS},
    {"ai neighbours", {}, port::NO_EXTENSION, cap::ai_neighbours::PORTS},
    {"engine modes", {}, port::NO_EXTENSION, cap::engine_modes::PORTS},
    {"skidmark records", {}, port::NO_EXTENSION, cap::skidmark_records::PORTS},
};

struct Image {
    struct Section {
        uint32_t va, size, raw, raw_size;
    };
    std::vector<uint8_t> file;
    std::vector<Section> sections;
    uint64_t base = 0;
    uint32_t pdata = 0, pdata_size = 0;

    template <class T> T get(size_t at) const
    {
        T v{};
        if (at + sizeof v <= file.size())
            std::memcpy(&v, file.data() + at, sizeof v);
        return v;
    }

    bool load(const std::string &path)
    {
        std::ifstream f(path, std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(f), {});
        if (file.size() < 0x400 || file[0] != 'M' || file[1] != 'Z')
            return false;
        const uint32_t pe = get<uint32_t>(0x3c);
        if (get<uint32_t>(pe) != 0x4550 || get<uint16_t>(pe + 24) != 0x20b)
            return false;
        const uint16_t count = get<uint16_t>(pe + 6), optional = get<uint16_t>(pe + 20);
        const size_t opt = pe + 24;
        base = get<uint64_t>(opt + 24);
        pdata = get<uint32_t>(opt + 112 + 3 * 8);
        pdata_size = get<uint32_t>(opt + 112 + 3 * 8 + 4);
        for (uint16_t k = 0; k < count; k++) {
            const size_t s = opt + optional + size_t(k) * 40;
            sections.push_back({get<uint32_t>(s + 12), get<uint32_t>(s + 8), get<uint32_t>(s + 20), get<uint32_t>(s + 16)});
        }
        return true;
    }

    const uint8_t *at(uint32_t rva, size_t n) const
    {
        for (const Section &s : sections)
            if (rva >= s.va && uint64_t(rva) + n <= uint64_t(s.va) + std::min(s.size, s.raw_size) &&
                uint64_t(s.raw) + (rva - s.va) + n <= file.size())
                return file.data() + s.raw + (rva - s.va);
        return nullptr;
    }

    struct Entry {
        bool found = false;
        uint32_t begin = 0, end = 0, unwind = 0;
    };

    Entry function_at(uint32_t rva) const
    {
        for (uint32_t o = 0; o + 12 <= pdata_size; o += 12) {
            const uint8_t *e = at(pdata + o, 12);
            if (!e)
                break;
            Entry r{true};
            std::memcpy(&r.begin, e, 4);
            std::memcpy(&r.end, e + 4, 4);
            std::memcpy(&r.unwind, e + 8, 4);
            if (rva >= r.begin && rva < r.end)
                return r;
        }
        return {};
    }
};

const char *build_name(Build b) { return b == Build::kb ? "kb" : b == Build::steam_1_0_145 ? "steam_1_0_145" : "other"; }

// Why the port does not check out on this image, or nullptr. `error` holds clone's refusal.
const char *check(const Image &im, const Group &g, const Port &pt, const cap::FnAt &row, char (&error)[160])
{
    const cap::Instruction want = cap::parse_instruction(row.bytes);
    const uint8_t *thunk = im.at(row.offset, 5);
    if (!want.ok || want.length != 5 || want.bytes[0] != 0xe9)
        return "its thunk row is not a jmp rel32";
    if (!thunk || std::memcmp(thunk, want.bytes, 5) != 0)
        return "the thunk's bytes are not its row's";
    int32_t rel;
    std::memcpy(&rel, thunk + 1, 4);
    const uint32_t body = uint32_t(int64_t(row.offset) + 5 + rel);
    const uint8_t *bytes = im.at(body, pt.length);
    if (!bytes)
        return "the body is not in the file";
    const Image::Entry f = im.function_at(body);
    uint32_t prologue = 0;
    if (pt.leaf) {
        if (f.found)
            return "its thunk's target is covered by .pdata, so it is no leaf";
    } else {
        if (!f.found || f.begin != body || f.end - f.begin != pt.length)
            return "its thunk's target is not a function of the length the port names";
        const uint8_t *unwind = im.at(f.unwind, 2);
        if (!unwind || (unwind[0] >> 3) != 0)
            return "its unwind info chains or names a handler";
        prologue = unwind[1];
    }
    if (port::fnv1a(bytes, pt.length) != pt.hash)
        return "the body's bytes are not the ones the port was made from";
    for (uint16_t s : pt.sites)
        if (s < prologue)
            return "a site lies in the body's prologue";
    for (uint16_t s : pt.wide)
        if (s < prologue)
            return "a wide offset lies in the body's prologue";
    uint64_t stray = 0;
    std::vector<port::SiteTable> tables(pt.sites.size());
    for (size_t k = 0; k < tables.size(); k++) {
        const size_t x = pt.site_extensions.empty() ? g.set : pt.site_extensions[k];
        if (x >= g.extensions.size())
            return "a site names an extension the plan does not have";
        tables[k] = {&g.extensions[x], 0x10000, &stray};
    }
    std::vector<uint8_t> out(port::footprint(pt), 0xcc);
    const uint64_t from = im.base + body, to = from + 0x1000000, stubs = to + port::align16(pt.length);
    const port::Built b = port::clone(bytes, pt.length, from, out.data(), to, pt.sites, tables,
                                      out.data() + port::align16(pt.length), stubs, pt.rewrites, pt.wide, pt.imms);
    if (!b.ok) {
        std::snprintf(error, sizeof error, "%s", b.error);
        return error;
    }
    return nullptr;
}

}

int main(int argc, char **argv)
{
    Image images[2];
    const Build builds[2] = {Build::kb, Build::steam_1_0_145};
    bool have[2] = {};
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        for (int k = 0; k < 2; k++) {
            const std::string key = std::string(build_name(builds[k])) + "=";
            if (a.rfind(key, 0) == 0) {
                if (!images[k].load(a.substr(key.size()))) {
                    std::printf("FAIL %s is not a 64-bit PE file\n", a.c_str());
                    return 1;
                }
                have[k] = true;
            }
        }
    }
    int checked = 0, failed = 0, skipped = 0;
    for (const Group &g : GROUPS) {
        for (const Port &pt : g.ports) {
            for (const cap::FnAt &row : pt.fn.at) {
                int k = row.build == Build::kb ? 0 : row.build == Build::steam_1_0_145 ? 1 : -1;
                if (k < 0 || !have[k]) {
                    skipped++;
                    continue;
                }
                char error[160] = {};
                const char *why = check(images[k], g, pt, row, error);
                checked++;
                failed += why != nullptr;
                std::printf("%s %s: port %s (%s, thunk 0x%x)%s%s\n", why ? "FAIL" : "ok  ", g.plan, pt.site,
                            build_name(row.build), row.offset, why ? ": " : "", why ? why : "");
            }
        }
    }
    std::printf("%d port rows checked, %d failed, %d skipped (no executable for their build)\n", checked, failed, skipped);
    return failed ? 1 : 0;
}
