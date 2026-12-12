#pragma once
#include "ff6/codecs.hpp"
#include <algorithm>
#include <bit>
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

// Fit a translated label into the existing cells. Preserve the native spacing
// when possible. For longer names, drop side bearings and thin repeated strokes
// before sacrificing any distinct columns. Keep one pixel of separation between
// letters and never squeeze the leading equipment or spell icon.
inline std::vector<Tile> fit_text(std::span<const Tile> font, ByteView glyphs, std::size_t cells) {
    if (font.size() < 256 || cells > 64 || glyphs.size() > 256)
        throw std::invalid_argument("Invalid label dimensions");
    std::vector<Tile> result(cells);
    if (!cells) return result;
    glyphs = glyphs.first(static_cast<std::size_t>(std::ranges::find(glyphs, 0) - glyphs.begin()));
    while (!glyphs.empty() && glyphs.back() == 0xff) glyphs = glyphs.first(glyphs.size() - 1);
    if (glyphs.size() <= cells) {
        for (std::size_t i = 0; i < glyphs.size(); ++i)
            result[i] = font[glyphs[i]];
        return result;
    }
    const bool icon = glyphs.front() >= 0xd8 && glyphs.front() <= 0xea && cells > 1;
    if (icon) {
        result[0] = font[glyphs.front()];
        glyphs = glyphs.subspan(1);
    }
    struct Letter {
        std::array<unsigned, 8> columns{};
        unsigned width = 0;
    };
    std::vector<Letter> letters;
    std::size_t length = 0;
    for (const auto code : glyphs) {
        Letter letter;
        for (unsigned x = 0; x < 8; ++x) {
            unsigned ink = 0;
            for (unsigned y = 0; y < 8; ++y)
                if (font[code][y * 8 + x] >= 2) ink |= 1U << y;
            if (ink || letter.width) letter.columns[letter.width++] = ink;
        }
        while (letter.width && !letter.columns[letter.width - 1]) --letter.width;
        if (!letter.width) letter.width = 3;
        letters.push_back(letter);
        length += letter.width + 1;
    }
    const auto available = 8 * (cells - (icon ? 1U : 0U));
    while (length > available) {
        Letter* best = nullptr;
        unsigned at = 0, cost = 100;
        for (auto& letter : letters) {
            for (unsigned x = 1; x < letter.width; ++x) {
                unsigned diff = letter.columns[x - 1] ^ letter.columns[x];
                auto score = 8U * static_cast<unsigned>(std::popcount(diff)) + 8U - letter.width;
                if (score < cost) {
                    cost = score;
                    best = &letter;
                    at = x;
                }
            }
        }
        if (!best) break;
        best->columns[at - 1] |= best->columns[at];
        for (unsigned i = at + 1; i < best->width; ++i)
            best->columns[i - 1] = best->columns[i];
        --best->width;
        --length;
    }
    const auto start = icon ? 8U : 0U;
    const auto plot = [&](std::size_t x, unsigned y, std::uint8_t color) {
        if (y < 8 && x < available)
            result[(start + x) / 8][y * 8 + x % 8] = color;
    };
    std::size_t cursor = 0;
    for (const auto& letter : letters) {
        for (unsigned i = 0; i < letter.width; ++i) {
            const auto x = cursor++ * available / std::max(length, available);
            for (unsigned y = 0; y < 8; ++y) {
                if (!(letter.columns[i] & (1U << y))) continue;
                plot(x + 1, y + 1, 1);
                plot(x, y, 3);
            }
        }
        ++cursor;
    }
    return result;
}
} // namespace ff6
