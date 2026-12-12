#include "core/capacity/replay_chunks_logic.hpp"

#include <cassert>
#include <cstdint>
#include <cstring>
#include <vector>

namespace rc = swofty_core::capacity::replay_chunks;

namespace {

struct Frame {
    std::vector<uint8_t> parent;
    std::vector<uint8_t> companion[rc::COMPANIONS];
};

Frame write_frame(rc::Writer &w, const rc::Sizes &s, const std::vector<uint8_t> &state)
{
    Frame f;
    const rc::WritePlan p = w.parent(s, state.size(), rc::starts_with_magic(state.data(), state.size()));
    if (p.how == rc::Write::plain) {
        f.parent = state;
    } else {
        rc::Header h{rc::MAGIC, uint32_t(state.size()), w.seq, uint16_t(p.chunks), s.pages()};
        f.parent.resize(rc::HEADER);
        std::memcpy(f.parent.data(), &h, rc::HEADER);
        if (p.how == rc::Write::chunked) {
            const rc::Slice first = rc::slice_of(s, state.size(), 0);
            f.parent.insert(f.parent.end(), state.begin(), state.begin() + first.length);
        }
    }
    assert(f.parent.size() <= s.limit);
    for (uint32_t part = 1; part <= rc::COMPANIONS; ++part) {
        if (!w.companion(part))
            continue;
        const rc::Slice slice = rc::slice_of(s, state.size(), part);
        rc::Tag t{w.seq, part};
        auto &c = f.companion[part - 1];
        c.resize(rc::TAG);
        std::memcpy(c.data(), &t, rc::TAG);
        c.insert(c.end(), state.begin() + slice.offset, state.begin() + slice.offset + slice.length);
        assert(c.size() <= s.limit);
    }
    return f;
}

enum class Result { stock, applied, kept };

Result read_frame(rc::Assembly &a, const Frame &f, std::vector<uint8_t> &out, int skip = -1)
{
    std::vector<uint8_t> assembled;
    const rc::Step p = a.parent(f.parent.data(), f.parent.size());
    if (p == rc::Step::stock) {
        out = f.parent;
        return Result::stock;
    }
    if (p == rc::Step::dropped)
        return Result::kept;
    assembled.assign(a.total, 0);
    const rc::Slice first = rc::slice_of(a.sizes, a.total, 0);
    std::memcpy(assembled.data(), f.parent.data() + rc::HEADER, first.length);
    if (p == rc::Step::apply) {
        out = assembled;
        return Result::applied;
    }
    Result r = Result::kept;
    for (int i = 0; i < int(rc::COMPANIONS); ++i) {
        if (i == skip)
            continue;
        const auto &c = f.companion[i];
        rc::Slice into{};
        const rc::Step s = a.companion(c.data(), c.size(), into);
        if (s == rc::Step::stored || s == rc::Step::apply)
            std::memcpy(assembled.data() + into.offset, c.data() + rc::TAG, into.length);
        if (s == rc::Step::apply) {
            out = assembled;
            r = Result::applied;
        }
    }
    return r;
}

std::vector<uint8_t> state_of(size_t n, uint8_t seed)
{
    std::vector<uint8_t> v(n);
    for (size_t i = 0; i < n; ++i)
        v[i] = uint8_t(seed + i * 7 + (i >> 8));
    if (n >= 4 && rc::starts_with_magic(v.data(), n))
        v[0] ^= 1;
    return v;
}

}

int main()
{
    const rc::Sizes full{};
    assert(full.first() == 0xfef0 && full.next() == 0xfef8);
    assert(full.capacity() == 261080);
    assert(rc::sizes_for(0).limit == rc::LIMIT);
    assert(rc::sizes_for(0x20000).limit == rc::LIMIT);
    assert(rc::sizes_for(8192).limit == 8192);
    assert(rc::sizes_for(8300).limit == 8192);
    assert(rc::sizes_for(10).limit == rc::SMALLEST);

    assert(rc::chunks_for(full, 0xfef0) == 0);
    assert(rc::chunks_for(full, 0xfef1) == 1);
    assert(rc::chunks_for(full, 0xfef0 + 0xfef8) == 1);
    assert(rc::chunks_for(full, 0xfef0 + 0xfef8 + 1) == 2);
    assert(rc::chunks_for(full, full.capacity()) == rc::COMPANIONS);
    assert(rc::plan_write(full, 0xff00, false).how == rc::Write::plain);
    assert(rc::plan_write(full, 0xff01, false).how == rc::Write::chunked);
    assert(rc::plan_write(full, full.capacity() + 1, false).how == rc::Write::dropped);
    assert(rc::plan_write(full, 100, true).how == rc::Write::chunked && rc::plan_write(full, 100, true).chunks == 0);

    for (uint64_t total : {uint64_t(0xff01), uint64_t(85000), uint64_t(200000), full.capacity()}) {
        uint64_t covered = 0;
        for (uint32_t part = 0; part <= rc::chunks_for(full, total); ++part) {
            const rc::Slice s = rc::slice_of(full, total, part);
            assert(s.offset == covered);
            assert(s.length > 0);
            covered += s.length;
        }
        assert(covered == total);
        assert(rc::slice_of(full, total, rc::chunks_for(full, total) + 1).length == 0);
    }

    {
        rc::Writer w;
        rc::Assembly a;
        std::vector<uint8_t> out;
        const auto small = state_of(30000, 3);
        Frame f = write_frame(w, full, small);
        assert(f.parent == small);
        assert(read_frame(a, f, out) == Result::stock && out == small);

        const auto big = state_of(85000, 9);
        f = write_frame(w, full, big);
        assert(f.companion[0].size() > rc::TAG && f.companion[1].empty());
        assert(read_frame(a, f, out) == Result::applied && out == big);

        const auto bigger = state_of(200000, 21);
        f = write_frame(w, full, bigger);
        assert(!f.companion[2].empty());
        out.clear();
        assert(read_frame(a, f, out, 1) == Result::kept && out.empty());
        assert(read_frame(a, f, out) == Result::applied && out == bigger);

        Frame stale = f;
        f = write_frame(w, full, bigger);
        Frame mixed = f;
        mixed.companion[1] = stale.companion[1];
        out.clear();
        assert(read_frame(a, mixed, out) == Result::kept && out.empty());
        assert(read_frame(a, f, out) == Result::applied && out == bigger);

        Frame cut = f;
        cut.companion[2].pop_back();
        out.clear();
        assert(read_frame(a, cut, out) == Result::kept && out.empty());

        Frame bad = f;
        bad.parent[12] ^= 1;
        assert(read_frame(a, bad, out) == Result::kept);

        Frame partial = f;
        rc::Slice orphan{};
        assert(a.parent(partial.parent.data(), partial.parent.size()) == rc::Step::held);
        assert(a.companion(partial.companion[0].data(), partial.companion[0].size(), orphan) == rc::Step::stored);
        assert(a.parent(small.data(), small.size()) == rc::Step::stock);
        assert(a.companion(partial.companion[1].data(), partial.companion[1].size(), orphan) == rc::Step::ignored);

        const auto huge = state_of(full.capacity() + 1, 5);
        f = write_frame(w, full, huge);
        assert(f.parent.size() == rc::HEADER);
        assert(read_frame(a, f, out) == Result::kept);
    }

    {
        rc::Writer w;
        rc::Assembly a;
        std::vector<uint8_t> out;
        auto lookalike = state_of(5000, 1);
        const uint32_t magic = rc::MAGIC;
        std::memcpy(lookalike.data(), &magic, sizeof magic);
        Frame f = write_frame(w, full, lookalike);
        assert(f.parent.size() == rc::HEADER + lookalike.size());
        assert(read_frame(a, f, out) == Result::applied && out == lookalike);
    }

    {
        rc::Writer w;
        const auto big = state_of(85000, 2);
        rc::WritePlan p = w.parent(full, big.size(), false);
        assert(p.how == rc::Write::dropped);
        p = w.parent(full, big.size(), false);
        assert(p.how == rc::Write::dropped);
        for (uint32_t part = 1; part <= rc::COMPANIONS; ++part)
            w.companion(part);
        p = w.parent(full, big.size(), false);
        assert(p.how == rc::Write::chunked && p.chunks == 1);
    }

    {
        const rc::Sizes test = rc::sizes_for(8192);
        rc::Writer w;
        rc::Assembly a;
        std::vector<uint8_t> out;
        for (size_t n : {size_t(20000), size_t(29000), size_t(32000)}) {
            const auto state = state_of(n, uint8_t(n));
            write_frame(w, test, state);
            Frame f = write_frame(w, test, state);
            assert(read_frame(a, f, out) == Result::applied && out == state);
        }
        const auto over = state_of(test.capacity() + 1, 4);
        Frame f = write_frame(w, test, over);
        assert(read_frame(a, f, out) == Result::kept);
    }
    return 0;
}
