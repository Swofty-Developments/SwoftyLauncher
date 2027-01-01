#include "core/apply/content/appliers.hpp"
#include "core/runtime/env_switch.hpp"
#include "core/runtime/runtime.hpp"

#include <swofty/mixin.hpp>

namespace runtime {

// The most race cars the engine's stock tables hold.
constexpr size_t STOCK_FIELD = 26;

void field_size_setup()
{
    const size_t field = swofty_core::apply::content::largest_box_field();
    if (field <= STOCK_FIELD)
        return;
    env_switch::big_field.store(true, std::memory_order_release);
    swofty::log("[cap] an installed addon fields %zu cars: the capacity switches for more than %zu are on "
                "(SWOFTY_CAP_<name>=0 turns one off)",
                field, STOCK_FIELD);
}

}
