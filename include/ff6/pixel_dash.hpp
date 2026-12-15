#pragma once
#include "ff6/content.hpp"
#include <array>
#include <stdexcept>

namespace ff6 {
inline constexpr std::string_view pixel_dash_resource = "mod_pr_dash_v1";

// Round cumulative distance, never velocity. This makes every step end on
// exactly the sixteenth pixel, with matching distances in either direction.
struct TileStride {
    static constexpr int tile_pixels = 16;
    std::uint8_t duration = 0, elapsed = 0;
    std::int8_t remainder = 0; // Fraction of a tick owed to the next continuous step.
    bool operator==(const TileStride&) const = default;
    bool finished() const { return duration && elapsed == duration; }
    unsigned advance() {
        if (!duration || elapsed >= duration)
            throw std::logic_error("Invalid tile stride");
        const auto distance = [&](unsigned t) { return (tile_pixels * t + duration / 2U) / duration; };
        const auto from = distance(elapsed);
        return distance(++elapsed) - from;
    }
};

// Extracted intervals indexed by held dash and party footwear. Use their
// ratios against the native walk of one pixel per tick.
struct PixelDash {
    std::array<std::uint8_t, 4> ticks{};
    explicit operator bool() const { return ticks[0] != 0; }
    TileStride begin_step(bool dash, bool shoes, std::int8_t remainder) const {
        const int base = ticks[0];
        if (!base) throw std::logic_error("Missing field movement timing");
        const auto index = (dash ? 1U : 0U) | (shoes ? 2U : 0U);
        const int scaled = TileStride::tile_pixels * ticks[index];
        // Round cumulative time at tile boundaries. A 3x run takes 5, 6, 5
        // ticks, keeping each tile aligned for collision and event checks.
        // Exact paces (walk and 2x) start a fresh sequence.
        const int total = scaled + (scaled % base ? remainder : 0);
        const int duration = (total + base / 2) / base;
        return {static_cast<std::uint8_t>(duration), 0,
                static_cast<std::int8_t>(total - duration * base)};
    }
};
PixelDash load_pixel_dash(const ContentPack& pack);
} // namespace ff6
