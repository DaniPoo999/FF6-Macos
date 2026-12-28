#pragma once
#include "ff6/codecs.hpp"
#include <memory>

namespace ff6 {
// A boundary inside a logical pixel, resolved at display resolution. The
// two colors already include palette, lighting and any foreground occlusion.
struct HorizontalEdge {
    std::uint32_t x{}, fraction{}, left{}, right{}; // Q0.8 fraction, RRGGBBAA
    bool operator==(const HorizontalEdge&) const = default;
};
// The command window and party readout can share a scanline.
using HorizontalEdgeRow = std::array<HorizontalEdge, 2>;

// Up to three scrolling planes can split a field pixel along each axis.
// Each axis holds the inner boundaries in display order (256 = unused)
// and the number of intervals. No grid is active for integer motion.
struct FieldGrid {
    using Axis = std::array<std::uint32_t, 4>;
    Axis x{256,256,256,1}, y{256,256,256,1};
    unsigned count() const { return x[3] * y[3]; }
    bool operator==(const FieldGrid&) const = default;
};
struct FieldSamples {
    FieldGrid grid;
    // One fully composed RRGGBBAA image per interval pair, X first.
    std::vector<std::uint32_t> colors;
    bool operator==(const FieldSamples&) const = default;
};

// Native pixel composition. No video registers, device memories or bus writes.
struct FrameBuffer {
    int width, height;
    std::vector<std::uint32_t> rgba;
    std::vector<HorizontalEdgeRow> edges{};
    std::shared_ptr<const FieldSamples> field{};
    FrameBuffer(int width, int height, std::uint32_t clear);
    void pixel(int x, int y, std::uint32_t color);
};
struct TileDraw {
    const Tile& tile;
    std::span<const std::uint16_t> palette;
    int x, y;
    bool flip_x = false, flip_y = false, transparent_zero = true;
};
void draw_tile(FrameBuffer& output, const TileDraw& draw);
void draw_glyph(FrameBuffer& output, const Glyph& glyph, int x, int y, std::uint32_t color);
} // namespace ff6
