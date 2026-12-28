#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

namespace ff6 {
template<class Particle>
Particle* emit_world_splash(std::array<Particle, 10>& slots, unsigned first,
                            std::uint8_t& spare_emissions, std::uint8_t& drift,
                            std::uint8_t next_drift) {
    // EE/505D, EE/54B2 and EE/56AB stop at the end of bank one. Starting
    // in bank two can therefore consume 20 offscreen emissions before
    // wrapping to bank one. Only the shared drift survives those spawns.
    const auto idle = [](const auto& splash) { return !splash.phase; };
    const auto begin = slots.begin() + first;
    const auto end = begin + 5;
    auto slot = std::find_if(begin, end, idle);
    if (slot == end && first) {
        if (spare_emissions < 20) {
            ++spare_emissions;
            drift = next_drift;
            return nullptr;
        }
        slot = std::find_if(slots.begin(), begin, idle);
        if (slot == begin) return nullptr;
    }
    if (slot == end) return nullptr;
    drift = next_drift;
    return &*slot;
}
} // namespace ff6
