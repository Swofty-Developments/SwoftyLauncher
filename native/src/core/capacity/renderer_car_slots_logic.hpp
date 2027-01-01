#pragma once

#include "core/capacity/capacity.hpp"
#include "core/guards/engine/param_studio_slots_logic.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>

// Renderer car slots on Steam 1.0.145: Game_GameModule_OnSessionEnter keeps an effects component per car in 27
// renderer module slots (+0xd78..+0xe50), filled for min(cars, 27) cars, and Game_GameRendererModule_Slot58 runs the
// per-car effects (wipers, wheel and tyre instances, wheel parameter records, lap stats) for the same min(cars, 27)
// cars, each into the parameter studio's vehicle slot of its index. The core keeps the slots of the cars from 27 on in
// a side table and runs the effects for every car up to the parameter studio's vehicle slots: the game's 32, or
// VEHICLES once the parameter studio slots plan grew them.
namespace swofty_core::capacity::renderer_car_slots {

inline constexpr size_t STOCK_SLOTS = 27;
static_assert(runtime::param_studio_slots::GAME_SLOTS > STOCK_SLOTS);

inline constexpr size_t limit_for(size_t record_slots) { return record_slots < VEHICLES ? record_slots : VEHICLES; }

inline constexpr size_t cars_for(size_t cars, size_t record_slots)
{
    const size_t limit = limit_for(record_slots);
    return cars < limit ? cars : limit;
}

inline constexpr bool extra(size_t index) { return index >= STOCK_SLOTS && index < VEHICLES; }

class Extras {
public:
    void reset(uint64_t owner)
    {
        owner_.store(0, std::memory_order_release);
        for (size_t i = 0; i < VEHICLES - STOCK_SLOTS; i++) {
            cars_[i].store(0, std::memory_order_relaxed);
            slots_[i].store(0, std::memory_order_relaxed);
        }
        owner_.store(owner, std::memory_order_release);
    }

    void clear(uint64_t owner)
    {
        uint64_t expected = owner;
        if (!owner || !owner_.compare_exchange_strong(expected, 0, std::memory_order_acq_rel))
            return;
        for (size_t i = 0; i < VEHICLES - STOCK_SLOTS; i++) {
            cars_[i].store(0, std::memory_order_release);
            slots_[i].store(0, std::memory_order_release);
        }
    }

    void set(size_t index, uint64_t car, uint64_t component)
    {
        if (!extra(index))
            return;
        const bool live = car != 0 && component != 0;
        cars_[index - STOCK_SLOTS].store(live ? car : 0, std::memory_order_release);
        slots_[index - STOCK_SLOTS].store(live ? component : 0, std::memory_order_release);
    }

    uint64_t get(uint64_t owner, size_t index, uint64_t car) const
    {
        if (!owner || !car || !extra(index) || owner_.load(std::memory_order_acquire) != owner)
            return 0;
        if (cars_[index - STOCK_SLOTS].load(std::memory_order_acquire) != car)
            return 0;
        return slots_[index - STOCK_SLOTS].load(std::memory_order_acquire);
    }

private:
    std::atomic<uint64_t> owner_{0};
    std::atomic<uint64_t> cars_[VEHICLES - STOCK_SLOTS] = {};
    std::atomic<uint64_t> slots_[VEHICLES - STOCK_SLOTS] = {};
};

} // namespace swofty_core::capacity::renderer_car_slots
