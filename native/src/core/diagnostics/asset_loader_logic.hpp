#pragma once

#include "core/diagnostics/crash/stall_order_logic.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

// The game's asset file loader and the PC's memory, for the load-stall report (asset_loader.cpp).
//
// A global holds the resource module and its +0x58 the loader (Game_EgoErpLoader). The loader's thread "NeERPLoader" steps
// through +0x3f0: 1 reads a file, 2 waits and then tries the same resource again, 3 has nothing in hand, 4 is a failed read.
//
// State 2 without a swap (+0x3f8) waits for the temporary memory (+0x0, EGO_ERP_TEMP): it has no room for the pieces of the
// resource at +0x368. With a swap, the request at +0x3f8 names the resource at its +0x8. While that resource's status (+0x22)
// is not 0, its old data is still being released; once it is 0, the swap waits for the same temporary memory. The game takes
// all pieces of a resource or none, and writes no line while it waits.
//
// A message that wakes the loader while the old data is still being released makes it 0. A swap that ends with the message
// that its memory is there makes it 3. Neither takes the next request from the list +0x318..+0x320. A request goes to that
// list while a file (+0x330) or a swap is in hand, and else starts at once, so a list that is not empty with nothing in hand
// stays as it is until another request comes.
//
// A file in hand has its resources at +0x18 (+0x10 of them, +0x30 done, +0x358 of the loader is the one in work). Files read
// whose resources are not all made yet are at +0x3d0..+0x3d8. A resource has +0x20 pieces of 0x20 bytes from +0x38: memory,
// size (+0x8), kind (+0x10) and alignment (+0x14); the kinds 'temp', 'tmp0' and 'tmp1' go to the temporary memory.
//
// The temporary memory's size is +0xd8, its use +0x110 and +0x120 together (up to 16 KB too much on one kind of heap), and its
// largest free piece is in the root of the free tree (+0xf8), less the game's header (+0x108). It is not made before its first
// use (+0x128).
//
// The fifteen functions these fields were read from are the same, apart from call targets and rip-relative displacements, on
// Steam 1.0.141 (KB), EA App 1.0.141, Steam 1.0.145 and EA App 1.0.145.

namespace runtime::asset_loader {

// mov rax, [module]; mov rcx, [rax+18h]; lea rdx, ..; xor r9d, r9d; call ..; mov rax, rsi; add rsp, 20h
constexpr const char *kPattern =
    "48 8B 05 ?? ?? ?? ?? 48 8B 48 18 48 8D 15 ?? ?? ?? ?? 45 31 C9 E8 ?? ?? ?? ?? 48 89 F0 48 83 C4 20";
constexpr uint64_t kKbModule = 0x6ca5e28;

constexpr uint64_t kLoader = 0x58;

constexpr uint64_t kTemp = 0x0;
constexpr uint64_t kThread = 0x210;
constexpr uint64_t kQueue = 0x318;
constexpr uint64_t kQueueEnd = 0x320;
constexpr uint64_t kFile = 0x330;
constexpr uint64_t kIndex = 0x358;
constexpr uint64_t kBlocked = 0x368;
constexpr uint64_t kPending = 0x3d0;
constexpr uint64_t kPendingEnd = 0x3d8;
constexpr uint64_t kState = 0x3f0;
constexpr uint64_t kSwap = 0x3f8;
constexpr uint64_t kSwapResource = 0x8;

constexpr uint64_t kResources = 0x10;
constexpr uint64_t kResourceList = 0x18;
constexpr uint64_t kDone = 0x30;

constexpr uint64_t kResourceName = 0x8;
constexpr uint64_t kPieces = 0x20;
constexpr uint64_t kStatus = 0x22;
constexpr uint64_t kPiece = 0x38;
constexpr uint64_t kPieceStep = 0x20;
constexpr uint64_t kPieceSize = 0x8;
constexpr uint64_t kPieceKind = 0x10;

constexpr uint64_t kHeapSize = 0xd8;
constexpr uint64_t kHeapTree = 0xf8;
constexpr uint64_t kHeapHeader = 0x108;
constexpr uint64_t kHeapUsed = 0x110;
constexpr uint64_t kHeapUsedMore = 0x120;
constexpr uint64_t kHeapMade = 0x128;

constexpr uint32_t kStopped = 0, kReading = 1, kWaiting = 2, kIdle = 3, kFailed = 4;
constexpr size_t kMaxPending = 4;
constexpr size_t kNameMax = 96;

struct Files {
    bool read = false;
    uint64_t total = 0;
};

struct File {
    bool read = false;
    uint32_t resources = 0, done = 0;
};

struct Heap {
    bool read = false, made = false;
    uint64_t size = 0, used = 0, largest = 0;
};

struct Blocked {
    bool sized = false;
    char name[kNameMax + 1] = {};
    size_t pieces = 0;
    uint64_t sum = 0, biggest = 0;
};

enum Wait : uint8_t { Unknown, Room, SwapRoom, SwapRelease };

struct Loader {
    bool read = false;
    uint32_t state = 0;
    uint64_t swap = 0, thread = 0;
    unsigned long thread_id = 0;
    Files queue, pending;
    File file, waiting[kMaxPending];
    bool file_read = false, in_hand = false;
    size_t shown = 0;
    Heap heap;
    Wait wait = Unknown;
    Blocked blocked;
};

template <class T, class Read> bool fetch(Read &read, uint64_t at, T &v)
{
    return at && at + sizeof(T) > at && read(at, &v, sizeof(T));
}

template <class Read> Files files(Read &read, uint64_t from, uint64_t to, uint64_t &begin)
{
    Files f;
    uint64_t end = 0;
    f.read = fetch(read, from, begin) && fetch(read, to, end) && end >= begin && (end - begin) % 8 == 0;
    f.total = f.read ? (end - begin) / 8 : 0;
    return f;
}

template <class Read> File file(Read &read, uint64_t at)
{
    File f;
    f.read = fetch(read, at + kResources, f.resources) && fetch(read, at + kDone, f.done);
    return f;
}

template <class Read> Heap heap(Read &read, uint64_t at)
{
    Heap h;
    uint8_t made = 0;
    uint64_t more = 0, tree = 0, header = 0, free = 0;
    if (!fetch(read, at + kHeapMade, made))
        return h;
    if (!made) {
        h.read = true;
        return h;
    }
    h.made = true;
    h.read = fetch(read, at + kHeapSize, h.size) && fetch(read, at + kHeapUsed, h.used) &&
             fetch(read, at + kHeapUsedMore, more) && fetch(read, at + kHeapTree, tree) &&
             fetch(read, at + kHeapHeader, header) && (!tree || fetch(read, tree + 8, free));
    h.used += more;
    free = uint32_t(free >> 0x1c) & 0xfffffff0u;
    uint64_t lost = header + ((header + 15) & ~uint64_t(15)) + 16;
    h.largest = free > lost ? free - lost : 0;
    return h;
}

inline bool temporary(uint32_t kind) { return kind == 0x706d6574 || kind == 0x30706d74 || kind == 0x31706d74; }

template <class Read> void read_name(Read &read, uint64_t at, Blocked &b)
{
    size_t n = 0;
    if (at)
        for (char c = 0; n < kNameMax && fetch(read, at + n, c) && c; n++)
            b.name[n] = c >= 0x20 && c < 0x7f ? c : '?';
    b.name[n] = 0;
}

template <class Read> void read_pieces(Read &read, uint64_t resource, Blocked &b)
{
    uint8_t pieces = 0;
    if (!fetch(read, resource + kPieces, pieces))
        return;
    for (uint64_t i = 0; i < pieces; i++) {
        uint64_t at = resource + kPiece + i * kPieceStep, size = 0;
        uint32_t kind = 0;
        if (!fetch(read, at + kPieceSize, size) || !fetch(read, at + kPieceKind, kind))
            return;
        if (!temporary(kind))
            continue;
        b.pieces++;
        b.sum += size;
        b.biggest = std::max(b.biggest, size);
    }
    b.sized = true;
}

// The resource at +0x368, and its pieces when the file in hand still names the same resource.
template <class Read> Blocked blocked(Read &read, uint64_t loader, uint64_t in_hand)
{
    Blocked b;
    uint64_t head[2] = {}, same[2] = {}, index = 0, list = 0, resource = 0;
    if (!fetch(read, loader + kBlocked, head))
        return b;
    read_name(read, head[1], b);
    if (in_hand && fetch(read, loader + kIndex, index) && index < 0x100000 && fetch(read, in_hand + kResourceList, list) &&
        list && fetch(read, list + index * 8, resource) && resource && fetch(read, resource, same) &&
        std::memcmp(head, same, sizeof head) == 0)
        read_pieces(read, resource, b);
    return b;
}

template <class Read> Wait swap_wait(Read &read, uint64_t swap, Blocked &b)
{
    uint64_t resource = 0, name = 0;
    uint8_t status = 0;
    if (!fetch(read, swap + kSwapResource, resource) || !resource || !fetch(read, resource + kStatus, status))
        return Unknown;
    if (fetch(read, resource + kResourceName, name))
        read_name(read, name, b);
    if (status)
        return SwapRelease;
    read_pieces(read, resource, b);
    return SwapRoom;
}

// Reads the loader behind the module global. A field that is not readable leaves its part unread.
template <class Read> void capture(Read &&read, uint64_t global, Loader &l)
{
    l = Loader{};
    uint64_t module = 0, at = 0, temp = 0, in_hand = 0, begin = 0;
    if (!fetch(read, global, module) || !module || !fetch(read, module + kLoader, at) || !at ||
        !fetch(read, at + kState, l.state) || l.state > kFailed || !fetch(read, at + kSwap, l.swap))
        return;
    l.read = true;
    fetch(read, at + kThread, l.thread);
    l.queue = files(read, at + kQueue, at + kQueueEnd, begin);
    l.file_read = fetch(read, at + kFile, in_hand);
    l.in_hand = l.file_read && in_hand;
    if (l.in_hand)
        l.file = file(read, in_hand);
    l.pending = files(read, at + kPending, at + kPendingEnd, begin);
    for (uint64_t i = 0; i < l.pending.total && l.shown < kMaxPending; i++) {
        uint64_t info = 0;
        if (!fetch(read, begin + i * 8, info) || !info)
            break;
        l.waiting[l.shown++] = file(read, info);
    }
    if (fetch(read, at + kTemp, temp) && temp)
        l.heap = heap(read, temp);
    if (l.swap)
        l.wait = swap_wait(read, l.swap, l.blocked);
    else if (l.state == kWaiting) {
        l.wait = Room;
        l.blocked = blocked(read, at, in_hand);
    }
}

inline const char *state_text(const Loader &l)
{
    switch (l.state) {
    case kStopped:
        return l.swap ? "stands still after a look at a swap that was not ready" : "stands still";
    case kReading:
        return "reads a file";
    case kWaiting:
        switch (l.wait) {
        case Room:
            return "waits for room in its temporary memory";
        case SwapRoom:
            return "waits for room in its temporary memory, to swap a resource";
        case SwapRelease:
            return "waits for the old data of a resource it swaps";
        default:
            return "waits, the reason is not readable";
        }
    case kIdle:
        return "has nothing in hand";
    case kFailed:
        return "had a failed read";
    default:
        return "not known";
    }
}

// Requests in the list and nothing in hand: the loader takes none of them before another request comes.
inline bool left_behind(const Loader &l) { return l.file_read && !l.in_hand && !l.swap && l.queue.read && l.queue.total; }

inline double mib(uint64_t bytes) { return double(bytes) / (1024.0 * 1024.0); }
inline double gib(uint64_t bytes) { return mib(bytes) / 1024.0; }

inline void files_text(stall_order::Out &o, const char *what, const Files &f)
{
    if (f.read)
        o.put("; %s %llu", what, (unsigned long long)f.total);
    else
        o.put("; %s not readable", what);
}

inline void file_text(stall_order::Out &o, const File &f)
{
    if (f.read)
        o.put("%u of %u", f.done, f.resources);
    else
        o.put("not readable");
}

inline void text(stall_order::Out &o, const Loader &l)
{
    if (!l.read) {
        o.put("  asset loader: not readable\n");
        return;
    }
    o.put("  asset loader: state %u (%s)", l.state, state_text(l));
    if (l.thread_id)
        o.put(", thread %lu", l.thread_id);
    files_text(o, "waiting requests", l.queue);
    files_text(o, "files read but not finished", l.pending);
    o.put("\n");
    if (l.in_hand) {
        o.put("    file in hand: resources done ");
        file_text(o, l.file);
        o.put("\n");
    }
    if (l.shown) {
        o.put("    not finished: resources done ");
        for (size_t i = 0; i < l.shown; i++) {
            if (i)
                o.put(", ");
            file_text(o, l.waiting[i]);
        }
        if (l.shown < l.pending.total)
            o.put(" (%llu more not shown)", (unsigned long long)(l.pending.total - l.shown));
        o.put("\n");
    }
    if (left_behind(l))
        o.put("    requests wait although nothing is in hand: none is taken before another request comes\n");
    if (l.wait != Unknown && (l.blocked.name[0] || l.blocked.sized)) {
        o.put("    waits with resource %s", l.blocked.name[0] ? l.blocked.name : "(no name)");
        if (l.blocked.sized)
            o.put(", temporary pieces %zu, together %.2f MB, biggest %.2f MB", l.blocked.pieces, mib(l.blocked.sum),
                  mib(l.blocked.biggest));
        o.put("\n");
    }
    if (!l.heap.read)
        o.put("    temporary memory: not readable\n");
    else if (!l.heap.made)
        o.put("    temporary memory: not made yet\n");
    else
        o.put("    temporary memory: %.2f of %.2f MB used, largest free piece %.2f MB\n", mib(l.heap.used), mib(l.heap.size),
              mib(l.heap.largest));
}

// One process of the PC while its memory is summed. No name is kept: the report holds sums only.
struct Process {
    enum Kind : uint8_t { other, launcher, webview };
    unsigned long pid = 0, parent = 0;
    Kind kind = other;
};

inline bool begins(const char *name, const char *with)
{
    for (; *with; name++, with++)
        if ((*name >= 'A' && *name <= 'Z' ? char(*name + 32) : *name) != *with)
            return false;
    return true;
}

inline Process::Kind kind_of(const char *exe)
{
    if (begins(exe, "swofty") || begins(exe, "f1op"))
        return Process::launcher;
    return begins(exe, "msedgewebview2.exe") ? Process::webview : Process::other;
}

// A web view counts as the launcher's when the launcher, or a web view that counts, started it.
inline void adopt(Process *p, size_t n)
{
    for (bool more = true; more;) {
        more = false;
        for (size_t i = 0; i < n; i++) {
            if (p[i].kind != Process::webview)
                continue;
            for (size_t k = 0; k < n && p[i].kind == Process::webview; k++)
                if (p[k].kind == Process::launcher && p[k].pid == p[i].parent)
                    p[i].kind = Process::launcher, more = true;
        }
    }
}

struct Memory {
    bool system = false, game_read = false, launcher_read = false;
    uint64_t limit = 0, free = 0, game = 0, launcher = 0;
    size_t processes = 0, unread = 0;
};

inline void text(stall_order::Out &o, const Memory &m)
{
    if (!m.system) {
        o.put("  memory: not readable\n");
        return;
    }
    uint64_t used = m.limit > m.free ? m.limit - m.free : 0, known = 0;
    o.put("  memory Windows has promised: %.1f of %.1f GB", gib(used), gib(m.limit));
    if (m.game_read) {
        o.put("; game %.1f GB", gib(m.game));
        known += m.game;
    } else
        o.put("; game not readable");
    if (!m.launcher_read)
        o.put(", launcher not readable");
    else if (!m.processes)
        o.put(", launcher not seen");
    else {
        o.put(", launcher with its helpers %.1f GB (%zu processes", gib(m.launcher), m.processes);
        if (m.unread)
            o.put(", %zu not readable", m.unread);
        o.put(")");
        known += m.launcher;
    }
    if (m.game_read && m.launcher_read && m.processes)
        o.put(", everything else %.1f GB", gib(used > known ? used - known : 0));
    o.put("\n");
}

}
