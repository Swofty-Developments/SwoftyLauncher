#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "platform.hpp"

// The race sim's recording and the puppet that writes a host's seconds into it.
//
// URaceSimManager simulates one whole second ahead on a task (StepSecond), and its Tick appends the finished second to
// arrays inside the sim object on the game thread. CarActor_UpdateCarData, the UI and the cameras read those arrays at
// the playback clock, never the sim's cars. So a game whose StepSecond is skipped shows whatever seconds are written
// there. Offsets from the exe's own readers and writers; the rows race.puppet.* pin each one for a build.
namespace f1m::recording {

// Seconds are numbered by PUBLISHED: once second n is in, pose frames [(n-1)*30, n*30) and the rows of index n are
// there, both row counts are n + 1, and PUBLISHED == NEXT == n.
inline constexpr unsigned FPS = 30, SLOTS = 22, MAX_SECOND = 7327, MAX_TYRE_ROWS = 0xfa;

inline constexpr uintptr_t TASK = 0x140, TASK_PENDING = 0x10;
// Poses: {frame *, count}; a frame is SLOTS poses and its inline array's {num, max}.
inline constexpr uintptr_t POSES = 0xeb0, POSE_COUNT = 0xeb8, STAGED = 0xec8, FRAME_STRIDE = 0x320, POSE_STRIDE = 0x24,
                           POSE_POSITION = 0x10, POSE_RECORD = 0x1c, POSE_RPM = 0x1e, POSE_BITS = 0x20;
// The safety car's poses, one per frame (null when the session has none).
inline constexpr uintptr_t SAFETY_POSES = 0x976998;
// A row per car per second.
inline constexpr uintptr_t ROWS = 0x8c84, ROW_SECOND = 0x530, ROW_STRIDE = 0x3c, ROW_NUM = 0x950a84, ROW_MAX = 0x950a88;
// A TArray of records per car, appended to when something of the car changes; a pose names its record by index.
inline constexpr uintptr_t RECORDS = 0x950a90, RECORD_ARRAYS = 0x950bf0, RECORD_SIZE = 0x44, RECORD_LAP = 0x1c, RECORD_TYRE = 0x1f,
                           RECORD_PLACE = 0x20, RECORD_COMPOUND = 0x22, RECORD_TYRE_ROW = 0x3a;
inline constexpr uintptr_t TIMELINE = 0x976f68, TIMELINE_STRIDE = 0x14, TIMELINE_NUM = 0x99abe8, TIMELINE_MAX = 0x99abec;
inline constexpr uintptr_t TYRE_ROWS = 0x972f9c, TYRE_ROW_SIZE = 0x34, TYRE_ROW_NUM = 0x976264;
// The cars in race order: their blocks, then their indexes and how many.
inline constexpr uintptr_t ORDER_CARS = 0x972e98, ORDER = 0x972f50, ORDER_NUM = 0x972f68;
inline constexpr uintptr_t NEXT = 0x99af1c, PUBLISHED = 0x99af20, CLOCK = 0x99af24, CLOCK_MAX = 0x99af28;
inline constexpr uintptr_t CAR_LAP_DISTANCE = 0x194, CAR_PLACE = 0x7e0, CAR_LAP = 0x7e4, CAR_RACE_TIME = 0x7e8;

inline constexpr int WIRE_VERSION = 1;

struct Pose {
    std::array<float, 3> position{};
    std::array<float, 4> orientation{};
    uint16_t rpm = 0;
    uint32_t bits = 0;
    // Index into the car's records of the same second.
    uint8_t record = 0;
};
struct Car {
    int32_t lap = 0;
    float race_time = 0, lap_distance = 0;
    std::array<uint8_t, ROW_STRIDE> row{};
    std::vector<std::array<uint8_t, RECORD_SIZE>> records;
};
// One finished second, as the wire carries it: the poses at a few frames (the reader fills in between).
struct Second {
    unsigned number = 0;
    std::array<uint8_t, TIMELINE_STRIDE> timeline{};
    std::vector<Car> cars;
    std::vector<uint8_t> frames;
    std::vector<std::vector<Pose>> poses;
    std::vector<Pose> safety;
    std::vector<std::pair<uint8_t, std::array<uint8_t, TYRE_ROW_SIZE>>> tyre_rows;
};

// Lap and sector times, which CarActor_UpdateCarData takes from a store the recording does not feed.
struct Times {
    float best = 0, last = 0, current = 0;
    std::array<float, 3> sector{};
    std::array<uint8_t, 3> sector_state{};
    bool disqualified = false;
};

// Why this sim's recording is not laid out as expected; empty when it is.
std::string layout_problem(Platform &p, uintptr_t sim);
// The last finished second, 0 when there is none.
unsigned published(Platform &p, uintptr_t sim);

std::optional<Second> capture(Platform &p, uintptr_t sim, unsigned second);
std::string encode(const Second &s);
// Refuses anything out of range: nothing of a second that does not decode is used.
std::optional<Second> decode(std::string_view bytes, unsigned cars, std::string *why);

// What a frame of race.read carries: {"v", "stage", "clock", "seconds": [{"second", "data": base64}]}, `seconds` those
// after `last`, at most the newest FRAME_SECONDS; empty when there are none.
inline constexpr unsigned FRAME_SECONDS = 4;
std::string frame_recording(Platform &p, uintptr_t sim, unsigned last, std::optional<int64_t> stage);

// Holds this game's sim and writes the host's seconds in its place. Game thread, but for set_on and on.
class Puppet {
public:
    // Seconds the guest may trail the newest one before its clock jumps, and the most kept while it cannot write.
    static constexpr unsigned MAX_BEHIND = 4, MAX_BUFFERED = 64;
    // In a race the guest's own start runs until a host car is this far into a lap.
    static constexpr float START_METRES = 300;

    void set_on(bool on) { on_ = on; }
    bool on() const { return on_; }
    bool attached() const { return attached_ != 0; }
    // The game's TArray resize for a car's records; 0 leaves an array at the size it has.
    void set_grow(uintptr_t fn) { grow_ = fn; }

    struct Taken {
        unsigned cars = 0, seconds = 0, buffered = 0, second = 0;
        bool attached = false;
    };
    // Takes a host frame's seconds; the whole frame or none of it.
    std::optional<Taken> take(Platform &p, uintptr_t sim, std::string_view frame_json, std::string *why);
    // StepSecond of `sim`: whether the game's own runs. `stage` is this game's weekend stage.
    bool step(Platform &p, uintptr_t sim, std::optional<int64_t> stage);
    // After the game's Tick of `sim`.
    void ticked(Platform &p, uintptr_t sim);
    // Why the last second that did not go in did not, once.
    std::string problem();
    // After the game refreshed `actor`'s FCarData.
    void car_updated(Platform &p, uintptr_t actor);

private:
    struct Buffered {
        Second second;
        std::vector<Times> times;
        float clock = 0;
    };
    bool ready(std::optional<int64_t> stage);
    // Why nothing was written; empty once the second is in.
    std::string write(Platform &p, uintptr_t sim, const Buffered &b);
    void snapshot(Platform &p, uintptr_t sim, unsigned cars);
    bool restore(Platform &p, uintptr_t sim);
    void forget();

    std::atomic<bool> on_{false};
    uintptr_t grow_ = 0, attached_ = 0, ticked_ = 0;
    std::map<unsigned, Buffered> buffer_;
    std::optional<int64_t> host_stage_;
    bool under_way_ = false, showing_ = false;
    std::string problem_;
    unsigned written_ = 0;
    std::vector<Pose> last_poses_;
    std::vector<Times> times_;
    float times_clock_ = 0;
    // What the guest's own sim needs back, in write order.
    std::vector<std::pair<uintptr_t, std::vector<uint8_t>>> kept_;
};

} // namespace f1m::recording
