#pragma once
#include "core/render/postfx/view_logic.hpp"
#include "core/render/stock_lens.hpp"

#include <algorithm>
#include <atomic>
#include <string>
#include <vector>

namespace render::postfx {

constexpr uint32_t STOCK_LENS_VIEWS =
    (1u << COCKPIT) | (1u << TCAM) | (1u << TCAM_OFFSET) | (1u << NOSE) | (1u << NOSE_ALT) | (1u << WING);

constexpr uint32_t stock_effect_bit(StockEffect target) { return 1u << static_cast<uint32_t>(target); }

// Pipeline writers serialize through their existing lock. Stock draw hooks
// read the camera serial and the ready targets together without taking it.
class StockLensSnapshot {
public:
    void publish(uint32_t serial, uint32_t targets)
    {
        const uint64_t next = targets ? (uint64_t(serial) << 32) | targets : 0;
        if (state.load(std::memory_order_relaxed) != next)
            state.store(next, std::memory_order_release);
    }

    bool allows(StockEffect target, uint32_t serial, bool valid) const
    {
        const uint64_t ready = state.load(std::memory_order_acquire);
        return valid && uint32_t(ready >> 32) == serial && (uint32_t(ready) & stock_effect_bit(target));
    }

private:
    std::atomic<uint64_t> state{0};
};

class StockLensRequests {
    struct Request {
        std::string addon, pass;
        StockEffect target;
        unsigned last_frame = 0;
        uint32_t last_serial = 0;
        bool ready = false;
    };

    static auto find(auto &requests, const std::string &addon, const std::string &pass, StockEffect target)
    {
        return std::find_if(requests.begin(), requests.end(), [&](const Request &request) {
            return request.addon == addon && request.pass == pass && request.target == target;
        });
    }

public:
    bool empty() const { return requests.empty(); }

    bool forget_recording(const std::string &addon, const std::string &pass)
    {
        bool changed = false;
        for (auto &request : requests)
            if (request.addon == addon && request.pass == pass && request.ready) {
                request.ready = false;
                changed = true;
            }
        return changed;
    }

    void set(const std::string &addon, const std::string &pass, bool enabled, StockEffect target = StockEffect::lens_waterdrops)
    {
        auto it = find(requests, addon, pass, target);
        if (enabled && it == requests.end())
            requests.push_back({addon, pass, target});
        else if (!enabled && it != requests.end())
            requests.erase(it);
    }

    void recorded(const std::string &addon, const std::string &pass, unsigned frame, uint32_t serial)
    {
        for (auto &request : requests)
            if (request.addon == addon && request.pass == pass) {
                request.ready = true;
                request.last_frame = frame;
                request.last_serial = serial;
            }
    }

    bool eligible(const std::string &addon, const std::string &pass, unsigned frame, uint32_t serial, const When &when,
                  uint32_t view, uint32_t flags, bool valid, StockEffect target = StockEffect::lens_waterdrops) const
    {
        if (view >= VIEWS || !(STOCK_LENS_VIEWS & (1u << view)) || !when.views ||
            (flags & (MENU | CUTSCENE | PHOTO | SPECTATING)) || ineligible(when, view, flags, valid))
            return false;
        const auto it = find(requests, addon, pass, target);
        return it != requests.end() && it->ready && serial == it->last_serial && frame - it->last_frame <= 1;
    }

private:
    std::vector<Request> requests;
};

}
