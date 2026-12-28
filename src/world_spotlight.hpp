#pragma once
#include <algorithm>
#include <array>
#include <cstddef>

namespace ff6 {
// UpdateSpotlightHDMA's midpoint line, expressed as picture-space edges.
// The shallow and steep branches differ in when they publish the x step.
template<typename T, std::size_t Rows, std::size_t Edges>
void spotlight_edge(std::array<std::array<T, Edges>, Rows>& lines, unsigned edge,
                    unsigned start, unsigned end, unsigned top, unsigned base) {
    // Rows beyond the base continue the same ray for a taller viewport.
    // The disabled pair is inverted, so it remains empty after centering.
    for (unsigned y = 0; y < std::min<std::size_t>(top, Rows); ++y)
        lines[y][edge] = edge % 2 ? 0 : 255;
    if (top >= base) return;
    const int step = start >= end ? -1 : 1;
    const unsigned dx = start >= end ? start - end : end - start, dy = base - top;
    int x = static_cast<int>(start);
    unsigned row = top;
    const auto put = [&] {
        lines[row][edge] = static_cast<T>(x);
        ++row;
    };
    if (dx > dy) {
        int error = static_cast<int>(dx / 2);
        while (row < lines.size()) {
            error -= static_cast<int>(dy);
            if (error < 0) { error += static_cast<int>(dx); put(); }
            x += step;
        }
    } else {
        int error = static_cast<int>(dy / 2);
        while (row < lines.size()) {
            error -= static_cast<int>(dx);
            if (error < 0) { error += static_cast<int>(dy); x += step; }
            put();
        }
    }
}
} // namespace ff6
