#pragma once

#include "ff6/raster.hpp"
#include <algorithm>
#include <array>

namespace ff6::detail {
using BrightnessRow = std::array<unsigned, 32>;

// Quantize each channel before expanding to RGB8. A fractional fade is a
// weighted average of the two displayed levels, including their rounding.
inline const auto& brightness_channels() {
    static const auto channels = [] {
        std::array<BrightnessRow, 16> rows{};
        for (std::uint8_t level = 0; level < rows.size(); ++level) {
            for (Rgb555 value = 0; value < rows[level].size(); ++value) {
                const unsigned n = quantize_intensity_rgb555(value, level);
                rows[level][value] = (n << 3U) | (n >> 2U);
            }
        }
        std::array<BrightnessRow, 241> table{};
        for (unsigned fixed = 0; fixed < table.size(); ++fixed) {
            const auto& lower = rows[fixed / 16U];
            const auto& upper = rows[std::min(15U, fixed / 16U + 1U)];
            const auto fraction = fixed % 16U;
            for (unsigned i = 0; i < lower.size(); ++i)
                table[fixed][i] = (lower[i] * (16U - fraction) + upper[i] * fraction + 8U) / 16U;
        }
        return table;
    }();
    return channels;
}

// The integer frame already contains the first corner. Water and ordinary
// fades often change only one plane, so just one more blend is needed.
// With two changing planes, round only after combining all four corners.
inline std::uint32_t tween_pixel(const BrightnessRow& row, Rgb555 base,
                                 Rgb555 main, Rgb555 sub, ColorBlend op,
                                 ColorTween mt, ColorTween st) {
    const unsigned wx = mt.weight, wy = op == ColorBlend::none ? 0U : st.weight;
    if (!wx && !wy) return 0;
    const auto expand = [&](Rgb555 color, unsigned shift) { return row[(color >> shift) & 31U]; };
    if (!wx || !wy) {
        const auto next = wx ? blend_color(mt.next, sub, op) : blend_color(main, st.next, op);
        const auto weight = wx + wy;
        const auto channel = [&](unsigned shift) {
            return (expand(base, shift) * (128U - weight) + expand(next, shift) * weight + 64U) / 128U;
        };
        return (channel(0) << 24U) | (channel(5) << 16U) | (channel(10) << 8U) | 255U;
    }
    const auto x = blend_color(mt.next, sub, op);
    const auto y = blend_color(main, st.next, op);
    const auto xy = blend_color(mt.next, st.next, op);
    const auto channel = [&](unsigned shift) {
        return (expand(base, shift) * (128U-wx) * (128U-wy) + expand(x, shift) * wx * (128U-wy) +
                expand(y, shift) * (128U-wx) * wy + expand(xy, shift) * wx * wy + 8192U) / 16384U;
    };
    return (channel(0) << 24U) | (channel(5) << 16U) | (channel(10) << 8U) | 255U;
}
} // namespace ff6::detail
