#pragma once
#include "ff6/codecs.hpp"
#include <algorithm>
#include <bit>
#include <string>
#include <string_view>

namespace ff6 {
// Both native menu fonts and the battle text renderer use this glyph page.
// Field dialogue uses a different page and different control codes.
inline Bytes small_menu_text(std::string_view ascii) {
    Bytes out;
    out.reserve(ascii.size());
    for (const char c : ascii) {
        if (c >= 'A' && c <= 'Z')
            out.push_back(static_cast<std::uint8_t>(0x80 + c - 'A'));
        else if (c >= 'a' && c <= 'z')
            out.push_back(static_cast<std::uint8_t>(0x9a + c - 'a'));
        else if (c >= '0' && c <= '9')
            out.push_back(static_cast<std::uint8_t>(0xb4 + c - '0'));
        else {
            switch (c) {
            case ' ': out.push_back(0xff); break;
            case '!': out.push_back(0xbe); break;
            case '?': out.push_back(0xbf); break;
            case '/': out.push_back(0xc0); break;
            case ':': out.push_back(0xc1); break;
            case '"': out.push_back(0xc2); break;
            case '\'': out.push_back(0xc3); break;
            case '-': out.push_back(0xc4); break;
            case '.': out.push_back(0xc5); break;
            case ',': out.push_back(0xc6); break;
            case ';': out.push_back(0xc8); break;
            case '#': out.push_back(0xc9); break;
            case '&':
            case '+': out.push_back(0xca); break;
            case '[':
            case '(': out.push_back(0xcb); break;
            case ']':
            case ')': out.push_back(0xcc); break;
            case '%': out.push_back(0xcd); break;
            case '~': out.push_back(0xce); break;
            case '*': out.push_back(0xcf); break;
            case '=': out.push_back(0xd2); break;
            default: out.push_back(0xbf); break;
            }
        }
    }
    return out;
}

// The menu and battle large font starts at field code 32. Its 12 visible
// columns include the right bearing. Keep control, symbol and cursor advances.
inline unsigned text_advance(const Glyph& glyph, unsigned code, unsigned native) {
    if (code == 127) return 3;
    if (code < 32 || code >= 116) return native;
    unsigned ink = 0;
    for (auto row : glyph) ink |= row;
    return ink ? 13U - std::min(12U, static_cast<unsigned>(std::countr_zero(ink))) : native;
}

inline void proportional_widths(std::span<const Glyph> font, std::span<std::uint8_t> widths) {
    if (font.size() < 96 || widths.size() < 128)
        throw std::invalid_argument("Incomplete proportional font");
    for (unsigned i = 0; i < 96; ++i)
        widths[i + 32] = static_cast<std::uint8_t>(text_advance(font[i], i + 32, widths[i + 32]));
}

// Measure the foreground only. One clear column between letters accommodates
// the diagonal shadow. An icon always occupies its own, unmodified tile.
struct SmallLetter {
    std::array<unsigned, 8> columns{};
    unsigned width = 0;
    explicit SmallLetter(const Tile& tile) {
        for (unsigned x = 0; x < 8; ++x) {
            unsigned ink = 0;
            for (unsigned y = 0; y < 8; ++y)
                if (tile[y * 8 + x] >= 2) ink |= 1U << y;
            if (ink || width) columns[width++] = ink;
        }
        while (width && !columns[width - 1]) --width;
        if (!width) width = 3;
    }
};

inline unsigned small_advance(const Tile& tile) {
    return SmallLetter(tile).width + 1U;
}

inline std::size_t small_width(std::span<const Tile> font, ByteView glyphs) {
    if (font.size() < 256) throw std::invalid_argument("Incomplete menu font");
    std::size_t width = 0;
    for (auto c : glyphs) {
        if (!c) break;
        width += small_advance(font[c]);
    }
    return width;
}

// A group of targets can share a long name and differ only by a final
// letter. Keep that identifier readable in the single-line target list.
// The full name remains available to the message and detail renderers.
inline std::string target_list_name(std::span<const Tile> font, std::string name, unsigned cells) {
    const auto first = name.find(' ');
    const auto last = name.rfind(' ');
    if (first < last && first > 0 && last + 2 == name.size() &&
        name.back() >= 'A' && name.back() <= 'Z' &&
        small_width(font, small_menu_text(name)) > cells * 12U) {
        const auto short_name = name.substr(0, first) + name.substr(last);
        if (small_width(font, small_menu_text(short_name)) <= cells * 8U)
            return short_name;
    }
    return name;
}

struct MenuTextRun {
    std::vector<Tile> tiles;
    // Exclusive clip after each input glyph, including its shadow.
    std::vector<unsigned> ends;
};
// A frame can occupy just part of an edge tile. Keep its pixels clear
// without throwing away the rest of that tile or moving the next column.
struct MenuTextInsets {
    unsigned left = 0, right = 0;
};
inline MenuTextRun layout_menu_text(std::span<const Tile> font, ByteView glyphs, std::size_t cells,
                                    bool center = false, MenuTextInsets inset = {}) {
    if (font.size() < 256 || cells > 64 || glyphs.size() > 256)
        throw std::invalid_argument("Invalid label dimensions");
    MenuTextRun result{std::vector<Tile>(cells), {}};
    if (!cells) return result;
    glyphs = glyphs.first(static_cast<std::size_t>(std::ranges::find(glyphs, 0) - glyphs.begin()));
    while (!glyphs.empty() && glyphs.back() == 0xff) glyphs = glyphs.first(glyphs.size() - 1);
    const bool icon = !glyphs.empty() && glyphs.front() >= 0xd8 && glyphs.front() <= 0xea;
    if (icon) {
        result.tiles[0] = font[glyphs.front()];
        result.ends.push_back(8);
        glyphs = glyphs.subspan(1);
    }
    if (glyphs.empty() || (icon && cells == 1)) return result;
    const unsigned extent = static_cast<unsigned>(8 * cells) - (icon ? 8U : 0U);
    if (inset.left >= extent || inset.right >= extent - inset.left)
        throw std::invalid_argument("Label insets leave no text area");
    const unsigned start = (icon ? 8U : 0U) + inset.left;
    const unsigned available = extent - inset.left - inset.right;
    std::vector<SmallLetter> letters;
    std::array<unsigned, 256> index{}, count{};
    unsigned length = 0;
    for (auto code : glyphs) {
        if (!count[code]++) {
            index[code] = static_cast<unsigned>(letters.size());
            letters.emplace_back(font[code]);
        }
        length += letters[index[code]].width + 1;
    }
    // A solid full-width tile needs no trailing space at the outer edge.
    if (glyphs.size() == 1 && letters.front().width == 8 && available == 8 && start % 8 == 0) {
        result.tiles[start / 8] = font[glyphs.front()];
        result.ends.push_back(start + 8);
        return result;
    }
    // Tight rows first shed repeated columns, then narrow the least distinct
    // strokes. Apply each change to every instance of the same letter. Avoid
    // turning the left side of a name into a different typeface from the right.
    while (length > available) {
        unsigned best = 256, at = 0, cost = 1000;
        for (auto code : glyphs) {
            const auto& letter = letters[index[code]];
            if (letter.width <= (code == 0xff ? 2U : 3U)) continue;
            for (unsigned x = 1; x < letter.width; ++x) {
                unsigned diff = letter.columns[x - 1] ^ letter.columns[x];
                const auto score = 16U * static_cast<unsigned>(std::popcount(diff)) +
                                   8U - letter.width + (count[code] > length - available ? 8U : 0U);
                if (score < cost) {
                    cost = score;
                    best = code;
                    at = x;
                }
            }
        }
        if (best == 256) break;
        auto& letter = letters[index[best]];
        letter.columns[at - 1] |= letter.columns[at];
        for (unsigned i = at + 1; i < letter.width; ++i) letter.columns[i - 1] = letter.columns[i];
        --letter.width;
        length -= count[best];
    }
    const auto plot = [&](unsigned x, unsigned y, std::uint8_t color) {
        if (y < 8 && x < available)
            result.tiles[(start + x) / 8][y * 8 + (start + x) % 8] = color;
    };
    unsigned cursor = center && length < available ? (available - length + 1) / 2 : 0;
    const auto position = [&] { return cursor * available / std::max(length, available); };
    for (auto code : glyphs) {
        const auto& letter = letters[index[code]];
        for (unsigned i = 0; i < letter.width; ++i) {
            const unsigned x = position();
            ++cursor;
            for (unsigned y = 0; y < 8; ++y) {
                if (!(letter.columns[i] & (1U << y))) continue;
                plot(x + 1, y + 1, 1);
                plot(x, y, 3);
            }
        }
        ++cursor;
        result.ends.push_back(start + position());
    }
    return result;
}
inline std::vector<Tile> fit_text(std::span<const Tile> font, ByteView glyphs, std::size_t cells,
                                  bool center = false) {
    return layout_menu_text(font, glyphs, cells, center).tiles;
}
} // namespace ff6
