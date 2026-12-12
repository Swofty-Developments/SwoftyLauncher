// Host-native unit test for the pit lane capacity hooks' arithmetic (native/src/core/capacity/pit_lane_logic.hpp).
// Built and run by native/test/run_tests.sh pit_lane.

#include "core/capacity/pit_lane_logic.hpp"
#include "core/capacity/pit_system_pairs.hpp"
#include "core/capacity/plans_pit.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <vector>

namespace pl = swofty_core::capacity::pit_lane;
namespace pit = swofty_core::capacity::pit;
namespace cap = swofty_core::capacity;

static int failed = 0;

static void expect(bool ok, const char *what)
{
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok)
        failed++;
}

namespace {

struct PairFixture {
    alignas(pit::STATE_ALIGNMENT) std::array<std::byte, pit::SYSTEM_PAIRS_END> owner{};
    struct alignas(pit::STATE_ALIGNMENT) State {
        std::array<std::byte, pit::STATE_SIZE> bytes;
    };
    std::array<State, pit::EXTRA_PAIRS> states{};
    std::array<void *, pit::EXTRA_PAIRS> freed{};
    size_t attempts = 0;
    size_t frees = 0;
    size_t limit = pit::EXTRA_PAIRS;
    size_t stock_reuse_at = pit::EXTRA_PAIRS;
    void *stock_state = nullptr;
    bool native_request = true;
    std::byte *chunk = nullptr;

    PairFixture()
    {
        std::fill_n(owner.begin(), pit::SYSTEM_SIZE, std::byte{0xa5});
        for (auto &state : states)
            state.bytes.fill(std::byte{0x7a});
    }

    static void *allocate(void *owner, size_t size, size_t alignment)
    {
        auto &self = *static_cast<PairFixture *>(owner);
        self.native_request = self.native_request && size == pit::STATE_SIZE && alignment == pit::STATE_ALIGNMENT;
        const size_t index = self.attempts++;
        if (index == self.stock_reuse_at)
            return self.stock_state;
        if (self.chunk)
            return self.chunk + index * pit::STATE_SIZE;
        return index < self.limit ? self.states[index].bytes.data() : nullptr;
    }

    static void release(void *owner, void *state)
    {
        auto &self = *static_cast<PairFixture *>(owner);
        self.freed[self.frees++] = state;
    }

    static bool writable(void *address, size_t size)
    {
        return address && (size == pit::STATE_SIZE || size == pit::EXTRA_PAIRS * pit::PAIR);
    }

    pit::PairAllocator allocator() { return {this, allocate, release, writable}; }

    bool stock_intact() const
    {
        return std::all_of(owner.begin(), owner.begin() + pit::SYSTEM_SIZE,
                           [](std::byte value) { return value == std::byte{0xa5}; });
    }

    bool tail_empty() const
    {
        return std::all_of(owner.begin() + pit::SYSTEM_SIZE, owner.end(), [](std::byte value) { return value == std::byte{}; });
    }
};

void test_system_pair_lifetime()
{
    expect(pit::system_pair_offset(26) == 0 && pit::system_pair_offset(27) == 0x320 && pit::system_pair_offset(63) == 0x560 &&
               pit::system_pair_offset(64) == 0,
           "append-only lookup maps exactly IDs 27..63");
    PairFixture fixture;
    auto allocator = fixture.allocator();
    pit::PairFault fault;
    expect(!pit::initialize_system_pairs(std::span{fixture.owner}.first(pit::SYSTEM_SIZE), allocator, &fault) &&
               fixture.attempts == 0 && fixture.stock_intact() && fault.what == pit::PairFailure::tail,
           "a stock-size owner is refused before the first allocation");

    fixture.owner.back() = std::byte{1};
    expect(!pit::initialize_system_pairs(fixture.owner, allocator, &fault) && fixture.attempts == 0 &&
               fault.what == pit::PairFailure::occupied && fault.id == 63,
           "a dirty appended pair refuses initialization before the first allocation");
    fixture.owner.back() = std::byte{};
    expect(pit::initialize_system_pairs(fixture.owner, allocator) && fixture.attempts == pit::EXTRA_PAIRS && fixture.frees == 0 &&
               fixture.native_request && fixture.stock_intact(),
           "initialization allocates only appended states with the native size and alignment request");
    constexpr unsigned char defaults[pit::STATE_SIZE] = {
        0, 0, 0x80, 0x3f, 1, 0, 0,    0,    1,    0x7a, 0x7a, 0x7a, 0, 0, 0, 0, 1, 0, 0x7a, 0x7a,
        0, 0, 0,    0,    0, 0, 0x80, 0xbf, 0x7a, 0x7a, 0x7a, 0x7a, 0, 0, 0, 0, 0, 0, 0,    0,
    };
    bool matches = true;
    for (uint32_t id = pit::STOCK_VEHICLES; id < cap::VEHICLES; ++id) {
        auto pair = pit::read_system_pair(fixture.owner, pit::system_pair_offset(id));
        const auto &state = fixture.states[id - pit::STOCK_VEHICLES].bytes;
        matches = matches && pair.allocator == &fixture && pair.state == state.data() &&
                  std::memcmp(state.data(), defaults, sizeof defaults) == 0;
    }
    expect(matches, "every appended pair owns one state with the exact observed constructor bytes");
    expect(!pit::initialize_system_pairs(fixture.owner, allocator) && fixture.attempts == pit::EXTRA_PAIRS,
           "a live appended owner cannot allocate the states twice");

    const auto last = pit::read_system_pair(fixture.owner, pit::system_pair_offset(63));
    pit::write_system_pair(fixture.owner, pit::system_pair_offset(63), {});
    expect(!pit::release_system_pairs(fixture.owner, allocator) && fixture.frees == 0,
           "a partial pair table refuses release before any native free");
    pit::write_system_pair(fixture.owner, pit::system_pair_offset(63), {last.allocator, fixture.states.front().bytes.data()});
    expect(!pit::release_system_pairs(fixture.owner, allocator) && fixture.frees == 0,
           "duplicate state addresses refuse release before any native free");
    pit::write_system_pair(fixture.owner, pit::system_pair_offset(63), last);

    expect(pit::release_system_pairs(fixture.owner, allocator) && fixture.frees == pit::EXTRA_PAIRS && fixture.stock_intact() &&
               fixture.tail_empty(),
           "release consumes only the complete appended table");
    bool reverse = true;
    for (size_t i = 0; i < pit::EXTRA_PAIRS; ++i)
        reverse = reverse && fixture.freed[i] == fixture.states[pit::EXTRA_PAIRS - i - 1].bytes.data();
    expect(reverse && pit::release_system_pairs(fixture.owner, allocator) && fixture.frees == pit::EXTRA_PAIRS,
           "release frees in native reverse order once");

    PairFixture ordinary_alignment;
    alignas(pit::STATE_ALIGNMENT) std::array<std::byte, pit::SYSTEM_PAIRS_END + alignof(pit::SystemPair)> storage{};
    auto eight_aligned = std::span{storage}.subspan(alignof(pit::SystemPair));
    expect(pit::initialize_system_pairs(eight_aligned, ordinary_alignment.allocator()) &&
               pit::release_system_pairs(eight_aligned, ordinary_alignment.allocator()),
           "the native owner can be 8-byte aligned while its car states are 16-byte aligned");

    PairFixture pooled;
    alignas(pit::STATE_ALIGNMENT) std::array<std::byte, pit::EXTRA_PAIRS * pit::STATE_SIZE + 8> pool{};
    pooled.chunk = pool.data() + 8;
    expect(pit::initialize_system_pairs(pooled.owner, pooled.allocator()) &&
               pit::read_system_pair(pooled.owner, pit::system_pair_offset(28)).state == pooled.chunk + pit::STATE_SIZE &&
               pit::release_system_pairs(pooled.owner, pooled.allocator()) && pooled.frees == pit::EXTRA_PAIRS,
           "a pool that hands out 0x28-byte chunks back to back, 8-aligned, gives every appended state");

    PairFixture odd;
    alignas(pit::STATE_ALIGNMENT) std::array<std::byte, pit::EXTRA_PAIRS * pit::STATE_SIZE + 8> odd_pool{};
    odd.chunk = odd_pool.data() + 4;
    pit::PairFault odd_fault;
    expect(!pit::initialize_system_pairs(odd.owner, odd.allocator(), &odd_fault) && odd.attempts == 1 && odd.frees == 1 &&
               odd.freed[0] == odd.chunk && odd_fault.what == pit::PairFailure::allocation && odd_fault.id == 27 &&
               odd.tail_empty(),
           "a return below 8-byte alignment is refused and given back, with no pair published");

    PairFixture failure;
    failure.limit = 3;
    expect(!pit::initialize_system_pairs(failure.owner, failure.allocator(), &fault) && failure.attempts == 4 &&
               failure.frees == 3 && fault.what == pit::PairFailure::allocation && fault.id == 30 && !fault.value &&
               failure.freed[0] == failure.states[2].bytes.data() && failure.freed[1] == failure.states[1].bytes.data() &&
               failure.freed[2] == failure.states[0].bytes.data() && failure.stock_intact() && failure.tail_empty(),
           "allocation failure rolls back acquired states in reverse without publishing any pair");
}

void test_stock_state_alias()
{
    PairFixture fixture;
    PairFixture::State stock;
    stock.bytes.fill(std::byte{0x33});
    fixture.stock_state = stock.bytes.data();
    fixture.stock_reuse_at = 2;
    const auto allocator = fixture.allocator();
    constexpr size_t stock_pair = pit::SYSTEM_PAIRS_OLD + (pit::STOCK_VEHICLES - 1) * pit::PAIR;
    pit::write_system_pair(fixture.owner, stock_pair, {allocator.instance, fixture.stock_state});
    const auto snapshot = fixture.owner;
    const auto stock_before = stock.bytes;
    pit::PairFault fault;
    expect(!pit::initialize_system_pairs(fixture.owner, allocator, &fault) && fixture.attempts == 3 && fixture.frees == 2 &&
               fault.what == pit::PairFailure::overlap && fault.id == 29 && fault.value == fixture.stock_state &&
               fixture.freed[0] == fixture.states[1].bytes.data() && fixture.freed[1] == fixture.states[0].bytes.data() &&
               fixture.owner == snapshot && stock.bytes == stock_before,
           "allocation rejects aliasing a stock state without freeing or initializing it");

    fixture.attempts = 0;
    fixture.frees = 0;
    fixture.stock_reuse_at = pit::EXTRA_PAIRS;
    pit::SystemPairLifetime lifetime;
    const auto proof = lifetime.ready(fixture.owner);
    const bool constructed = lifetime.constructed(proof, fixture.owner.data(), allocator);
    void *high_state = lifetime.state(proof, 27);
    pit::write_system_pair(fixture.owner, stock_pair, {allocator.instance, high_state});
    expect(constructed && high_state && !lifetime.release(proof) && fixture.frees == 0,
           "teardown leaves a high state alone while stock also claims it");
    pit::write_system_pair(fixture.owner, stock_pair, {allocator.instance, fixture.stock_state});
    expect(lifetime.release(proof) && fixture.frees == pit::EXTRA_PAIRS && fixture.owner == snapshot,
           "teardown succeeds once each stock and appended state has distinct ownership");
}

void test_stock_allocator_witness()
{
    PairFixture fixture;
    const auto allocator = fixture.allocator();
    for (size_t id = 0; id < pit::STOCK_VEHICLES; ++id)
        pit::write_system_pair(fixture.owner, pit::SYSTEM_PAIRS_OLD + id * pit::PAIR,
                               {allocator.instance, fixture.states[id].bytes.data()});
    expect(pit::stock_pair_allocator(fixture.owner) == allocator.instance,
           "all native stock states identify the same allocator after construction");
    constexpr size_t last = pit::SYSTEM_PAIRS_OLD + (pit::STOCK_VEHICLES - 1) * pit::PAIR;
    auto pair = pit::read_system_pair(fixture.owner, last);
    pit::write_system_pair(fixture.owner, last, {fixture.states.data(), pair.state});
    expect(!pit::stock_pair_allocator(fixture.owner), "an inconsistent native allocator refuses append");
    pit::write_system_pair(fixture.owner, last, {allocator.instance, nullptr});
    expect(!pit::stock_pair_allocator(fixture.owner), "an incomplete native constructor refuses append");
}

void test_system_pair_owner_proof()
{
    uint64_t cursor = pit::SYSTEM_SIZE;
    cap::ExtLayout extension;
    char error[cap::ERROR_SIZE] = {};
    expect(cap::extension_place(pit::SYSTEM_PAIR_EXTENSION, pit::SYSTEM_SIZE, cursor, extension, error, sizeof error) &&
               extension.start == 0x320 && extension.end == 0x570 && extension.gap == 0x110 &&
               cap::slot_offset(pit::SYSTEM_PAIR_EXTENSION, extension, 26) == 0x200 &&
               cap::slot_offset(pit::SYSTEM_PAIR_EXTENSION, extension, 27) == 0x320 &&
               cap::slot_offset(pit::SYSTEM_PAIR_EXTENSION, extension, 63) == 0x560,
           "the shared extension layout agrees with the stock and appended pair addresses");
    expect(cap::scaled_base(pit::SYSTEM_PAIR_EXTENSION, extension, 0x10000, 26 << 4, 1) + (26 << 4) + 0x68 == 0x10208 &&
               cap::scaled_base(pit::SYSTEM_PAIR_EXTENSION, extension, 0x10000, 27 << 4, 1) + (27 << 4) + 0x68 == 0x10328 &&
               cap::scaled_base(pit::SYSTEM_PAIR_EXTENSION, extension, 0x10000, 63 << 4, 1) + (63 << 4) + 0x68 == 0x10568,
           "a car state read [sys + (id << 4) + 0x68] reads 26 in place and 27..63 in the extension, past the garage "
           "states");
    expect(pit::SYSTEM_GARAGE_END_OLD <= extension.start, "the garage states stay below the extension");

    uint64_t need = extension.end;
    cap::tag_place(pit::SYSTEM_PAIR_EXTENSION, cursor, extension, need);
    constexpr uint64_t key = 0x8000'0000'5175'7a11ull, sys = 0x10000;
    const uint64_t tag = cap::step_tag(pit::SYSTEM_PAIR_EXTENSION, sys, key);
    uint64_t walked = sys + 0x68;
    for (int i = 0; i < 28; i++) {
        walked += pit::PAIR;
        const uint64_t read_at = walked + uint64_t(extension.tag_delta);
        walked = cap::stepped(extension, walked, read_at == sys + extension.tag ? tag : 0, key);
        expect(walked == (i < 26 ? sys + 0x68 + (i + 1) * pit::PAIR : sys + 0x328 + (i - 26) * pit::PAIR),
               "the state count walk (lea p, [sys + 0x68]; add p, 0x10) reads each pair's car state in turn");
    }
    expect(extension.tag >= extension.end && need > pit::SYSTEM_PAIRS_END, "the step tag sits past the pairs");
    std::vector<std::byte> grown(need + alignof(pit::SystemPair));
    const size_t skew = reinterpret_cast<uintptr_t>(grown.data()) % alignof(pit::SystemPair);
    auto grown_owner = std::span{grown}.subspan(skew ? alignof(pit::SystemPair) - skew : 0).first(need);
    expect(pit::system_owner_extent(grown_owner) && !pit::system_owner_extent(grown_owner.first(0x560)),
           "an owner grown past the pairs by the step tag still holds the appended pairs");

    PairFixture first, other;
    pit::SystemPairLifetime lifetime, separate;
    expect(!lifetime.ready(std::span{first.owner}.first(pit::SYSTEM_SIZE)).owner,
           "stock allocation size cannot issue a grown owner proof");
    const auto proof = lifetime.ready(first.owner);
    const auto unrelated = separate.ready(other.owner);
    expect(proof.owner == first.owner.data() && unrelated.owner == other.owner.data() && !lifetime.ready(other.owner).owner &&
               !lifetime.state(proof, 27),
           "ready records only one owner and offers no child before construction");
    pit::PairFault fault;
    expect(!lifetime.constructed(proof, other.owner.data(), first.allocator(), &fault) &&
               fault.what == pit::PairFailure::not_ready && fault.value == other.owner.data() &&
               !lifetime.constructed(unrelated, first.owner.data(), first.allocator()) && first.attempts == 0,
           "an unrelated proof or constructor result cannot allocate any appended child");
    expect(lifetime.constructed(proof, first.owner.data(), first.allocator()) && !lifetime.state(proof, 26) &&
               !lifetime.state(proof, 64) && !lifetime.state(unrelated, 27) &&
               lifetime.state(proof, 27) == first.states.front().bytes.data() &&
               lifetime.state(proof, 63) == first.states.back().bytes.data(),
           "matching construction enables only appended IDs of its own allocation");
    const auto pair = pit::read_system_pair(first.owner, pit::system_pair_offset(27));
    pit::write_system_pair(first.owner, pit::system_pair_offset(27), {pair.allocator, other.states.front().bytes.data()});
    expect(!lifetime.state(proof, 27) && !lifetime.release(proof) && first.frees == 0,
           "a substituted writable state cannot be returned or released as this owner's acquired child");
    pit::write_system_pair(first.owner, pit::system_pair_offset(27), pair);
    expect(lifetime.release(proof) && !lifetime.state(proof, 27) && !lifetime.release(proof) && first.frees == pit::EXTRA_PAIRS &&
               first.stock_intact() && first.tail_empty(),
           "successful release consumes its owner proof and preserves stock");
    expect(separate.release(unrelated) && other.attempts == 0 && other.frees == 0,
           "an owner released before construction never calls the child allocator");

    first.attempts = 0;
    first.frees = 0;
    const auto reused = lifetime.ready(first.owner);
    expect(reused.owner == proof.owner && reused.generation != proof.generation &&
               lifetime.constructed(reused, first.owner.data(), first.allocator()) && !lifetime.state(proof, 27) &&
               !lifetime.release(proof) && first.frees == 0 && lifetime.release(reused),
           "reusing the same native address cannot revive a stale generation");
}

}

int main()
{
    static_assert(pl::garage_slot(0, 12) == 0 && pl::garage_slot(25, 12) == 12 && pl::garage_slot(99, 32) == 32);
    expect(pl::garage_slot(0x7fffffff, 12) == 0x3fffffff, "a car without a garage gets a slot no table holds");
    expect(!pl::slot_usable(0x3fffffff, pit::BOXES + 1), "that slot is refused");
    {
        pl::CrewReadyShape stock;
        pl::CrewReadyStep s = pl::crew_ready_record(stock, 26);
        expect(s.record && s.record_at == 0x938 + 26 * 0x10, "the stock handler reads record 26 at +0xad8");
        expect(!pl::crew_ready_record(stock, 27).record, "the stock shape stops at 27 records");
        s = pl::crew_ready_slot(stock, s, 99);
        expect(s.garage && s.slot == 12, "the stock safety car writes slot 12");
        s = pl::crew_ready_slot(stock, pl::crew_ready_record(stock, 3), 27);
        expect(s.garage && s.slot == 13, "slot 13 is the last stock garage state word");
        s = pl::crew_ready_slot(stock, pl::crew_ready_record(stock, 3), 28);
        expect(!s.garage, "slot 14 is past the stock garage states");
    }
    expect(pit::stock_manager_header_alias(26) == 0, "the last stock record is not a header alias");
    expect(pit::stock_manager_header_alias(27) == pit::MANAGER_SYSTEM, "stock ID 27 aliases the manager's system link");
    expect(pit::stock_manager_header_alias(28) == 0xaf8, "stock ID 28 aliases the next header word at +0xaf8");
    expect(pit::stock_manager_header_alias(54) == pit::MANAGER_SIZE - 8, "the diagnostic can read the final header word");
    expect(pit::stock_manager_header_alias(55) == 0 && pit::stock_manager_header_alias(UINT32_MAX) == 0,
           "the diagnostic never computes a lookup outside the manager allocation");
    {
        uint64_t cursor = pit::MANAGER_SIZE;
        cap::ExtLayout l;
        char error[160] = {};
        expect(cap::extension_place(pit::MANAGER_RECORDS, pit::MANAGER_SIZE, cursor, l, error, sizeof error),
               "the manager's record extension fits its owner");
        expect(l.start == pit::MANAGER_SIZE && l.gap == 0x1c0 && l.end == 0xca0 + 37 * 0x10,
               "records 27..63 follow the stock 0xca0 bytes, 0x1c0 past the stock end");
        expect(cap::slot_offset(pit::MANAGER_RECORDS, l, 26) == 0xad0, "record pair 26 stays in place");
        expect(cap::slot_offset(pit::MANAGER_RECORDS, l, 27) == 0xca0, "record pair 27 is the first extension slot");
        expect(cap::slot_offset(pit::MANAGER_RECORDS, l, 64) < 0, "there is no record pair 64");
        uint64_t mgr = 0x10000, table = mgr + pit::MANAGER_PAIRS_OLD;
        expect(cap::scaled_limit(pit::MANAGER_RECORDS, 1) == 0x1b0, "an index scaled by 1 is the id times 0x10");
        expect(cap::scaled_base(pit::MANAGER_RECORDS, l, table, 26 << 4, 1) + (26 << 4) + 8 == mgr + 0xad8,
               "the link loop's [r11 + r9 + 8] reads record 26 in place");
        expect(cap::scaled_base(pit::MANAGER_RECORDS, l, table, 27 << 4, 1) + (27 << 4) + 8 == mgr + 0xca8,
               "and record 27 in the extension, not the manager's system link at +0xae8");
        expect(cap::scaled_base(pit::MANAGER_RECORDS, l, table, 63 << 4, 1) + (63 << 4) + 8 == mgr + l.end - 8,
               "record 63 is the extension's last word");
    }
    {
        uint64_t cursor = pit::MANAGER_SIZE;
        cap::ExtLayout records, boxes, handles;
        char error[160] = {};
        const bool placed =
            cap::extension_place(pit::MANAGER_RECORDS, pit::MANAGER_SIZE, cursor, records, error, sizeof error) &&
            cap::extension_place(pit::MANAGER_BOX_RECORDS, pit::MANAGER_SIZE, cursor, boxes, error, sizeof error) &&
            cap::extension_place(pit::MANAGER_BOX_HANDLES, pit::MANAGER_SIZE, cursor, handles, error, sizeof error);
        expect(placed, "the box record and box handle extensions fit the manager after its record pairs");
        expect(boxes.start == records.end && boxes.end == boxes.start + (cap::VEHICLES - 13) * 0x90 &&
                   handles.start == boxes.end + 8 && handles.end == handles.start + (cap::VEHICLES - 13) * 8,
               "boxes 13..63 follow the record pairs, their handles after them at the stock handles' alignment");
        expect(cap::slot_offset(pit::MANAGER_BOX_RECORDS, boxes, 12) == 0x40 + 12 * 0x90,
               "box 12's record stays in place for the 13th team");
        expect(cap::slot_offset(pit::MANAGER_BOX_RECORDS, boxes, pit::SAFETY_CAR_BOX) ==
                   int64_t(boxes.start) + (pit::SAFETY_CAR_BOX - 13) * 0x90,
               "the safety car's box record is in the extension");
        expect(cap::slot_offset(pit::MANAGER_BOX_HANDLES, handles, 12) == 0x790 + 12 * 8 &&
                   cap::slot_offset(pit::MANAGER_BOX_HANDLES, handles, 13) == handles.start,
               "box 12's handle stays below the spline cache, box 13's starts the handle extension");
        uint64_t mgr = 0x20000;
        expect(cap::scaled_limit(pit::MANAGER_BOX_RECORDS, 1) == 13 * 0x90,
               "an index scaled by 1 is the box times 0x90 (lea rax, [rax + rax*8]; shl rax, 4)");
        expect(cap::scaled_base(pit::MANAGER_BOX_RECORDS, boxes, mgr, 12 * 0x90, 1) + 12 * 0x90 + 0x40 == mgr + 0x40 + 12 * 0x90,
               "[mgr + rax + 0x40] reads box 12's record in place");
        expect(cap::scaled_base(pit::MANAGER_BOX_RECORDS, boxes, mgr, 13 * 0x90, 1) + 13 * 0x90 + 0x40 == mgr + boxes.start,
               "and box 13's in the extension, not box handle 0 at +0x790");
        expect(cap::scaled_base(pit::MANAGER_BOX_HANDLES, handles, mgr, 13, 8) + 13 * 8 + 0x790 == mgr + handles.start,
               "[mgr + box*8 + 0x790] for box 13 reads the handle extension, not spline seat 0 at +0x7f8");
        expect(pit::MANAGER_BOX_RECORDS.step_at == 0xb0 - 0x40, "the box loop's walk sits at +0x70 of each record");
    }
    test_system_pair_lifetime();
    test_stock_state_alias();
    test_system_pair_owner_proof();
    test_stock_allocator_witness();
    {
        std::array<uint8_t, 0x140> record{}, back{};
        for (size_t i = 0; i < record.size(); i++)
            record[i] = uint8_t(i * 7 + 1);
        std::array<uint8_t, pl::STREAM_RECORD> packed{};
        pl::pack(record.data(), pl::RECORD_FIELDS, packed.data());
        expect(packed[0] == record[0x10] && packed[0x40] == record[0x50] && packed[0x80] == record[0xd4] &&
                   packed[0x94] == record[0xf0] && packed[0x98] == record[0x138] && packed[0x9e] == record[0x109],
               "a record packs in the order the stock writer stores it");
        expect(packed[pl::field_place(pl::RECORD_FIELDS, 0x105)] == record[0x105] &&
                   packed[pl::field_place(pl::RECORD_FIELDS, 0x109)] == record[0x109],
               "the interpolated bytes sit where the stock interpolate slot reads them");
        pl::unpack(back.data(), pl::RECORD_FIELDS, packed.data());
        bool same = true;
        for (const pl::StreamField &f : pl::RECORD_FIELDS)
            same = same && std::memcmp(back.data() + f.at, record.data() + f.at, f.size) == 0;
        expect(same && back[0xe4] == 0 && back[0x10a] == 0, "a record unpacks its fields and nothing else");
    }
    {
        constexpr uint8_t first = uint8_t(pit::STOCK_VEHICLES), count = uint8_t(cap::VEHICLES - pit::STOCK_VEHICLES);
        std::vector<uint8_t> tail(pl::tail_size(count));
        pl::write_tail_header(tail.data(), first, count);
        expect(pl::tail_size(count) == 6 + 37 * 176, "the tail for vehicles 27 to 63 is 6518 bytes");
        expect(pl::STREAM_STOCK_SIZE + pl::tail_size(count) < 0xff00, "the stock state and its tail stay under 0xff00");
        expect(pl::tail_header_ok(tail.data(), tail.size(), first, count), "a written header reads back");
        expect(!pl::tail_header_ok(tail.data(), tail.size() - 1, first, count), "a state too short for the tail has none");
        expect(!pl::tail_header_ok(tail.data(), tail.size(), first, uint8_t(count - 1)), "a tail for other vehicles is refused");
        tail[0] ^= 1;
        expect(!pl::tail_header_ok(tail.data(), tail.size(), first, count), "bytes without the magic are not a tail");
    }
    std::printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
