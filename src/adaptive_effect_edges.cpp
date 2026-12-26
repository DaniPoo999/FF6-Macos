#include "adaptive_effect_edges.hpp"
#include <algorithm>
#include <bit>
#include <cmath>

namespace ff6 {
namespace {
struct Span {
    int top, bottom; // inclusive
    int height() const {
        return bottom - top + 1;
    }
    int middle() const {
        return (top + bottom) / 2;
    }
};

// Work in source space. A distance of zero is the last painted column,
// positive distances point into the picture. The empty page on the other
// side is shared by the two margins. Each side can use at most 128 dots.
struct Edge {
    TileLayer& layer;
    int x, step, margin;

    std::size_t cell(int u, int y) const {
        return static_cast<unsigned>(y / 8 * 64 + (x + step * u + 512) % 512 / 8);
    }

    std::uint8_t pixel(int u, int y) const {
        if (y < 0 || y >= 256 || u < 0 || u >= 256)
            return 0;
        const auto& c = layer.cells[cell(u, y)];
        const int xx = (x + step * u) % 8;
        const int yy = y % 8;
        return layer.tiles[c.tile][static_cast<unsigned>((c.flip_y ? 7 - yy : yy) * 8 +
                                                         (c.flip_x ? 7 - xx : xx))];
    }

    void put(int distance, int y, int u, int v) const {
        if (y < 0 || y >= 256)
            return;
        const auto ink = pixel(u, v);
        if (!ink)
            return;
        auto& dst = layer.cells[cell(-distance, y)];
        // The extra cells start on the transparent tile. Preserve indices,
        // priority and palette so the normal fades and color math still run.
        if (!dst.tile) {
            dst = layer.cells[cell(u, v)];
            dst.flip_x = dst.flip_y = false;
            dst.tile = static_cast<std::uint32_t>(layer.tiles.size());
            layer.tiles.emplace_back();
        }
        const int xx = (x - step * distance + 512) % 8;
        layer.tiles[dst.tile][static_cast<unsigned>((y % 8) * 8 + xx)] = ink;
    }

    Span run(int u, int y) const {
        Span s{y, y};
        while (pixel(u, s.top - 1))
            --s.top;
        while (pixel(u, s.bottom + 1))
            ++s.bottom;
        return s;
    }

    // Continue a straight shaft of light. Fit the top and bottom separately
    // so a fan can widen, narrow or end. Require a consistent slope over
    // three samples and retain the original lit border on each side.
    void beam(Span end, bool solid) const {
        if (!pixel(8, end.middle()))
            return;
        const auto mid = run(8, end.middle());
        if (!pixel(16, mid.middle()))
            return;
        const auto inner = run(16, mid.middle());
        int dt = end.top - inner.top, db = end.bottom - inner.bottom;
        const bool straight = std::abs(end.top + inner.top - 2 * mid.top) <= 1 &&
                              std::abs(end.bottom + inner.bottom - 2 * mid.bottom) <= 1;
        if (!straight || (!dt && !db)) {
            // A solid strobe mask can have an irregular border. Continue
            // its local envelope without repeating the entire silhouette.
            if (!solid || end.height() < 24)
                return;
            dt = std::clamp(dt, -8, 8);
            db = std::clamp(db, -8, 8);
        }
        for (int d = 1; d <= margin; ++d) {
            const int a = end.top + int(std::round(dt * d / 16.0));
            const int b = end.bottom + int(std::round(db * d / 16.0));
            if (a > b)
                break;
            for (int y = std::max(0, a); y <= std::min(b, 255); ++y) {
                const int v = y - a <= b - y ? end.top + std::min(y - a, end.height() / 2)
                                             : end.bottom - std::min(b - y, end.height() / 2);
                put(d, y, 0, v);
            }
        }
    }

    // Find the actual diameter of a cropped orb. Only complete a symmetric
    // profile, never mirror an adjacent particle or the entire effect.
    bool orb(Span end) const {
        const int cy = end.middle();
        int extent = 0, diameter = 0;
        while (extent < 96 && pixel(extent, cy)) {
            const auto part = run(extent, cy);
            if (std::abs(part.middle() - cy) > 1)
                return false;
            diameter = std::max(diameter, part.height());
            ++extent;
        }
        const int missing = diameter - extent;
        if (missing <= 0 || missing > extent || diameter < end.height() || extent == 96)
            return false;
        const int mirror = extent - missing;
        if (!pixel(mirror, cy) || std::abs(run(mirror, cy).height() - end.height()) > 4)
            return false;
        for (int d = 1; d <= std::min(margin, missing); ++d) {
            const int u = mirror + d - 1;
            const auto part = run(u, cy);
            for (int y = part.top; y <= part.bottom; ++y)
                put(d, y, u, y);
        }
        return true;
    }

    // Trace the live branch inward until it ends or merges into a flare.
    // Rotate about each endpoint, keeping the stroke direction and the
    // changing colour of the core. Short isolated sparks stay local.
    void bolt(Span end) const {
        std::array<int, 129> centers{};
        centers[0] = end.middle();
        int length = 0;
        for (int u = 1; u <= std::max(margin, 16); ++u) {
            int y = centers[static_cast<unsigned>(u - 1)];
            int r = 0;
            while (r <= 4 && !pixel(u, y + r) && !pixel(u, y - r))
                ++r;
            if (r > 4)
                break;
            y += pixel(u, y + r) ? r : -r;
            const auto stroke = run(u, y);
            if (stroke.height() > 16)
                break;
            centers[static_cast<unsigned>(u)] = stroke.middle();
            length = u;
        }
        if (length < 16)
            return;
        const int rise = centers.front() - centers[static_cast<unsigned>(length)];
        for (int d = 1; d <= margin; ++d) {
            const int segment = (d - 1) / length;
            const int step_in_segment = (d - 1) % length;
            const bool returning = (segment & 1) != 0;
            const int u = returning ? length - step_in_segment : step_in_segment;
            const int v = centers[static_cast<unsigned>(u)];
            for (int y = v - 6; y <= v + 6; ++y) {
                const int target = returning ? y + (segment + 1) * rise
                                             : end.top + end.bottom - y + segment * rise;
                put(d, target, u, y);
            }
        }
    }

    // A broad, ragged plume exiting the page has no straight edge or
    // bilateral symmetry. Finish the cut lobe with its own narrowing rim.
    void plume(Span end) const {
        const int radius = end.height() / 2;
        for (int d = 1; d <= std::min(radius, margin); ++d) {
            const int u = (d - 1) % 16;
            if (!pixel(u, end.middle()))
                break;
            const auto part = run(u, end.middle());
            const int a = end.top + d + std::clamp(part.top - end.top, -5, 5);
            const int b = end.bottom - d + std::clamp(part.bottom - end.bottom, -5, 5);
            if (a > b)
                break;
            for (int y = a; y <= b; ++y) {
                const int v = y - a <= b - y ? part.top + std::min(y - a, part.height() / 2)
                                             : part.bottom - std::min(b - y, part.height() / 2);
                put(d, y, u, v);
            }
        }
    }

    void extend(unsigned colors, bool crosses_page) const {
        for (int y = 0; y < 256; ++y) {
            if (!pixel(0, y))
                continue;
            const auto end = run(0, y);
            y = end.bottom;
            if (colors == 1 || (colors <= 3 && end.height() >= 8)) {
                beam(end, colors == 1 && crosses_page);
            } else if (colors == 3) {
                bolt(end);
            } else if (colors >= 4 && end.height() >= 8 && !orb(end) && end.height() >= 24) {
                plume(end);
            }
        }
    }
};
} // namespace

void extend_effect_edges(TileLayer& layer, int margin) {
    // Masks, copied actors, per-line projections and other occupied quadrants
    // already have real content at those coordinates. Never overwrite it.
    if (layer.lines.empty() || margin <= 0 || margin > 128)
        return;
    const auto scroll = layer.lines.front().offset_x;
    if (layer.columns != 64 || (layer.rows != 32 && layer.rows != 64) ||
        layer.adaptive_ground_art || (!layer.visible && !layer.operand) ||
        layer.cells.size() != 64U * layer.rows || layer.tiles.empty() ||
        scroll < -256 || scroll > 256 ||
        std::ranges::any_of(
            layer.lines,
            [scroll](const auto& line) {
                return line.offset_x != scroll || line.adaptive_clip || line.sample_width != 1;
            }))
        return;
    if (std::ranges::any_of(layer.tiles[0], [](auto p) { return p != 0; }))
        return;
    bool left = false, right = false;
    for (unsigned y = 0; y < 32; ++y) {
        left |= layer.cells[y * 64].tile != 0;
        right |= layer.cells[y * 64 + 31].tile != 0;
    }
    if (!left && !right)
        return;
    unsigned ink = 0;
    std::array<unsigned, 32> rows{};
    std::optional<RasterCell> style;
    for (unsigned i = 0; i < layer.cells.size(); ++i) {
        const auto& c = layer.cells[i];
        if (!c.available || c.tile >= layer.tiles.size())
            return;
        if (!c.tile)
            continue;
        if (i % 64 >= 32 || i >= 32 * 64)
            return;
        unsigned indices = 0;
        for (auto p : layer.tiles[c.tile])
            if (p && p < 16)
                indices |= 1U << p;
        if (!indices)
            continue;
        if (style && (style->depth != c.depth || style->palette != c.palette))
            return;
        style = c;
        ink |= indices;
        rows[i / 64] |= 1U << (i % 64);
    }
    if (scroll != 0) {
        // An advancing front followed by a solid half-page. The direction
        // comes from the published scroll, even when the caster turns.
        const bool from_left = scroll > 0;
        const unsigned tail = from_left ? 0x0000ffffU : 0xffff0000U;
        const unsigned tip = from_left ? 0x80000000U : 1U;
        if (std::ranges::count_if(rows, [](auto r) { return r != 0; }) >= 10 &&
            std::ranges::all_of(rows, [tail](auto r) { return !r || (r & tail) == tail; }) &&
            std::ranges::any_of(rows, [tip](auto r) { return r && !(r & tip); })) {
            // Repeat only the trailing 128 dots. For a left entrance, move
            // the source and its origin together to leave room before x=0.
            // Never wrap a second front ahead of the moving crest.
            layer.wrap_x = false;
            for (unsigned y = 0; y < 32; ++y) {
                auto row = layer.cells.begin() + 64 * y;
                if (from_left)
                    std::copy_backward(row, row + 32, row + 48);
                else
                    std::copy_n(row + 16, 16, row + 32);
            }
            if (from_left)
                for (auto& line : layer.lines)
                    line.offset_x += 128;
        }
        return;
    }
    const auto colors = static_cast<unsigned>(std::popcount(ink));
    if (left)
        Edge{layer, 0, 1, margin}.extend(colors, right);
    if (right)
        Edge{layer, 255, -1, margin}.extend(colors, left);
}
} // namespace ff6
