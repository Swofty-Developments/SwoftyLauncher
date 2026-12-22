// Host-native unit test for the core's UI root children guard (native/src/core/guards/engine/ui_root_children_logic.hpp).
// Built and run by native/test/run_tests.sh ui_root_children.

#include "core/guards/engine/ui_root_children_logic.hpp"

#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace rc = runtime::ui_root_children;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

struct Vec {
    void *alloc;
    uintptr_t *begin, *end;
};

struct Element {
    alignas(16) unsigned char bytes[0x1b0] = {};
    std::vector<uintptr_t> children;
    Vec vec{};

    uintptr_t at() const { return reinterpret_cast<uintptr_t>(bytes); }
    uintptr_t slot() const { return *reinterpret_cast<const uintptr_t *>(bytes + rc::NODE_SLOT); }
    void set(uintptr_t offset, uintptr_t v) { *reinterpret_cast<uintptr_t *>(bytes + offset) = v; }
};

struct Tree {
    struct alignas(16) Slot {
        uint64_t word, rest;
    };

    std::vector<std::unique_ptr<Element>> elements;
    std::vector<Slot> slots;
    alignas(16) unsigned char walker[0x200] = {};
    alignas(16) unsigned char item[0x40] = {};

    Element *add(Element *parent)
    {
        elements.push_back(std::make_unique<Element>());
        Element *e = elements.back().get();
        if (parent)
            parent->children.push_back(e->at());
        return e;
    }

    std::vector<Element *> add(Element *parent, size_t n)
    {
        std::vector<Element *> out;
        for (size_t i = 0; i < n; i++)
            out.push_back(add(parent));
        return out;
    }

    void flatten(uint8_t id = 3)
    {
        slots.assign(elements.size(), {});
        for (size_t i = 0; i < elements.size(); i++) {
            Element &e = *elements[i];
            uintptr_t slot = reinterpret_cast<uintptr_t>(&slots[i]);
            int64_t back = static_cast<int64_t>(e.at() - slot) >> 4;
            slots[i].word = (uint64_t(back) & 0xfffffffffull) | (0x5ull << 36) | (0x7fffull << 49);
            e.set(rc::NODE_SLOT, slot);
            if (e.children.empty())
                continue;
            e.vec = {nullptr, e.children.data(), e.children.data() + e.children.size()};
            e.set(rc::NODE_CHILDREN, reinterpret_cast<uintptr_t>(&e.vec));
        }
        uintptr_t buffer = reinterpret_cast<uintptr_t>(slots.data()), root = elements[0]->at();
        std::memcpy(walker + rc::WALKER_SLOTS + id * sizeof buffer, &buffer, sizeof buffer);
        std::memcpy(item + rc::ITEM_ROOT, &root, sizeof root);
        item[rc::ITEM_TREE] = id;
    }

    rc::Result release()
    {
        return rc::release([](uintptr_t, size_t) { return true; }, reinterpret_cast<uintptr_t>(walker),
                           reinterpret_cast<uintptr_t>(item));
    }
};

static size_t kept(const std::vector<Element *> &elements)
{
    size_t n = 0;
    for (Element *e : elements)
        n += e->slot() != 0;
    return n;
}

static void wide(size_t n, size_t left_out, const char *what)
{
    Tree t;
    Element *root = t.add(nullptr);
    auto children = t.add(root, n);
    t.flatten();
    rc::Result r = t.release();
    size_t counted = n % rc::COUNTED;
    bool split = root->slot() != 0;
    for (size_t i = 0; i < n; i++)
        split = split && (children[i]->slot() != 0) == (i < counted);
    expect(r.cleared == left_out && r.widest == n && r.tree == 3 && split, what);
}

int main()
{
    wide(255, 0, "255 children are all counted and nothing is written");
    wide(256, 256, "256 children count as none, so all are cleared");
    wide(257, 256, "257 children count as one, so 256 are cleared");
    wide(600, 512, "600 children count as 88, so 512 are cleared");

    {
        Tree t;
        Element *root = t.add(nullptr);
        auto top = t.add(root, 303);
        auto under_counted = t.add(top[0], 260);
        auto under_left_out = t.add(top[100], 10);
        auto deeper = t.add(under_counted[200], 2);
        t.flatten();
        rc::Result r = t.release();
        expect(r.cleared == 256 + 256 + 2 + 10 && r.widest == 303,
               "a wide parent inside a wide parent: both tails and everything below them are cleared");
        expect(kept(top) == 47, "the outer parent keeps its 47 counted children for the game");
        expect(kept(under_counted) == 4, "the counted inner parent keeps its 4 counted children");
        expect(kept(under_left_out) == 0 && kept(deeper) == 0, "subtrees of left out elements are cleared");
    }

    {
        Tree t;
        Element *root = t.add(nullptr);
        Element *a = t.add(root);
        Element *b = t.add(a);
        auto children = t.add(b, 300);
        t.flatten();
        expect(t.release().cleared == 256 && kept(children) == 44, "a wide parent is found at depth");
    }

    {
        Tree t;
        Element *root = t.add(nullptr);
        auto children = t.add(root, 300);
        t.flatten();
        Tree::Slot foreign{};
        children[50]->set(rc::NODE_SLOT, reinterpret_cast<uintptr_t>(&foreign));
        children[51]->set(rc::NODE_SLOT, children[52]->slot());
        rc::Result r = t.release();
        expect(r.cleared == 254 && children[50]->slot() && children[51]->slot(),
               "a pointer that is not this element's slot in this tree is left alone");
    }

    {
        Tree t;
        Element *root = t.add(nullptr);
        auto children = t.add(root, 300);
        t.flatten();
        t.item[rc::ITEM_TREE] = rc::NO_TREE;
        expect(t.release().cleared == 0 && kept(children) == 300, "an unregistered root is not touched");
    }

    {
        Tree t;
        Element *root = t.add(nullptr);
        auto children = t.add(root, 300);
        t.flatten();
        root->vec.end = root->vec.begin - 1;
        expect(t.release().cleared == 0, "a child list that ends before it begins is not read");
        root->vec.end = root->vec.begin + rc::MAX_NODES + 1;
        expect(t.release().cleared == 0 && kept(children) == 300, "a child list past the cap is not read");
    }

    {
        Tree t;
        Element *root = t.add(nullptr);
        auto children = t.add(root, 300);
        t.flatten();
        uintptr_t vec = reinterpret_cast<uintptr_t>(&root->vec);
        rc::Result r = rc::release([vec](uintptr_t p, size_t) { return p < vec || p >= vec + sizeof(Vec); },
                                   reinterpret_cast<uintptr_t>(t.walker), reinterpret_cast<uintptr_t>(t.item));
        expect(r.cleared == 0 && kept(children) == 300, "an unreadable child list is not read");
    }

    return failed ? 1 : 0;
}
