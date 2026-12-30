#pragma once

#include "core/diagnostics/team_hq_cars_logic.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

// A front end scene change that stays pending, whichever scene it is (the start page, Team HQ, any other): what it
// waits for, when a load-stall report is due for it, and the line when it gets through after all. Read only.
//
// The manager's change (+0x20) leaves ePendingSwitch once every object's current (+0xb0) and wanted (+0xb4) state is 0
// or 2: the main scene (+0x80), the objects [+0x6ff8], the car (+0x1d0), the cars [+0x6fd8], the driver (+0x6b60) and
// the drivers [+0x6fb8]. A pending camera change (a string at +0x71b8) and a pending cutscene (+0x71a0) do not hold it:
// the same pass applies them. No object's name or model path can be read, so an object is its kind, index, id and class.
//
// Its reports have a budget of their own beside the load stall's, whose two the game's deadlock warning can spend
// before the object it will wait for exists (report 11451: both 40 s before the six cars).
//
// A car's decal service in eGenerateBake (4) stays there while its decal component (service+0x8) is ready (+0x1a9) and
// has pieces pending ([+0x190,+0x198), 0x40 bytes each) or a change not yet taken (+0x1a8); without a ready component
// the game goes on to eReady (Steam 1.0.145, the service update's state 4 case). What a piece is is not known: only its
// flag (+0x18), its object (+0x10) and that object's class are printed.
//
// The objects are read only where the manager's update and its state test match once in the running game, and the camera
// string only where its test does too; a manager whose change, main scene states or main scene class are not what they
// can be is not read at all.

namespace runtime::scene_change {

namespace th = runtime::team_hq;
namespace ms = runtime::menu_scene;
namespace sl = runtime::session_loader;

inline constexpr th::Pattern kUpdatePattern = {"the scene manager's update", "49 89 CC 8B 41 20 8D 48 FF 83 F9 03"};
inline constexpr th::Pattern kStateTestPattern = {
    "the pending switch's state test", "41 F7 84 24 30 01 00 00 FD FF FF FF 75 ?? 41 F7 84 24 34 01 00 00 FD FF FF FF 0F 84"};
inline constexpr th::Pattern kCameraPattern = {"the pending camera change",
                                               "4D 8B 84 24 B8 71 00 00 4D 85 C0 0F 84 ?? ?? ?? ?? 41 80 38 00 0F 84"};

inline constexpr th::Pattern kBakePattern = {
    "the decal service's bake wait",
    "48 8B 4E 08 48 85 C9 0F 84 ?? ?? ?? ?? 80 B9 A9 01 00 00 00 0F 84 ?? ?? ?? ?? 48 8B 81 90 01 00 00 48 3B 81 98 01 00 "
    "00 0F 85 ?? ?? ?? ?? 80 B9 A8 01 00 00 00 0F 85"};

constexpr uint64_t kCamera = 0x71b8;
constexpr uint8_t kStateBake = 4;
constexpr uint64_t kServiceComponent = 0x8;
constexpr uint64_t kComponentChanged = 0x1a8;
constexpr uint64_t kComponentReady = 0x1a9;
constexpr uint64_t kPendingBegin = 0x190;
constexpr uint64_t kPendingStride = 0x40;
constexpr uint64_t kPieceObject = 0x10;
constexpr uint64_t kPieceFlag = 0x18;
constexpr size_t kMaxPending = 256;
constexpr size_t kShownPieces = 3;
constexpr uint64_t kPendingMs = 30000;
constexpr uint64_t kGapMs = 30000;
constexpr int kReportsPerChange = 2;
constexpr int kMaxReports = 4;
constexpr size_t kItems = 12;
constexpr size_t kCameraMax = 47;
constexpr size_t kMissingPaths = 3;
constexpr size_t kPathMax = 95;
constexpr size_t kLineMax = 512;

enum class Kind : uint8_t { main_scene, object, car, driver };

struct Item {
    Kind kind = Kind::main_scene;
    bool single = false;
    size_t index = 0;
    th::Part part;
    int car = -1;
};

struct Piece {
    bool read = false;
    uint8_t flag = 0;
    uint64_t object = 0, vtable = 0;
};

struct Bake {
    bool read = false;
    uint64_t component = 0;
    uint8_t ready = 0, changed = 0;
    size_t pending = 0;
    Piece piece[kShownPieces];
};

enum class Camera { unavailable, unread, none, pending };

struct Look {
    bool read = false;
    uint32_t change = 0;
    int fade_required = -1, cutscene = -1;
    th::Fade fade = th::Fade::unread;
    uint32_t fade_state = 0;
    Camera camera = Camera::unavailable;
    char camera_name[kCameraMax + 1] = {};
    size_t unread = 0, busy = 0, got = 0, cars_got = 0;
    Item item[kItems];
    th::Car cars[th::kShownCars];
    Bake bake[th::kShownCars];
};

// What of the reading this copy of the game has proven.
struct Copy {
    th::Image image;
    bool camera = false, cars = false, decals = false, bake = false;
};

template <class Read> void read_bake(Read &read, uint64_t service, Bake &b)
{
    b = Bake{};
    uint64_t begin = 0, end = 0;
    if (!ms::fetch(read, service + kServiceComponent, b.component) || !b.component ||
        !ms::fetch(read, b.component + kComponentReady, b.ready) ||
        !ms::fetch(read, b.component + kComponentChanged, b.changed) || !ms::fetch(read, b.component + kPendingBegin, begin) ||
        !ms::fetch(read, b.component + kPendingBegin + 8, end) || end < begin || (end - begin) % kPendingStride ||
        (end - begin) / kPendingStride > kMaxPending)
        return;
    b.read = true;
    b.pending = size_t((end - begin) / kPendingStride);
    for (size_t i = 0; i < b.pending && i < kShownPieces; i++) {
        Piece &p = b.piece[i];
        const uint64_t at = begin + i * kPendingStride;
        p.read = ms::fetch(read, at + kPieceFlag, p.flag) && ms::fetch(read, at + kPieceObject, p.object);
        if (p.read && p.object)
            ms::fetch(read, p.object, p.vtable);
    }
}

template <class Read>
void add_item(Read &read, const Copy &copy, Kind kind, bool single, size_t index, uint64_t at, const th::Part &p, Look &l)
{
    if (!th::busy(p))
        return;
    l.busy++;
    if (l.got == kItems)
        return;
    Item &item = l.item[l.got++];
    item = Item{kind, single, index, p, -1};
    if (kind != Kind::car || !copy.cars || l.cars_got == th::kShownCars)
        return;
    th::Car &c = l.cars[l.cars_got];
    c = th::Car{};
    c.index = index;
    c.single = single;
    th::read_car(read, at, copy.decals, c);
    Bake &b = l.bake[l.cars_got];
    b = Bake{};
    if (copy.bake && c.decal.service_read && c.decal.state == kStateBake)
        read_bake(read, c.decal.service, b);
    item.car = int(l.cars_got++);
}

template <class Read> void add_single(Read &read, const Copy &copy, Kind kind, uint64_t at, Look &l)
{
    th::Part p;
    th::read_part(read, at, kind != Kind::main_scene, p);
    if (!p.read)
        l.unread++;
    else
        add_item(read, copy, kind, true, 0, at, p, l);
}

template <class Read> void add_list(Read &read, const Copy &copy, Kind kind, uint64_t field, uint64_t stride, Look &l)
{
    uint64_t begin = 0, end = 0;
    if (!ms::fetch(read, field, begin) || !ms::fetch(read, field + 8, end) || end < begin || (!begin && end) ||
        (end - begin) % stride || (end - begin) / stride > th::kMaxParts) {
        l.unread++;
        return;
    }
    for (size_t i = 0; i < size_t((end - begin) / stride); i++) {
        th::Part p;
        th::read_part(read, begin + i * stride, true, p);
        if (!p.read)
            l.unread++;
        else
            add_item(read, copy, kind, false, i, begin + i * stride, p, l);
    }
}

template <class Read> void read_camera(Read &read, uint64_t manager, Look &l)
{
    uint64_t text = 0;
    char c = 0;
    l.camera = Camera::unread;
    if (!ms::fetch(read, manager + kCamera, text))
        return;
    if (!text || (ms::fetch(read, text, c) && !c)) {
        l.camera = Camera::none;
        return;
    }
    size_t n = 0;
    while (n < kCameraMax && ms::fetch(read, text + n, c) && c)
        l.camera_name[n++] = c >= 0x20 && c < 0x7f && c != '"' ? c : '?';
    l.camera_name[n] = 0;
    if (n)
        l.camera = Camera::pending;
}

template <class Read> void read_look(Read &&read, uint64_t manager, const Copy &copy, Look &l)
{
    l = Look{};
    if (!copy.image.proven || !manager)
        return;
    th::Part main;
    th::read_part(read, manager + th::kMainPart, false, main);
    if (!ms::fetch(read, manager + ms::kChange, l.change) || l.change > th::kFadeOut || !main.read || main.state > 3 ||
        main.wanted > 3 || !main.vtable_read || main.vtable < copy.image.base || main.vtable - copy.image.base >= copy.image.size)
        return;
    l.read = true;
    l.fade_required = ms::byte_at(read, manager + th::kFadeRequired);
    l.cutscene = ms::byte_at(read, manager + th::kPendingCutscene);
    uint64_t owner = 0, fade = 0;
    if (ms::fetch(read, manager + th::kFadeOwner, owner) && owner && ms::fetch(read, owner + th::kFade, fade)) {
        if (!fade)
            l.fade = th::Fade::none;
        else if (ms::fetch(read, fade + th::kFadeState, l.fade_state))
            l.fade = th::Fade::read;
    }
    if (copy.camera)
        read_camera(read, manager, l);
    add_item(read, copy, Kind::main_scene, true, 0, manager + th::kMainPart, main, l);
    add_list(read, copy, Kind::object, manager + th::kObjects, th::kObjectStride, l);
    add_single(read, copy, Kind::car, manager + th::kCarPart, l);
    add_list(read, copy, Kind::car, manager + th::kCars, th::kCarStride, l);
    add_single(read, copy, Kind::driver, manager + th::kDriverPart, l);
    add_list(read, copy, Kind::driver, manager + th::kDrivers, th::kDriverStride, l);
}

inline void item_name(stall_order::Out &o, const Item &item)
{
    constexpr const char *names[] = {"main scene", "object", "car", "driver"};
    const char *name = names[size_t(item.kind)];
    if (item.kind == Kind::main_scene)
        o.put("the %s", name);
    else if (item.single)
        o.put("the single %s", name);
    else
        o.put("%s #%zu", name, item.index);
    if (item.part.id >= 0)
        o.put(" (id %d)", item.part.id);
}

inline void item_wait(stall_order::Out &o, const Look &l, const Item &item)
{
    const th::Car *c = item.car >= 0 ? &l.cars[item.car] : nullptr;
    const char *words = c && c->decal.service_read ? th::decal_wait_words(c->decal.state) : nullptr;
    const Bake *b = item.car >= 0 ? &l.bake[item.car] : nullptr;
    if (words)
        o.put("its decal service is %s", words);
    else if (c && c->decal.service_read && c->decal.state == kStateBake) {
        o.put("its decal service is baking the stickers");
        if (b->read && b->ready && b->pending)
            o.put(", %zu piece(s) still pending", b->pending);
        else if (b->read && b->ready && b->changed)
            o.put(", a change not yet taken");
    } else if (c && c->request_read)
        o.put("its vehicle request is in state %u %s", unsigned(c->request_state), sl::request_state_text(c->request_state));
    else if (c && c->object_read)
        o.put("its load is %s", th::load_name(c->load));
    else
        o.put("state %u %s, wanted %u %s", item.part.state, th::part_state_name(item.part.state), item.part.wanted,
              th::part_state_name(item.part.wanted));
}

// The distinct paths of the game's "Asset group not found" lines. A path with anything but a game path's characters is
// not kept.
struct Missing {
    size_t got = 0;
    bool more = false;
    char path[kMissingPaths][kPathMax + 1] = {};

    void clear() { *this = Missing{}; }

    static bool names_one(const char *text)
    {
        return text && !std::strncmp(text, "[game] ", 7) && std::strstr(text + 7, "Asset group not found");
    }

    void line(const char *text)
    {
        constexpr const char *kKey = "requested-path=\"";
        if (!names_one(text))
            return;
        const char *at = std::strstr(text + 7, kKey);
        if (!at)
            return;
        at += std::strlen(kKey);
        char found[kPathMax + 1] = {};
        size_t n = 0;
        for (; *at && *at != '"'; at++) {
            const char c = *at;
            const bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                               c == '.' || c == '/' || c == '-';
            if (!plain)
                return;
            if (n < kPathMax)
                found[n++] = c;
        }
        if (*at != '"')
            return;
        if (!n)
            std::snprintf(found, sizeof found, "(an empty path)");
        for (size_t i = 0; i < got; i++)
            if (!std::strcmp(path[i], found))
                return;
        if (got == kMissingPaths)
            more = true;
        else
            std::memcpy(path[got++], found, sizeof found);
    }
};

// The line support quotes; false and an empty line where no change is pending. A car is named before any other object.
// waited_ms 0 leaves the time out.
inline bool summary(const Look &l, const char *scene, const Missing &missing, uint64_t waited_ms, char *out, size_t cap)
{
    stall_order::Out o(out, cap);
    if (!l.read || !l.change)
        return false;
    const Item *first = nullptr;
    for (size_t i = 0; i < l.got; i++)
        if (!first || (l.item[i].kind == Kind::car && first->kind != Kind::car))
            first = &l.item[i];
    o.put("%s waits for ", scene);
    if (first) {
        item_name(o, *first);
        o.put(": ");
        item_wait(o, l, *first);
        o.put(" (%zu object(s) not ready)", l.busy);
    } else
        o.put("%s: every object read is ready (change %u %s)", l.unread ? "something not readable" : "no object", l.change,
              th::transition_name(l.change));
    if (waited_ms)
        o.put(" after %llu s", (unsigned long long)(waited_ms / 1000));
    o.put("; asset groups not found:");
    for (size_t i = 0; i < missing.got; i++)
        o.put("%s %s", i ? "," : "", missing.path[i]);
    if (!missing.got)
        o.put(" none seen");
    if (missing.more)
        o.put(" and more");
    return true;
}

inline size_t text(const Look &l, const Copy &copy, char *out, size_t cap)
{
    stall_order::Out o(out, cap);
    o.put("\n== Front end scene change (any scene's; read while the game runs)\n");
    if (!copy.image.proven) {
        o.put("  not available on this copy\n");
        return o.size();
    }
    if (!l.read) {
        o.put("  the scene manager is not readable\n");
        return o.size();
    }
    o.put("  change +0x20: %u %s, fade required +0x78: %d, fade state: ", l.change, th::transition_name(l.change),
          l.fade_required);
    if (l.fade == th::Fade::read)
        o.put("%u", l.fade_state);
    else
        o.put("%s", l.fade == th::Fade::none ? "no fade object" : "not readable");
    o.put("\n  pending cutscene +0x71a0: %d (does not hold the change)\n", l.cutscene);
    o.put("  pending camera change +0x71b8: ");
    if (l.camera == Camera::pending)
        o.put("\"%s\" (does not hold the change)\n", l.camera_name);
    else
        o.put("%s\n", l.camera == Camera::none     ? "none"
                      : l.camera == Camera::unread ? "not readable"
                                                   : "not available on this copy");
    o.put("  objects not ready: %zu", l.busy);
    if (l.unread)
        o.put(", %zu not readable", l.unread);
    o.put("\n");
    for (size_t i = 0; i < l.got; i++) {
        const Item &item = l.item[i];
        o.put("    ");
        item_name(o, item);
        o.put(": ");
        th::part_detail(o, item.part, copy.image);
        o.put("; waits: ");
        item_wait(o, l, item);
        o.put("\n");
        const Bake *b = item.car >= 0 ? &l.bake[item.car] : nullptr;
        if (!b || !b->read)
            continue;
        o.put("      decal component 0x%llx: ready +0x1a9 %u, changed +0x1a8 %u, pending +0x190: %zu\n",
              (unsigned long long)b->component, unsigned(b->ready), unsigned(b->changed), b->pending);
        for (size_t k = 0; k < b->pending && k < kShownPieces; k++) {
            const Piece &p = b->piece[k];
            if (!p.read) {
                o.put("        piece #%zu: not readable\n", k);
                continue;
            }
            o.put("        piece #%zu: flag +0x18 %u, object 0x%llx", k, unsigned(p.flag), (unsigned long long)p.object);
            if (p.vtable >= copy.image.base && p.vtable - copy.image.base < copy.image.size)
                o.put(", class F1_25.exe+0x%llx", (unsigned long long)(p.vtable - copy.image.base));
            o.put("\n");
        }
    }
    if (l.got < l.busy)
        o.put("    (%zu more not ready)\n", l.busy - l.got);
    return o.size();
}

enum class Result { nothing, report, passed };

// Takes every look at the manager, from one thread. A look that could not read the manager changes nothing.
class Wait {
public:
    Result look(const Look &l, const Copy &copy, const char *scene, uint64_t now)
    {
        if (!l.read)
            return Result::nothing;
        if (!l.change) {
            const bool was_long = since_ && now - since_ >= kPendingMs;
            if (was_long)
                passed_ms_ = now - since_;
            since_ = 0;
            seen_count_ = 0;
            return was_long ? Result::passed : Result::nothing;
        }
        if (!since_) {
            since_ = now;
            reports_ = 0;
            seen_count_ = 0;
            last_[0] = 0;
        }
        std::snprintf(scene_, sizeof scene_, "%s", scene);
        Seen next[kItems];
        uint64_t signature = l.change;
        bool settled = false;
        stall_order::Out names(l.got ? last_ : nullptr, sizeof last_);
        for (size_t i = 0; i < l.got; i++) {
            const Item &item = l.item[i];
            Seen &s = next[i];
            s.key = uint64_t(item.kind) << 48 | uint64_t(item.single) << 40 | uint64_t(item.index) << 16 | uint16_t(item.part.id);
            s.since = now;
            for (size_t k = 0; k < seen_count_; k++)
                if (seen_[k].key == s.key)
                    s.since = seen_[k].since;
            if (now - s.since >= kPendingMs) {
                settled = true;
                const th::Car *c = item.car >= 0 ? &l.cars[item.car] : nullptr;
                const Bake *b = item.car >= 0 ? &l.bake[item.car] : nullptr;
                for (uint64_t v :
                     {s.key, uint64_t(b && b->read ? b->pending : 0), uint64_t(b && b->read ? b->changed : 0),
                      uint64_t(item.part.state), uint64_t(item.part.wanted), uint64_t(c && c->object_read ? c->load : 0xff),
                      uint64_t(c && c->request_read ? c->request_state : 0xff),
                      uint64_t(c && c->decal.service_read ? c->decal.state : 0xff)})
                    signature = (signature ^ v) * 1099511628211u;
            }
            if (i < 4) {
                names.put("%s", i ? ", " : "");
                item_name(names, item);
                if (item.part.vtable_read && item.part.vtable >= copy.image.base &&
                    item.part.vtable - copy.image.base < copy.image.size)
                    names.put(" of class F1_25.exe+0x%llx", (unsigned long long)(item.part.vtable - copy.image.base));
            }
        }
        for (size_t i = 0; i < l.got; i++)
            seen_[i] = next[i];
        seen_count_ = l.got;
        now_signature_ = signature;
        if (now - since_ < kPendingMs || reports_ >= kReportsPerChange || total_ >= kMaxReports)
            return Result::nothing;
        if (!reports_ || (settled && signature != signature_ && now - taken_at_ >= kGapMs))
            return Result::report;
        return Result::nothing;
    }

    void taken(uint64_t now)
    {
        reports_++;
        total_++;
        taken_at_ = now;
        signature_ = now_signature_;
    }

    // Forgets the change being timed: a running session has no front end.
    void reset()
    {
        since_ = 0;
        seen_count_ = 0;
    }

    int index() const { return reports_ + 1; }

    uint64_t pending(uint64_t now) const { return since_ ? now - since_ : 0; }

    size_t passed_line(char *out, size_t cap) const
    {
        stall_order::Out o(out, cap);
        o.put("[stall] scene change got through after %llu s (%s); last not ready: %s", (unsigned long long)(passed_ms_ / 1000),
              scene_, last_[0] ? last_ : "no object was seen");
        return o.size();
    }

private:
    struct Seen {
        uint64_t key = 0, since = 0;
    };
    Seen seen_[kItems] = {};
    size_t seen_count_ = 0;
    uint64_t since_ = 0, passed_ms_ = 0, taken_at_ = 0, signature_ = 0, now_signature_ = 0;
    int reports_ = 0, total_ = 0;
    char last_[320] = {};
    char scene_[32] = {};
};

}
