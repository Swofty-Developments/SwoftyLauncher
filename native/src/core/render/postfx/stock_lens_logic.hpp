#pragma once
#include "core/render/postfx/view_logic.hpp"
#include "core/render/stock_lens.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <string>
#include <vector>

namespace render::postfx {

constexpr uint32_t STOCK_LENS_VIEWS =
    (1u << COCKPIT) | (1u << TCAM) | (1u << TCAM_OFFSET) | (1u << NOSE) | (1u << NOSE_ALT) | (1u << WING);

// Each target has one view mask for each combination of paused and replay.
// Draw hooks consult it with the current view, including on the first frame of a camera switch.
class StockLensSnapshot {
    static constexpr size_t TARGETS = static_cast<size_t>(StockEffect::dry_screen_splats) + 1;
    static constexpr uint32_t MODES = (PAUSED | REPLAY) + 1;
    static_assert(MODES * VIEWS <= 64);

public:
    using Masks = std::array<uint64_t, TARGETS>;

    static uint64_t view_mask(const When &when)
    {
        const uint64_t views = when.views & STOCK_LENS_VIEWS;
        uint64_t mask = 0;
        for (uint32_t mode = 0; mode < MODES; ++mode)
            if (!(when.skip & mode))
                mask |= views << (mode * VIEWS);
        return mask;
    }

    void publish(const Masks &masks)
    {
        for (size_t i = 0; i < state.size(); ++i)
            if (state[i].load(std::memory_order_relaxed) != masks[i])
                state[i].store(masks[i], std::memory_order_relaxed);
    }

    bool suppresses(StockEffect target, uint32_t view, uint32_t flags, bool valid) const
    {
        if (!valid || view >= VIEWS || (flags & (MENU | CUTSCENE | PHOTO | SPECTATING)))
            return false;
        const uint32_t mode = flags & (PAUSED | REPLAY);
        return (state[static_cast<size_t>(target)].load(std::memory_order_relaxed) & (uint64_t{1} << (mode * VIEWS + view))) != 0;
    }

private:
    std::array<std::atomic<uint64_t>, TARGETS> state{};
};

class StockLensRequests {
    struct Request {
        std::string addon, pass;
        StockEffect target;
        const void *module;
    };

public:
    bool empty() const { return requests.empty(); }

    bool set(const std::string &addon, const std::string &pass, bool enabled, StockEffect target, const void *module)
    {
        if (is_revoked(module))
            return false;
        auto matches = [&](const Request &request) {
            return request.addon == addon && request.pass == pass && request.target == target;
        };
        if (!enabled) {
            std::erase_if(requests, matches);
            return true;
        }
        if (std::none_of(requests.begin(), requests.end(),
                         [&](const Request &request) { return matches(request) && request.module == module; }))
            requests.push_back({addon, pass, target, module});
        return true;
    }

    bool is_revoked(const void *module) const { return std::find(revoked.begin(), revoked.end(), module) != revoked.end(); }

    bool revoke_module(const void *module)
    {
        if (!is_revoked(module))
            revoked.push_back(module);
        return std::erase_if(requests, [module](const Request &request) { return request.module == module; }) != 0;
    }

    void retry_module(const void *module) { std::erase(revoked, module); }

    void add_views(StockLensSnapshot::Masks &masks, const std::string &addon, const std::string &pass, const When &when) const
    {
        const uint64_t views = StockLensSnapshot::view_mask(when);
        for (const auto &request : requests)
            if (request.addon == addon && request.pass == pass)
                masks[static_cast<size_t>(request.target)] |= views;
    }

private:
    std::vector<Request> requests;
    std::vector<const void *> revoked;
};

}
