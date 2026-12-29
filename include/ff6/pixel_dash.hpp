#pragma once
#include "ff6/content.hpp"
#include "ff6/input.hpp"
#include <array>
#include <cmath>
#include <stdexcept>

namespace ff6 {
inline constexpr std::string_view pixel_dash_resource = "mod_pr_dash_v1";

inline constexpr std::string_view pixel_diagonal_resource = "mod_pr_diagonal_v1";
bool has_pixel_diagonal(const ContentPack& pack);

// Exploration alone consumes the analog sample. Explicit pad/key input has
// priority, even when two opposite directions cancel each other.
constexpr Buttons walk_buttons(Buttons raw, Buttons stick) {
    constexpr auto lr = button(Button::left) | button(Button::right);
    constexpr auto ud = button(Button::up) | button(Button::down);
    if (!(raw & (lr | ud))) raw |= stick;
    if ((raw & lr) == lr) raw &= ~lr;
    if ((raw & ud) == ud) raw &= ~ud;
    return raw;
}
constexpr Buttons walk_stick(std::int16_t x, std::int16_t y) {
    // Radial host dead zone. Compare squared slopes against tan(30°)^2
    // to select the validated ±30° cardinal and ±15° diagonal sectors.
    const std::int64_t xx = std::int64_t{x} * x, yy = std::int64_t{y} * y;
    if (xx + yy < 8192 * 8192) return 0;
    Buttons keys = 0;
    if (3 * xx > yy) keys |= button(x > 0 ? Button::right : Button::left);
    if (3 * yy > xx) keys |= button(y > 0 ? Button::down : Button::up);
    return keys;
}

// Round cumulative distance, never velocity. This makes every step end on
// exactly the sixteenth pixel, with matching distances in either direction.
struct TileStride {
    static constexpr int tile_pixels = 16;
    std::uint8_t duration = 0, elapsed = 0;
    std::int8_t remainder = 0; // Fraction of a tick owed to the next continuous step.
    // Eight-way travel carries time in thirds of a tick with 32 fractional
    // bits. The two signs are latched only for a free two-axis stride.
    std::int64_t time_error = 0;
    std::int8_t dx = 0, dy = 0;
    std::uint8_t speed = 0;
    bool diagonal() const { return dx && dy; }
    static TileStride manual(unsigned rate, bool diagonal, std::int64_t error,
                             unsigned lead = 0) {
        constexpr std::int64_t one = 1LL << 32, root_two = 6074001000LL;
        constexpr auto clock = 3 * one;
        if (rate < 1 || rate > 3 || error < -clock / 2 || error >= clock / 2)
            throw std::logic_error("Invalid exploration pace");
        auto travel = (diagonal ? root_two : one) * (48 / rate);
        if (lead) {
            // A second direction joined a straight world walk. The first
            // pixels have already been paid for. Time only the remaining leg.
            if (!diagonal || rate != 1 || lead >= tile_pixels)
                throw std::logic_error("Invalid exploration turn");
            travel = std::llround(std::hypot(tile_pixels, tile_pixels - lead) * clock);
        }
        const auto total = error + travel;
        TileStride step;
        step.duration = static_cast<std::uint8_t>((total + clock / 2) / clock);
        step.time_error = total - clock * step.duration;
        step.speed = static_cast<std::uint8_t>(rate);
        return step;
    }
    // Use sixteenths of a pixel, the common precision of field parallax
    // and actor positions. Keep whole-pixel trigger tests off both endpoints
    // until arrival. This also keeps slow diagonal velocity nonzero.
    int advance_diagonal() {
        const auto progress = [&](int t) {
            if (!t || t == duration) return t ? 256 : 0;
            const int pos = (256 * t + duration / 2) / duration;
            return pos < 16 ? 16 : pos > 240 ? 240 : pos;
        };
        const int from = progress(elapsed);
        advance();
        return 16 * (progress(elapsed) - from);
    }
    bool operator==(const TileStride&) const = default;
    bool finished() const { return duration && elapsed == duration; }
    unsigned distance(unsigned span = tile_pixels) const {
        return duration ? (span * elapsed + duration / 2U) / duration : 0U;
    }
    unsigned advance() {
        if (!duration || elapsed >= duration)
            throw std::logic_error("Invalid tile stride");
        const auto from = distance();
        ++elapsed;
        return distance() - from;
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
    // Distance back from the prepared position, only for a 3x preview.
    // The second arrival is at pixel 32 on tick 11, so 3*t would already
    // enter an unchecked tile. Use 3*t - 1 instead. The end-of-tile time
    // remainder, expressed in pixels, gives the phase without a render clock.
    int preview_lag(const TileStride& stride) const {
        constexpr int speed = 3;
        if (!ticks[3] || ticks[0] != speed * ticks[3] || !stride.elapsed ||
            stride.duration < TileStride::tile_pixels / speed ||
            stride.duration > (TileStride::tile_pixels + speed - 1) / speed)
            return 0;
        const int remaining = speed * (stride.duration - stride.elapsed);
        const int phase = stride.speed ? static_cast<int>(stride.time_error / (1LL << 32))
                                       : stride.remainder / ticks[3];
        const int target = TileStride::tile_pixels - 1 - phase - remaining;
        return static_cast<int>(stride.distance()) - target;
    }
};
PixelDash load_pixel_dash(const ContentPack& pack);
} // namespace ff6
