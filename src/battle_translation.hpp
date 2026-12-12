#pragma once
#include "ff6/fit_text.hpp"
#include "ff6/pixel_text.hpp"

namespace ff6 {
// Translators occasionally use typographic punctuation that has no glyph
// in the SNES font. Fold it before measuring, preserving control tags.
inline std::string battle_ascii(std::string_view input) {
    std::string out;
    while (!input.empty()) {
        const auto first = input.front();
        if (static_cast<unsigned char>(first) < 128) {
            out.push_back(first);
            input.remove_prefix(1);
            continue;
        }
        if (input.starts_with("—") || input.starts_with("–")) out += '-';
        else if (input.starts_with("‘") || input.starts_with("’")) out += '\'';
        else if (input.starts_with("“") || input.starts_with("”")) out += '"';
        else if (input.starts_with("…")) out += "...";
        else if (input.starts_with("ｍ")) out += 'm';
        else out += '?';
        input.remove_prefix(1);
        while (!input.empty() && (static_cast<unsigned char>(input.front()) & 0xc0) == 0x80)
            input.remove_prefix(1);
    }
    return out;
}
inline Bytes battle_label(const ContentPack& pack, std::string_view table, unsigned id) {
    return small_menu_text(battle_ascii(pixel_text(pack, table, id)));
}
} // namespace ff6
