#pragma once
#include "ff6/fit_text.hpp"
#include "ff6/pixel_text.hpp"

namespace ff6 {
// Translated battle lists keep a two-tile lane for the hand before each
// label. Width includes any leading icon. Use the same geometry to build
// the label atlas, lay out the text programs and position the cursor.
struct BattleListColumns {
    std::uint8_t first, width;
    static constexpr unsigned hand = 2;
    constexpr unsigned end(unsigned column) const {
        return first + column * (width + hand) + width;
    }
    constexpr std::uint8_t cursor(unsigned column) const {
        return static_cast<std::uint8_t>((end(column) - width - hand) * 8);
    }
};
inline constexpr BattleListColumns translated_spells{3, 8};  // stops before the MP panel
inline constexpr BattleListColumns translated_skills{2, 13}; // full-width two-column lists
inline constexpr BattleListColumns translated_summon{11, 11};
inline constexpr unsigned translated_item_width = 15; // includes icon, excludes quantity
inline constexpr unsigned translated_lore_width = 18;

// The closed readout and Control each have twelve cells. The former
// starts at the frame, the latter after the hand. Both end before party text.
inline constexpr BattleListColumns translated_control{2, 12};
inline constexpr unsigned translated_enemy_width = 12;
inline constexpr MenuTextInsets control_insets{0, 5};
inline constexpr MenuTextInsets enemy_insets{4, 4};

// Field text uses code 127 for a space. Battle text uses 255 on the
// menu page, addressed like all other battle glyphs by subtracting 96.
inline void battle_proportional_widths(std::span<const Glyph> font,
                                       std::array<std::uint8_t, 256>& widths) {
    proportional_widths(font, widths);
    widths[255 - 96] = widths[127];
}

struct BattleReadoutAssets;
struct TileLayer;
bool draw_translated_hand(const BattleReadoutAssets& assets, unsigned hand,
                          unsigned identity, TileLayer& layer);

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
