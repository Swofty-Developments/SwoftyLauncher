#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace runtime::ui_root_children {

constexpr uintptr_t ITEM_ROOT = 0x10, ITEM_TREE = 0x39, WALKER_SLOTS = 0x88;
constexpr uintptr_t NODE_CHILDREN = 0x178, VEC_BEGIN = 0x8, VEC_END = 0x10, NODE_SLOT = 0x1a8;
constexpr uint8_t NO_TREE = 0xf;
constexpr size_t SLOT_BYTES = 16;
constexpr size_t COUNTED = 256;
constexpr size_t MAX_SLOTS = 1 << 20;
constexpr size_t MAX_NODES = 1 << 17;

struct Result {
    size_t cleared = 0;
    size_t widest = 0;
    uintptr_t root = 0;
    int tree = -1;
};

inline uintptr_t slot_node(uintptr_t slot)
{
    uint64_t word = *reinterpret_cast<const uint64_t *>(slot);
    return slot + uintptr_t(static_cast<int64_t>(word << 29) >> 25);
}

template <class Readable> bool load(Readable readable, uintptr_t at, uintptr_t &out)
{
    if (!readable(at, sizeof out))
        return false;
    out = *reinterpret_cast<const uintptr_t *>(at);
    return true;
}

template <class Readable> bool clear_slot(Readable readable, uintptr_t node, uintptr_t slots)
{
    uintptr_t slot = 0;
    if (!load(readable, node + NODE_SLOT, slot) || slot < slots)
        return false;
    uintptr_t at = slot - slots;
    if (at % SLOT_BYTES || at / SLOT_BYTES >= MAX_SLOTS || !readable(slot, SLOT_BYTES) || slot_node(slot) != node)
        return false;
    *reinterpret_cast<uintptr_t *>(node + NODE_SLOT) = 0;
    return true;
}

template <class Readable> size_t children(Readable readable, uintptr_t node, uintptr_t &begin)
{
    uintptr_t vec = 0, end = 0;
    if (!load(readable, node + NODE_CHILDREN, vec) || !vec || !load(readable, vec + VEC_BEGIN, begin) ||
        !load(readable, vec + VEC_END, end))
        return 0;
    if (!begin || end <= begin || (end - begin) % sizeof(uintptr_t))
        return 0;
    size_t n = (end - begin) / sizeof(uintptr_t);
    return n <= MAX_NODES && readable(begin, end - begin) ? n : 0;
}

template <class Readable> Result release(Readable readable, uintptr_t walker, uintptr_t item)
{
    Result r;
    if (!readable(item + ITEM_TREE, 1))
        return r;
    uint8_t tree = *reinterpret_cast<const uint8_t *>(item + ITEM_TREE);
    if (tree >= NO_TREE)
        return r;
    uintptr_t slots = 0, root = 0;
    if (!load(readable, walker + WALKER_SLOTS + tree * sizeof(uintptr_t), slots) || !slots ||
        !load(readable, item + ITEM_ROOT, root) || !root)
        return r;
    r.tree = tree;
    r.root = root;

    struct Node {
        uintptr_t at;
        bool uncounted;
    };
    std::vector<Node> pending{{root, false}};
    size_t seen = 1;
    while (!pending.empty()) {
        Node node = pending.back();
        pending.pop_back();
        if (node.uncounted && clear_slot(readable, node.at, slots))
            r.cleared++;
        uintptr_t begin = 0;
        size_t n = children(readable, node.at, begin);
        if (n > r.widest)
            r.widest = n;
        size_t counted = n % COUNTED;
        for (size_t i = 0; i < n && seen < MAX_NODES; i++) {
            uintptr_t child = reinterpret_cast<const uintptr_t *>(begin)[i];
            if (!child)
                continue;
            pending.push_back({child, node.uncounted || i >= counted});
            seen++;
        }
    }
    return r;
}

}
