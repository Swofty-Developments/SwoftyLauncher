#pragma once

#include "core/guards/engine/phys_list_logic.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace runtime::phys_island {

constexpr uintptr_t CONSTRAINT_HEAD = 0x0, CONSTRAINT_TAIL = 0x8, BODY_TAIL = 0x18;
constexpr uintptr_t BODY_COUNT = 0x40, CONSTRAINT_COUNT = 0x44, CONSTRAINT_NEXT = 0x18;
constexpr uintptr_t CONSTRAINT_BODY_A = 0x8, CONSTRAINT_BODY_B = 0x10, CONSTRAINT_SINGLE = 0x30, CONSTRAINT_FLAGS = 0x32;
constexpr uintptr_t CONSTRAINT_OBJECT_A = 0x38, CONSTRAINT_OBJECT_B = 0x40, OBJECT_FLAGS = 0x171;
constexpr uintptr_t BODY_PARENT = 0x30, BODY_STAMP = phys_list::BODY_STAMP;
constexpr size_t CAP = 8192;

struct List {
    uintptr_t head, tail, count, next;
};

constexpr List CONSTRAINTS{CONSTRAINT_HEAD, CONSTRAINT_TAIL, CONSTRAINT_COUNT, CONSTRAINT_NEXT};
constexpr List BODIES{phys_list::ISLAND_HEAD, BODY_TAIL, BODY_COUNT, phys_list::ISLAND_NEXT};

struct Result {
    uint32_t counted = 0, reached = 0;
    bool lowered = false, looped = false;
    uintptr_t repeated = 0;
    bool hit() const { return lowered || looped; }
};

inline uintptr_t load(uintptr_t at) { return *reinterpret_cast<const uintptr_t *>(at); }

inline void store(uintptr_t at, uintptr_t v) { *reinterpret_cast<uintptr_t *>(at) = v; }

inline Result trim(uintptr_t island, const List &l)
{
    uint32_t *count = reinterpret_cast<uint32_t *>(island + l.count);
    const uintptr_t head = load(island + l.head);
    uintptr_t n = head, last = 0;
    size_t reached = 0;
    while (n && reached < CAP) {
        last = n;
        reached++;
        n = load(n + l.next);
    }
    Result r;
    r.counted = *count;
    r.reached = uint32_t(reached);
    if (n) {
        auto step = [&l](uintptr_t at) { return load(at + l.next); };
        const phys_list::Cycle cy = phys_list::find_cycle(head, step, CAP * 16);
        if (!cy.found)
            return r;
        r.repeated = load(cy.closing + l.next);
        store(cy.closing + l.next, 0);
        r.looped = true;
        r.reached = uint32_t(cy.tail + cy.loop);
        last = cy.closing;
    }
    if (r.counted > r.reached) {
        *count = r.reached;
        r.lowered = true;
    }
    if (r.hit())
        store(island + l.tail, last);
    return r;
}

struct Island {
    Result constraints, bodies;
    bool hit() const { return constraints.hit() || bodies.hit(); }
};

inline Island trim_island(uintptr_t island) { return {trim(island, CONSTRAINTS), trim(island, BODIES)}; }

struct End {
    uint64_t body = 0, parent = 0, object = 0;
    uint32_t stamp = 0;
    uint8_t flags = 0;
};

struct Constraint {
    uint64_t at = 0;
    uint8_t single = 0, flags = 0;
    End a, b;
};

template <class Read> Constraint describe_constraint(uint64_t at, Read read, void *ctx = nullptr)
{
    auto get = [&](uint64_t from, auto &out) {
        if (!from || !read(from, &out, sizeof out, ctx))
            out = {};
    };
    auto end = [&](End &e, uintptr_t body, uintptr_t object) {
        get(at + body, e.body);
        get(at + object, e.object);
        if (e.body) {
            get(e.body + BODY_PARENT, e.parent);
            get(e.body + BODY_STAMP, e.stamp);
        }
        if (e.object)
            get(e.object + OBJECT_FLAGS, e.flags);
    };
    Constraint c;
    c.at = at;
    get(at + CONSTRAINT_SINGLE, c.single);
    get(at + CONSTRAINT_FLAGS, c.flags);
    end(c.a, CONSTRAINT_BODY_A, CONSTRAINT_OBJECT_A);
    end(c.b, CONSTRAINT_BODY_B, CONSTRAINT_OBJECT_B);
    return c;
}

class Tally {
public:
    struct Verdict {
        bool log = false, repeat = false;
        uint64_t constraints = 0, bodies = 0;
    };

    Verdict hit(const Island &i, uint64_t session)
    {
        Verdict v;
        v.constraints = constraint_hits.fetch_add(i.constraints.hit()) + i.constraints.hit();
        v.bodies = body_hits.fetch_add(i.bodies.hit()) + i.bodies.hit();
        v.log = logged_in.exchange(session) != session;
        v.repeat = i.constraints.looped && repeated_in.exchange(session) != session;
        return v;
    }

    bool total(uint64_t &constraints, uint64_t &bodies)
    {
        constraints = constraint_hits.load();
        bodies = body_hits.load();
        return (constraints || bodies) && !told.exchange(true);
    }

private:
    std::atomic<uint64_t> constraint_hits{0}, body_hits{0}, logged_in{~uint64_t(0)}, repeated_in{~uint64_t(0)};
    std::atomic<bool> told{false};
};

}
