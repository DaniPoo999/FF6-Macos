#pragma once
#include "ff6/content.hpp"
#include <array>
#include <stdexcept>

namespace ff6 {
inline constexpr std::string_view pixel_dash_resource = "mod_pr_dash_v1";

// One tile in session ticks, indexed by held dash and the party footwear effect.
// An absent resource leaves the original movement and scheduler untouched.
struct PixelDash {
    std::array<std::uint8_t, 4> ticks{};
    explicit operator bool() const { return ticks[0] != 0; }
    std::uint8_t duration(bool dash, bool shoes) const {
        return ticks[(dash ? 1U : 0U) | (shoes ? 2U : 0U)];
    }
};
PixelDash load_pixel_dash(const ContentPack& pack);

// Round cumulative distance, never velocity. This makes every step end on
// exactly the sixteenth pixel, with matching distances in either direction.
struct TileStride {
    std::uint8_t duration = 0, elapsed = 0;
    bool operator==(const TileStride&) const = default;
    unsigned advance() {
        if (!duration || elapsed >= duration)
            throw std::logic_error("Invalid tile stride");
        const auto distance = [&](unsigned t) { return (16U * t + duration / 2U) / duration; };
        const auto from = distance(elapsed);
        return distance(++elapsed) - from;
    }
};
} // namespace ff6
