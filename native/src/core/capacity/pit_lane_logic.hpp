#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>

// The arithmetic of the pit lane capacity hooks (pit_lane.cpp), with no Windows calls, so the host unit test runs it.
namespace swofty_core::capacity::pit_lane {

inline constexpr uint32_t SAFETY_CAR_GARAGE = 99;
inline constexpr uint32_t STOCK_SAFETY_CAR_SLOT = 12;
inline constexpr uint32_t STOCK_GARAGE_WORDS = 14;
inline constexpr uint32_t STOCK_RECORDS = 27;

// The garage state slot of a car record's pit lane garage index (+0xe0), as the game maps it: half the index, and the
// safety car's box for 99. A car without a garage has 0x7fffffff and gets a slot no table holds.
constexpr uint32_t garage_slot(uint32_t garage, uint32_t safety_car_slot)
{
    return garage == SAFETY_CAR_GARAGE ? safety_car_slot : garage >> 1;
}

constexpr bool slot_usable(uint32_t slot, uint32_t words) { return slot < words; }

// What the crew ready handler may touch: the records it reads and the garage state words it writes, stock or grown.
struct CrewReadyShape {
    uint32_t records = STOCK_RECORDS;
    uint32_t record_offset = 0x938;
    uint32_t garage_offset = 0x210;
    uint32_t garage_words = STOCK_GARAGE_WORDS;
    uint32_t safety_car_slot = STOCK_SAFETY_CAR_SLOT;
};

struct CrewReadyStep {
    bool record = false;
    uint32_t record_at = 0;
    bool garage = false;
    uint32_t slot = 0;
};

// Where the handler reads the vehicle's record; the slot comes once the record's garage index is known.
constexpr CrewReadyStep crew_ready_record(const CrewReadyShape &s, uint8_t vehicle)
{
    CrewReadyStep r;
    if (vehicle >= s.records)
        return r;
    r.record = true;
    r.record_at = s.record_offset + uint32_t(vehicle) * 0x10;
    return r;
}

constexpr CrewReadyStep crew_ready_slot(const CrewReadyShape &s, CrewReadyStep r, uint32_t garage)
{
    r.slot = garage_slot(garage, s.safety_car_slot);
    r.garage = r.record && slot_usable(r.slot, s.garage_words);
    return r;
}

// The PitLaneSystem's replay state (Game_PitLane_Serialize_StateToStream, read back by
// Game_PitLane_Deserialize_StateFromStream and the interpolate slot): 13 garage words, then 4 words of each of the 27
// stock car states, then 159 bytes of each of the 27 stock vehicle records. The fields below are the ones each
// writes, in its order, as {offset in the object, size}.
struct StreamField {
    uint16_t at;
    uint8_t size;
};

inline constexpr StreamField CAR_STATE_FIELDS[] = {{0x04, 4}, {0x0c, 4}, {0x14, 4}, {0x18, 4}};
inline constexpr StreamField RECORD_FIELDS[] = {{0x10, 0x40}, {0x50, 0x40}, {0xd4, 4},  {0xd8, 4},  {0xdc, 4},
                                                {0x130, 4},   {0x134, 4},   {0xf0, 4},  {0x138, 1}, {0x104, 1},
                                                {0x105, 1},   {0x106, 1},   {0x107, 1}, {0x103, 1}, {0x109, 1}};

constexpr uint32_t fields_size(std::span<const StreamField> fields)
{
    uint32_t n = 0;
    for (const StreamField &f : fields)
        n += f.size;
    return n;
}

// Where the record field at `at` sits in the record's stream bytes, or -1.
constexpr int32_t field_place(std::span<const StreamField> fields, uint16_t at)
{
    uint32_t n = 0;
    for (const StreamField &f : fields) {
        if (f.at == at)
            return int32_t(n);
        n += f.size;
    }
    return -1;
}

inline constexpr uint32_t STREAM_GARAGE_WORDS = 13;
inline constexpr uint32_t STREAM_CAR_STATE = fields_size(CAR_STATE_FIELDS);
inline constexpr uint32_t STREAM_RECORD = fields_size(RECORD_FIELDS);
inline constexpr uint32_t STREAM_RECORDS_AT = STREAM_GARAGE_WORDS * 4 + STOCK_RECORDS * STREAM_CAR_STATE;
inline constexpr uint32_t STREAM_STOCK_SIZE = STREAM_RECORDS_AT + STOCK_RECORDS * STREAM_RECORD;
// The interpolate slot restores only these two record bytes.
inline constexpr uint16_t INTERPOLATED[] = {0x105, 0x109};

static_assert(STREAM_CAR_STATE == 16 && STREAM_RECORD == 159);
static_assert(STREAM_RECORDS_AT == 0x1e4 && STREAM_STOCK_SIZE == 4777);
static_assert(field_place(RECORD_FIELDS, 0x105) == 0x9a && field_place(RECORD_FIELDS, 0x109) == 0x9e);

constexpr void pack(const uint8_t *object, std::span<const StreamField> fields, uint8_t *out)
{
    for (const StreamField &f : fields) {
        for (uint8_t i = 0; i < f.size; i++)
            out[i] = object[f.at + i];
        out += f.size;
    }
}

constexpr void unpack(uint8_t *object, std::span<const StreamField> fields, const uint8_t *in)
{
    for (const StreamField &f : fields) {
        for (uint8_t i = 0; i < f.size; i++)
            object[f.at + i] = in[i];
        in += f.size;
    }
}

// The tail the pit manager plan appends after the stock state for vehicles first..first + count - 1: a header {u32
// magic, u8 first, u8 count}, then per vehicle a flags byte (car state, record) and the car state's and the record's
// stream bytes, zero for one the vehicle does not have.
inline constexpr uint32_t TAIL_MAGIC = 0x36544950;
inline constexpr uint32_t TAIL_HEADER = 6;
inline constexpr uint8_t TAIL_CAR_STATE = 1, TAIL_RECORD = 2;
inline constexpr uint32_t TAIL_ENTRY = 1 + STREAM_CAR_STATE + STREAM_RECORD;
inline constexpr uint32_t TAIL_CAR_STATE_AT = 1, TAIL_RECORD_AT = 1 + STREAM_CAR_STATE;

constexpr uint32_t tail_size(uint32_t count) { return TAIL_HEADER + count * TAIL_ENTRY; }

constexpr void write_tail_header(uint8_t *out, uint8_t first, uint8_t count)
{
    for (uint32_t i = 0; i < 4; i++)
        out[i] = uint8_t(TAIL_MAGIC >> (8 * i));
    out[4] = first;
    out[5] = count;
}

// Whether `in`, with `remaining` bytes left in the state, starts the tail for exactly these vehicles.
constexpr bool tail_header_ok(const uint8_t *in, uint64_t remaining, uint8_t first, uint8_t count)
{
    if (remaining < tail_size(count))
        return false;
    uint32_t magic = 0;
    for (uint32_t i = 0; i < 4; i++)
        magic |= uint32_t(in[i]) << (8 * i);
    return magic == TAIL_MAGIC && in[4] == first && in[5] == count;
}

}
