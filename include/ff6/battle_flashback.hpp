#pragma once
#include "ff6/raster.hpp"
#include <span>

namespace ff6 {
// FilterColors (C2/B442). Each load transforms its working bank exactly once,
// before fades or layer blending. The source bank used by palette scripts stays intact.
constexpr Rgb555 battle_flashback_color(Rgb555 color) {
    const auto mean = ((color & 31U) + ((color >> 5U) & 31U) + ((color >> 10U) & 31U)) / 3U;
    return static_cast<Rgb555>(mean | (mean << 5U));
}
constexpr void filter_battle_flashback(std::span<Rgb555> colors) {
    for (auto& color : colors)
        color = battle_flashback_color(color);
}
} // namespace ff6
