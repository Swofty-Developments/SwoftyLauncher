#pragma once
#include "core/render/postfx/view_logic.hpp"

#include <string>

namespace render::postfx {

constexpr uint32_t STOCK_LENS_VIEWS =
    (1u << COCKPIT) | (1u << TCAM) | (1u << TCAM_OFFSET) | (1u << NOSE) | (1u << NOSE_ALT) | (1u << WING);

class StockLensRequest {
public:
    bool set(const std::string &owner, const std::string &pass, bool enable)
    {
        if (!addon.empty() && (owner != addon || pass != name))
            return false;
        if (!enable) {
            addon.clear();
            name.clear();
            ready = false;
        } else if (addon.empty()) {
            addon = owner;
            name = pass;
            ready = false;
        }
        return true;
    }

    bool matches(const std::string &owner, const std::string &pass) const
    {
        return !addon.empty() && owner == addon && pass == name;
    }

    void recorded(unsigned frame, uint32_t serial)
    {
        ready = true;
        last_frame = frame;
        last_serial = serial;
    }

    bool eligible(unsigned frame, uint32_t serial, const When &when, uint32_t view, uint32_t flags, bool valid) const
    {
        return ready && serial == last_serial && frame - last_frame <= 1 && view < VIEWS && (STOCK_LENS_VIEWS & (1u << view)) &&
               when.views && !(flags & (MENU | CUTSCENE | PHOTO | SPECTATING)) && !ineligible(when, view, flags, valid);
    }

private:
    std::string addon, name;
    unsigned last_frame = 0;
    uint32_t last_serial = 0;
    bool ready = false;
};

}
