#pragma once
#include <cfloat>
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "swofty_api.h"

// The session operations of version 3 (swofty_api.h, SwoftySessionOps): the red flag shown outside races, the garages
// and their exit, and the session clock's red flag pause. Every offset and call is a KB row (re/db/structs/RedFlagSystem.h,
// research of the red flags lanes R1 and R2). Logic<Tag> keeps its state per tag so the host tests drive it through Env.
//
//   show:      RedFlagSystem state 0 -> countdown held at HOLD_S, state 1, RedFlagStatusChangedMessage {1}, RedFlagWaved {0}
//   withdraw:  RedFlagSystem vtable slot 11 (Sess_RedFlagSystem_Reset), which sets state 0 and posts {0}
//   garage:    Game_Garage_ReturnVehicleToGarage(entry, vehicle, virtualise 0): the car's entry in GarageSystem +0x1f8..+0x200
//              holds it through the holder at +0x58 or +0x68 (holder -> car, CarLive vehicle id byte +0xe8)
//   exit:      g_Sess_PitDecision_NextGarageReleaseTime = FLT_MAX holds the AI's garage release; 0 releases it
//   clock:     Sess_SessionTimeSystem_AddPauseReason / RemovePauseReason (RedFlagSystem +0x160, reason 4)

namespace swofty_core::hooks::session_flags {

constexpr uintptr_t RF_STATE = 0x40, RF_COUNTDOWN = 0x48, RF_CLOCK = 0x160;
constexpr size_t RF_RESET_SLOT = 11;
constexpr uintptr_t GS_ENTRIES = 0x1f8, GS_ENTRIES_END = 0x200, ENTRY_HOLDERS[2] = {0x58, 0x68}, CAR_VEHICLE = 0xe8;
constexpr uintptr_t HOLDER_BUS = 0x8, BUS_ACTIVE = 0x68;
constexpr size_t MAX_ENTRIES = 64;
constexpr float HOLD_S = 1.0e9f, HOLD_FLOOR_S = 1.0e8f;
constexpr uint8_t PAUSE_RED_FLAG = 4;
constexpr uint32_t MAX_VEHICLE = 0x1f;

inline constexpr const char *VT_RED_FLAG_SYSTEM = "vt_Sess_RedFlagSystem";
inline constexpr const char *VT_STATUS_MESSAGE = "vt_Sess_RedFlagStatusChangedMessage";
inline constexpr const char *VT_WAVED_MESSAGE = "vt_Sess_RedFlagWavedMessage";
inline constexpr const char *POST = "Ne_Post_BusMessage";
inline constexpr const char *BUS = "g_Game_MessageBus";
inline constexpr const char *RETURN_TO_GARAGE = "Game_Garage_ReturnVehicleToGarage";
inline constexpr const char *RELEASE_TIME = "g_Sess_PitDecision_NextGarageReleaseTime";
inline constexpr const char *ADD_PAUSE = "Sess_SessionTimeSystem_AddPauseReason";
inline constexpr const char *REMOVE_PAUSE = "Sess_SessionTimeSystem_RemovePauseReason";

enum class System { red_flag, garage };

struct Env {
    std::function<bool(uintptr_t addr, void *out, size_t n)> read;
    std::function<bool(uintptr_t addr, const void *in, size_t n)> write;
    std::function<bool()> flow_thread;
    std::function<uintptr_t(const char *)> resolve;
    std::function<uintptr_t(System)> system;
    std::function<int32_t()> session_type;
    std::function<int32_t()> red_flag_option;
    std::function<uint64_t(uintptr_t fn, uintptr_t a, uintptr_t b, uintptr_t c)> call;
    std::function<void(const std::string &)> log;
};

inline bool race_session(int32_t type) { return type >= 15 && type <= 17; }

template <class Tag> struct Logic {
    enum class Op : uint8_t { show, withdraw, send, send_all, hold, pause, resume };
    struct Request {
        Op op;
        uint32_t a = 0, b = 0;
    };

    static inline Env deps;
    static inline std::recursive_mutex lock;
    static inline std::vector<Request> queued;
    static inline uintptr_t session = 0;
    static inline uintptr_t flag_system = 0;
    static inline bool exit_held = false;
    static inline uintptr_t paused_clock = 0;

    template <class T> static T rd(uintptr_t a, T def = T{})
    {
        T v{};
        return a && deps.read && deps.read(a, &v, sizeof v) ? v : def;
    }
    template <class T> static bool wr(uintptr_t a, T v) { return a && deps.write && deps.write(a, &v, sizeof v); }
    static uintptr_t resolve(const char *name) { return deps.resolve ? deps.resolve(name) : 0; }
    static uintptr_t system(System s) { return deps.system ? deps.system(s) : 0; }
    static void note(const std::string &s)
    {
        if (deps.log)
            deps.log(s);
    }
    static bool on_flow() { return !deps.flow_thread || deps.flow_thread(); }

    static int queue(Op op, uint32_t a = 0, uint32_t b = 0)
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        queued.push_back({op, a, b});
        return SWOFTY_ASSET_OK;
    }

    static int post(uintptr_t vtable, uint8_t value)
    {
        uintptr_t slot = resolve(BUS), fn = resolve(POST), holder = rd<uintptr_t>(slot), bus = rd<uintptr_t>(holder + HOLDER_BUS);
        if (!slot || !fn)
            return SWOFTY_ASSET_UNAVAILABLE;
        if (!bus || !rd<uint8_t>(bus + BUS_ACTIVE))
            return SWOFTY_ASSET_LATE;
        alignas(8) uint8_t msg[0x18] = {};
        std::memcpy(msg, &vtable, sizeof vtable);
        msg[0x10] = value;
        deps.call(fn, bus, reinterpret_cast<uintptr_t>(msg), 0);
        return SWOFTY_ASSET_OK;
    }

    static int show()
    {
        int32_t type = deps.session_type ? deps.session_type() : -1;
        if (type < 0)
            return SWOFTY_ASSET_LATE;
        if (race_session(type)) {
            note("[race-control] show_red_flag refused: session type " + std::to_string(type) + " is a race; the game owns its red flag");
            return SWOFTY_REFUSED;
        }
        uintptr_t rfs = system(System::red_flag), status = resolve(VT_STATUS_MESSAGE), waved = resolve(VT_WAVED_MESSAGE);
        if (!status || !waved || !resolve(POST) || !resolve(BUS)) {
            note("[race-control] show_red_flag unavailable: the red flag messages or the bus do not resolve on this build");
            return SWOFTY_ASSET_UNAVAILABLE;
        }
        if (!rfs)
            return SWOFTY_ASSET_LATE;
        uint8_t state = rd<uint8_t>(rfs + RF_STATE, 0xff);
        if (state != 0) {
            note("[race-control] show_red_flag refused: the red flag is already in state " + std::to_string(state));
            return SWOFTY_REFUSED;
        }
        if (!wr<float>(rfs + RF_COUNTDOWN, HOLD_S) || !wr<uint8_t>(rfs + RF_STATE, 1))
            return SWOFTY_ASSET_INVALID;
        flag_system = rfs;
        int a = post(status, 1), b = post(waved, 0);
        note("[race-control] red flag shown in session type " + std::to_string(type) + " (status message " + std::to_string(a) +
             ", waved message " + std::to_string(b) + ")");
        return SWOFTY_ASSET_OK;
    }

    static int withdraw()
    {
        if (!flag_system)
            return SWOFTY_ASSET_LATE;
        uintptr_t rfs = system(System::red_flag), vt = resolve(VT_RED_FLAG_SYSTEM);
        if (rfs != flag_system) {
            flag_system = 0;
            return SWOFTY_ASSET_LATE;
        }
        if (!vt || rd<uintptr_t>(rfs) != vt) {
            note("[race-control] withdraw_red_flag unavailable: the RedFlagSystem vtable does not resolve or does not match");
            return SWOFTY_ASSET_UNAVAILABLE;
        }
        uintptr_t reset = rd<uintptr_t>(vt + RF_RESET_SLOT * 8);
        if (!reset)
            return SWOFTY_ASSET_UNAVAILABLE;
        deps.call(reset, rfs, 0, 0);
        flag_system = 0;
        note("[race-control] red flag withdrawn");
        return SWOFTY_ASSET_OK;
    }

    template <class F> static void each_car(uintptr_t gs, F &&f)
    {
        uintptr_t b = rd<uintptr_t>(gs + GS_ENTRIES), e = rd<uintptr_t>(gs + GS_ENTRIES_END);
        if (!b || e <= b || (e - b) % 8 || (e - b) / 8 > MAX_ENTRIES)
            return;
        for (uintptr_t at = b; at < e; at += 8) {
            uintptr_t entry = rd<uintptr_t>(at);
            for (uintptr_t h : ENTRY_HOLDERS) {
                uintptr_t holder = rd<uintptr_t>(entry ? entry + h : 0), car = rd<uintptr_t>(holder);
                if (car)
                    f(entry, uint32_t(rd<uint8_t>(car + CAR_VEHICLE, 0xff)));
            }
        }
    }

    static int send(uint32_t vehicle)
    {
        if (vehicle > MAX_VEHICLE)
            return SWOFTY_ASSET_INVALID;
        uintptr_t gs = system(System::garage), fn = resolve(RETURN_TO_GARAGE);
        if (!fn)
            return SWOFTY_ASSET_UNAVAILABLE;
        if (!gs)
            return SWOFTY_ASSET_LATE;
        uintptr_t found = 0;
        each_car(gs, [&](uintptr_t entry, uint32_t v) {
            if (v == vehicle && !found)
                found = entry;
        });
        if (!found) {
            note("[pitlane] send_to_garage: vehicle " + std::to_string(vehicle) + " has no garage entry");
            return SWOFTY_ASSET_INVALID;
        }
        deps.call(fn, found, vehicle, 0);
        note("[pitlane] vehicle " + std::to_string(vehicle) + " sent to its garage");
        return SWOFTY_ASSET_OK;
    }

    static int send_all()
    {
        uintptr_t gs = system(System::garage), fn = resolve(RETURN_TO_GARAGE);
        if (!fn)
            return SWOFTY_ASSET_UNAVAILABLE;
        if (!gs)
            return SWOFTY_ASSET_LATE;
        int n = 0;
        each_car(gs, [&](uintptr_t entry, uint32_t v) {
            if (v > MAX_VEHICLE)
                return;
            deps.call(fn, entry, v, 0);
            n++;
        });
        note("[pitlane] " + std::to_string(n) + " cars sent to their garages");
        return n ? SWOFTY_ASSET_OK : SWOFTY_ASSET_LATE;
    }

    static int hold(bool held, bool fast)
    {
        uintptr_t at = resolve(RELEASE_TIME);
        if (!at)
            return SWOFTY_ASSET_UNAVAILABLE;
        if (!wr<float>(at, held ? FLT_MAX : 0.0f))
            return SWOFTY_ASSET_INVALID;
        exit_held = held;
        if (fast && !held)
            note("[pitlane] fast garage release not applied: its spacing byte has no KB row yet");
        note(std::string("[pitlane] garage exit ") + (held ? "held" : "released"));
        return SWOFTY_ASSET_OK;
    }

    static uintptr_t clock()
    {
        uintptr_t rfs = system(System::red_flag);
        return rfs ? rd<uintptr_t>(rfs + RF_CLOCK) : 0;
    }

    static int pause()
    {
        uintptr_t fn = resolve(ADD_PAUSE), c = clock();
        if (!fn)
            return SWOFTY_ASSET_UNAVAILABLE;
        if (!c)
            return SWOFTY_ASSET_LATE;
        if (paused_clock == c)
            return SWOFTY_ASSET_OK;
        deps.call(fn, c, PAUSE_RED_FLAG, 0);
        paused_clock = c;
        note("[sessions] session clock paused (red flag reason)");
        return SWOFTY_ASSET_OK;
    }

    static int resume()
    {
        uintptr_t fn = resolve(REMOVE_PAUSE), c = clock();
        if (!fn)
            return SWOFTY_ASSET_UNAVAILABLE;
        if (!paused_clock)
            return SWOFTY_ASSET_OK;
        if (c != paused_clock) {
            paused_clock = 0;
            return SWOFTY_ASSET_LATE;
        }
        deps.call(fn, c, PAUSE_RED_FLAG, 0);
        paused_clock = 0;
        note("[sessions] session clock resumed");
        return SWOFTY_ASSET_OK;
    }

    static int run(const Request &r)
    {
        switch (r.op) {
        case Op::show:
            return show();
        case Op::withdraw:
            return withdraw();
        case Op::send:
            return send(r.a);
        case Op::send_all:
            return send_all();
        case Op::hold:
            return hold(r.a != 0, r.b != 0);
        case Op::pause:
            return pause();
        default:
            return resume();
        }
    }

    static int request(Op op, uint32_t a = 0, uint32_t b = 0)
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        if (!on_flow())
            return queue(op, a, b);
        return run({op, a, b});
    }

    // The session ended (the RedFlagSystem went away or changed): the game objects are gone, so only the global release
    // time is put back.
    static void session_ended()
    {
        if (exit_held) {
            uintptr_t at = resolve(RELEASE_TIME);
            wr<float>(at, 0.0f);
            note("[pitlane] session ended with the garage exit held; released");
        }
        exit_held = false;
        flag_system = 0;
        paused_clock = 0;
    }

    static void frame()
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        uintptr_t rfs = system(System::red_flag);
        if (rfs != session) {
            if (session)
                session_ended();
            session = rfs;
        }
        if (flag_system && rfs == flag_system) {
            if (rd<uint8_t>(rfs + RF_STATE) != 1) {
                flag_system = 0;
                note("[race-control] the red flag shown by the core was reset by the game");
            } else if (rd<float>(rfs + RF_COUNTDOWN) < HOLD_FLOOR_S) {
                wr<float>(rfs + RF_COUNTDOWN, HOLD_S);
            }
        }
        std::vector<Request> todo;
        todo.swap(queued);
        for (const Request &r : todo) {
            int res = run(r);
            if (res != SWOFTY_ASSET_OK)
                note("[sessions] queued session operation " + std::to_string(int(r.op)) + " not applied (result " +
                     std::to_string(res) + ")");
        }
    }

    static int op_show() { return request(Op::show); }
    static int op_withdraw() { return request(Op::withdraw); }
    static int op_held()
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        return flag_system ? 1 : 0;
    }
    static int op_frequency(int32_t *value)
    {
        int32_t v = deps.red_flag_option ? deps.red_flag_option() : -1;
        if (v < 0 || v > 3)
            return SWOFTY_ASSET_LATE;
        if (value)
            *value = v;
        return SWOFTY_ASSET_OK;
    }
    static int op_send(uint32_t car) { return car > MAX_VEHICLE ? SWOFTY_ASSET_INVALID : request(Op::send, car); }
    static int op_send_all() { return request(Op::send_all); }
    static int op_hold(int held, int fast) { return request(Op::hold, held ? 1u : 0u, fast ? 1u : 0u); }
    static int op_exit_held()
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        return exit_held ? 1 : 0;
    }
    static int op_pause() { return request(Op::pause); }
    static int op_resume() { return request(Op::resume); }
    static int op_paused()
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        return paused_clock ? 1 : 0;
    }
};

// The core's table entries (session_flags.cpp), installed in SwoftyCoreSessionOps by session_points.cpp.
void setup();
int op_red_flag_show();
int op_red_flag_withdraw();
int op_red_flag_held();
int op_red_flag_frequency(int32_t *value);
int op_garage_send(uint32_t car);
int op_garage_send_all();
int op_garage_exit_hold(int held, int fast);
int op_garage_exit_held();
int op_clock_pause();
int op_clock_resume();
int op_clock_paused();

}
