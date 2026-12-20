#pragma once
#include <cstddef>
#include <limits>
#include <span>
#include <vector>

namespace ff6 {
// Find breaks that keep the rows close in length. Ordinary speech can
// have a shorter last row. Favor a pause at the end of a phrase over
// moving one more short word onto that line.
template<class Word, class Line, class PhraseEnd>
void balance_dialogue(std::span<const Word> words, std::span<Line> lines, unsigned limit,
                      unsigned space, std::size_t minimum, bool even_lines, PhraseEnd phrase_end) {
    if (lines.size() < 2 || lines.size() > 8 || words.size() < minimum) return;
    struct Break {
        unsigned cost = std::numeric_limits<unsigned>::max();
        std::size_t end = 0;
    };
    const auto first = lines.front().first;
    const auto count = words.size();
    std::vector<std::vector<Break>> best(lines.size() + 1, std::vector<Break>(count + 1));
    best[0][count].cost = 0;
    for (std::size_t rows = 1; rows <= lines.size(); ++rows) {
        for (std::size_t i = 0; i + rows <= count; ++i) {
            unsigned width = 0;
            for (auto k = i; k < count; ++k) {
                width += words[k].width + (k == i ? 0 : space);
                if (width > limit) break;
                const auto tail = best[rows - 1][k + 1].cost;
                if (tail == std::numeric_limits<unsigned>::max()) continue;
                const auto spare = limit - width;
                auto cost = tail + spare * spare / (!even_lines && rows == 1 ? 2U : 1U);
                const auto last = words[k].last_glyph;
                if (rows > 1 && !phrase_end(last)) cost += 600;
                // Avoid stranding a word or a very short fragment.
                if (width < limit / 3U) cost += 3000;
                if (cost < best[rows][i].cost) best[rows][i] = {cost, k + 1};
            }
        }
        if (rows < minimum || !best[rows][0].end) continue;
        std::size_t at = 0;
        for (std::size_t n = 0; n < rows; ++n) {
            lines[n].first = first + at;
            at = best[rows - n][at].end;
        }
        for (auto& empty : lines.subspan(rows)) empty.first = first + count;
        return;
    }
}
} // namespace ff6
