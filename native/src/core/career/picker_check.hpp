#pragma once

#include "core/career/wizard_choice_logic.hpp"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <thread>
#include <utility>

// The check for the team picker's routes (wizard_choices.cpp) as the game's threads see it: it reads files on a thread
// of its own, nothing waits for it, and a team icons step built before its answer gets the choices once it is there.
// Free of the game so the host test can run it.
namespace career::wizard::picker_check {

class Check {
public:
    // Runs read, which answers whether the choices may show, once on a thread of its own.
    template <class F> void start(F read)
    {
        if (!started_.exchange(true))
            std::thread([this, read = std::move(read)] {
                state_ = read() ? choice_logic::Routes::present : choice_logic::Routes::missing;
            }).detach();
    }
    choice_logic::Routes routes() const { return state_.load(); }

private:
    std::atomic<bool> started_{false};
    std::atomic<choice_logic::Routes> state_{choice_logic::Routes::unknown};
};

// The team icons step's view model as it was built: its vtable, its wizard and its tile list's node. A step that is gone
// or built anew no longer reads the same.
struct Step {
    uintptr_t vm = 0, table = 0, wizard = 0, list = 0;
    bool operator==(const Step &) const = default;
};

// The step built last, while it lacks choices only because the answer was not there.
class Late {
public:
    void built(const Step &s, bool lacks)
    {
        std::lock_guard<std::mutex> g(lock_);
        step_ = lacks ? s : Step{};
        waits_ = lacks;
    }
    // The step to add the choices to: once, when the routes are there. An answer that they are missing ends the wait.
    std::optional<Step> due(choice_logic::Routes r)
    {
        if (!waits_.load() || r == choice_logic::Routes::unknown)
            return {};
        std::lock_guard<std::mutex> g(lock_);
        if (!waits_.exchange(false) || r != choice_logic::Routes::present)
            return {};
        return step_;
    }

private:
    std::mutex lock_;
    std::atomic<bool> waits_{false};
    Step step_;
};

}
