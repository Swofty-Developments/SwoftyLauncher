#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace runtime::era {

// One log line per replay load (diagnostic): a crash report alone does not say which file was opened, whether it came
// through the full load the replay checks hang on, or what it held. The line is written when the session first applies a
// recorded state, or at once for a full load the game failed. Not thread safe.

constexpr size_t REPLAY_NAME_MAX = 128;

// The name without its folder, which can hold the Windows user name.
inline std::string replay_file_name(const std::string &path)
{
    const size_t cut = path.find_last_of("\\/");
    std::string name = path.substr(cut == std::string::npos ? 0 : cut + 1).substr(0, REPLAY_NAME_MAX);
    for (char &c : name)
        if (static_cast<unsigned char>(c) < 0x20)
            c = '?';
    return name;
}

struct ReplayLoadNote {
    std::string file, header_file;
    bool full = false, theatre = false, pending = false;
    int result = 0, header_result = 0, track = -1;
    int64_t cars = -1;
    std::vector<uint16_t> teams;

    void route(bool to_theatre)
    {
        theatre = to_theatre;
        full = false;
        header_file.clear();
    }

    // A call of the game's replay load. The line of a full load that failed, since no session follows it.
    std::optional<std::string> loaded(const std::string &path, bool whole, int code)
    {
        if (!whole) {
            header_file = replay_file_name(path);
            header_result = code;
            return std::nullopt;
        }
        file = replay_file_name(path);
        full = true;
        result = code;
        if (!code)
            return std::nullopt;
        track = -1, cars = -1, teams.clear(), pending = false;
        std::string out = line(-1);
        full = false;
        return out;
    }

    // StateLoadSession Entering: the manager's session entrants, a replay's once it has been read.
    void session(int stat_id, int64_t entrants, std::vector<uint16_t> ids)
    {
        track = stat_id;
        cars = entrants;
        teams = std::move(ids);
        pending = true;
    }

    // A recorded state is about to be applied. `no_cars`: the replay holds car records and the session has none.
    std::optional<std::string> read_start(int64_t session_vehicles, bool no_cars)
    {
        if (!pending || !(full || theatre || no_cars))
            return std::nullopt;
        std::string out = line(session_vehicles);
        pending = false;
        full = false;
        return out;
    }

private:
    std::string line(int64_t session_vehicles) const
    {
        auto number = [](int64_t n) { return n < 0 ? std::string("-") : std::to_string(n); };
        std::string ids;
        for (uint16_t id : teams)
            ids += (ids.empty() ? "" : ",") + std::to_string(id);
        const std::string name = full ? (file.empty() ? "?" : file)
                                 : header_file.empty()
                                     ? "?"
                                     : header_file + " (header read, result " + std::to_string(header_result) + ")";
        return std::string("[replay] load: file ") + name + ", full-load hook " + (full ? "passed" : "not passed") + ", result " +
               (full ? std::to_string(result) : "-") + ", track stat id " + number(track) + ", cars " + number(cars) +
               ", teams " + (ids.empty() ? "-" : ids) + ", session vehicles " + number(session_vehicles);
    }
};

}
