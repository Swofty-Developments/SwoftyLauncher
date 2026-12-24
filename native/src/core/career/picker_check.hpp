#pragma once

#include "core/career/wizard_choice_logic.hpp"

#include <atomic>
#include <thread>
#include <utility>

// The check for the team picker's routes (wizard_choices.cpp) as the game's threads see it: it reads files on a thread
// of its own and nothing waits for it. Free of the game so the host test can run it.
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

}
