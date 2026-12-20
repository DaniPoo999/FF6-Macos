#include "ff6/field_menu.hpp"
#include "rom-materials/menu_imp_portrait.macros.inc"
#include "rom-materials/status_upper_cells.macros.inc"
#include "rom-materials/status_portrait_y.macros.inc"
#include "rom-materials/status_icon_origin.macros.inc"
#include "rom-materials/status_label_palette.macros.inc"
#include "rom-materials/main_menu_portrait_x.macros.inc"
#include "rom-materials/status_lower_text_layout.macros.inc"
#include "rom-materials/status_command_cursor_x.macros.inc"
#include "rom-materials/status_command_row_pitch.macros.inc"
#include "rom-materials/status_command_text_rows.macros.inc"
#include "rom-materials/gogo_command_cursor_x.macros.inc"
#include "rom-materials/gogo_command_rows.macros.inc"
#include "rom-materials/menu_navigation_sound_choices.macros.inc"
#include "rom-materials/gogo_command_visible_rows.macros.inc"
#include "rom-materials/gogo_panel_column.macros.inc"
#include "rom-materials/gogo_panel_row_width.macros.inc"
#include "ff6/advance_learning.hpp"
#include <algorithm>
namespace ff6 {
void FieldMenu::change_character(Buttons press, FieldMenuUpdate& out) {
    if (inspected_character_) return;
    if (!held(press, Button::l) && !held(press, Button::r))
        return;
    const auto party = current_menu_party(values_.roster);
    const auto old = character_slot_;
    for (unsigned i = 0; i < 4; ++i) {
        character_slot_ = (character_slot_ + (held(press, Button::r) ? 1U : 3U)) % 4;
        if (party[character_slot_] &&
            character_menu_allowed(party_, values_.roster.characters[*party[character_slot_]],
                                   kind_))
            break;
    }
    if (character_slot_ != old) {
        out.sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8);
        enter_page();
    }
}
void FieldMenu::advance_status(Buttons press, Buttons repeat, FieldMenuUpdate& out) {
    auto& c = values_.roster.characters[selected_character()];
    if (page_ == FieldMenuPage::gogo_commands) {
        move_grid(static_cast<unsigned>(command_candidates_.size()), 1, repeat, out);
        if (cursor_ < scroll_)
            scroll_ = cursor_;
        if (cursor_ >= scroll_ + FF6_ROM_VALUE_GOGO_COMMAND_VISIBLE_ROWS_0)
            scroll_ = cursor_ - (FF6_ROM_VALUE_GOGO_COMMAND_VISIBLE_ROWS_0 - 1);
        if (held(press, Button::b)) {
            out.sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8);
            page_ = FieldMenuPage::status;
            cursor_ = selected_;
        } else if (held(press, Button::a)) {
            c.commands[selected_] = command_candidates_.at(cursor_);
            out.sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 & 255);
            page_ = FieldMenuPage::status;
            cursor_ = selected_;
        }
        return;
    }
    if (held(press, Button::b)) {
        out.sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8);
        transition(inspected_character_ ? FieldMenuPage::closed : FieldMenuPage::main);
        return;
    }
    if (c.properties == 12) {
        const auto before = cursor_;
        if (held(repeat, Button::up))
            cursor_ = (cursor_ + 3) % 4;
        else if (held(repeat, Button::down))
            cursor_ = (cursor_ + 1) % 4;
        if (before != cursor_)
            out.sounds.push_back(FF6_ROM_VALUE_MENU_NAVIGATION_SOUND_CHOICES_0 >> 8);
        if (held(press, Button::a)) {
            out.sounds.push_back(menu_sound_effect(MenuSound::select));
            if (c.commands[cursor_] == 18)
                return;
            flash_start_ = ticks_;
            selected_ = cursor_;
            cursor_ = scroll_ = 0;
            command_candidates_ = menu_gogo_commands(values_.roster, values_.initialized_characters, skills_);
            page_ = FieldMenuPage::gogo_commands;
            return;
        }
    }
    change_character(press, out);
}
// C3/5F25. The two weapon-dependent commands remain visible when unavailable.
static unsigned command_color(std::uint8_t cmd, const EquipmentStats& stats) {
    const auto hands = unsigned{stats.hands[0].effects} | stats.hands[1].effects;
    return (cmd == 11 && !(hands & 128U)) || (cmd == 7 && !(hands & 2U)) ? 1U : 0U;
}
void FieldMenu::draw_command(MenuCanvas& canvas, const Character& c, const EquipmentStats& stats,
                             unsigned slot, int x, int y) const {
    // C3/5EE1 and 612C. Status and Config use the same display rules.
    auto cmd = c.commands[slot];
    if (cmd >= 32 || (cmd == 2 && !menu_mp_visible(values_.roster, c)) ||
        (cmd == 3 && !values_.morph_available) || (cmd == 17 && !values_.on_veldt) ||
        (cmd == 19 && !values_.roster.abilities.dances))
        return;
    for (unsigned j = 0; j < skills_.commands.relic_changes.size(); ++j) {
        const auto& change = skills_.commands.relic_changes[j];
        if ((stats.relic_effects[1] & (1U << (6U - j))) && cmd == change.before) {
            cmd = change.after;
            break;
        }
    }
    canvas.text(assets_.command_names.at(cmd), x, y, command_color(cmd, stats));
}
RasterScene FieldMenu::status_scene() {
    MenuCanvas canvas(assets_, {values_.window_skin, values_.window_colors[values_.window_skin]},
                      values_.font_color, intensity_);
    canvas.windows({"statusmainwindow", "statuscmdwindow", "statustitlewindow"});
    const auto& c = values_.roster.characters[selected_character()];
    const auto stats = calculate_equipment(c, party_, equipment_);
    // Decode final positions from the original tile cells and band schedule.
    // Page address gaps are format metadata; no display-register program runs.
    constexpr std::array<int, 25> lower{
#include "rom-materials/status_lower_text_layout.inc"
    };
    const auto text_y = [](unsigned row) {
        return row < FF6_ROM_VALUE_STATUS_LOWER_TEXT_LAYOUT_0 ? int(row * 8) - 1 : int(row) * FF6_ROM_VALUE_STATUS_LOWER_TEXT_LAYOUT_1 + FF6_ROM_VALUE_STATUS_LOWER_TEXT_LAYOUT_2;
    };
    const bool show_mp = menu_mp_visible(values_.roster, c);
    for (const auto& [id, label] : assets_.captions)
        if (id.starts_with("status")) {
            if (!show_mp && (id == "statusmptext" || id == "statusmpslashtext"))
                continue;
            const unsigned row = label.row + (label.page == 2 ? 32U : 0U);
            canvas.text(label, label.column * 8, label.body ? int(row * 8) - 1 : text_y(row),
                        id.ends_with("percenttext") || id.ends_with("slashtext") ? 0 : FF6_ROM_VALUE_STATUS_LABEL_PALETTE_0);
        }
    canvas.text(assets_.shared.actor_names(c), FF6_ROM_VALUE_STATUS_UPPER_CELLS_0 * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_1 * 8 - 1);
    canvas.status(c.status, c.persistent_effects, FF6_ROM_VALUE_STATUS_ICON_ORIGIN_0, FF6_ROM_VALUE_STATUS_ICON_ORIGIN_1);
    if (const auto id = equipped_esper(values_.roster, skill_progress(), selected_character()))
        canvas.esper_title(assets_.esper_names.at(*id), FF6_ROM_VALUE_STATUS_UPPER_CELLS_2 * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_3 * 8 - 1);
    if (const auto portrait = menu_portrait(c))
        canvas.portrait(*portrait, values_.roster.membership[selected_character()].back_row ? FF6_ROM_VALUE_MAIN_MENU_PORTRAIT_X_0 : FF6_ROM_VALUE_MAIN_MENU_PORTRAIT_X_1, FF6_ROM_VALUE_STATUS_PORTRAIT_Y_0);
    canvas.number(c.level % 100U, 2, FF6_ROM_VALUE_STATUS_UPPER_CELLS_4 * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_5 * 8 - 1);
    canvas.number(c.hp.current, 4, FF6_ROM_VALUE_STATUS_UPPER_CELLS_6 * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_7 * 8 - 1);
    canvas.number(maximum_vital(c.hp, 9999), 4, FF6_ROM_VALUE_STATUS_UPPER_CELLS_8 * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_9 * 8 - 1);
    if (show_mp) {
        canvas.number(c.mp.current, 3, (FF6_ROM_VALUE_STATUS_UPPER_CELLS_10 + 1) * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_11 * 8 - 1);
        canvas.number(maximum_vital(c.mp, 999), 3, (FF6_ROM_VALUE_STATUS_UPPER_CELLS_12 + 1) * 8, FF6_ROM_VALUE_STATUS_UPPER_CELLS_13 * 8 - 1);
    }
    canvas.number(c.experience, 8, 56, text_y(18));
    const auto threshold = c.level >= 99 ? 0U : experience_at_level(party_, c.level + 1U);
    const auto next = threshold > c.experience ? threshold - c.experience : 0U;
    canvas.number(next, 8, 56, text_y(22));
    for (unsigned i = 0; i < 4; ++i)
        canvas.number(stats.attributes[i], 3, 96, text_y(26 + i * 2));
    const std::array<unsigned, 5> right{menu_attack_power(c, items_, stats), stats.defense,
                                        stats.evade, stats.magic_defense, stats.magic_evade};
    for (unsigned i = 0; i < right.size(); ++i)
        canvas.number(right[i], 3, lower[11 + i * 2], lower[12 + i * 2]);
    constexpr int command_x = FF6_ROM_VALUE_STATUS_COMMAND_CURSOR_X_0, command_y = FF6_ROM_VALUE_STATUS_COMMAND_TEXT_ROWS_0;
    constexpr int pitch = FF6_ROM_VALUE_STATUS_COMMAND_ROW_PITCH_0;
    for (unsigned i = 0; i < 4; ++i)
        draw_command(canvas, c, stats, i, command_x + 16, command_y + 4 + int(i) * pitch);
    if (c.properties == 12 && page_ == FieldMenuPage::status)
        canvas.cursor(command_x, command_y + int(cursor_) * pitch);
    if (page_ == FieldMenuPage::gogo_commands) {
        auto result = canvas.finish();
        MenuCanvas panel(assets_, {values_.window_skin, values_.window_colors[values_.window_skin]},
                         values_.font_color, intensity_);
        const auto height =
            static_cast<std::uint8_t>(std::min(unsigned(FF6_ROM_VALUE_GOGO_COMMAND_VISIBLE_ROWS_0 * 3 / 2),
                                              unsigned(command_candidates_.size()) * 3 / 2 + 1));
        // Scroll the status page by nine tiles to expose the command window.
        constexpr int shift = 9 * 8;
        for (auto& layer : result.layers)
            for (auto& line : layer.lines) {
                line.offset_x += shift;
                line.left = std::clamp<std::uint16_t>(8, line.left, line.right);
                line.right = std::clamp<std::uint16_t>(248 - shift, line.left, line.right);
            }
        if (flashing_cursor())
            panel.cursor(command_x + 2 - shift, command_y + int(selected_) * pitch);
        panel.rectangle({0, FF6_ROM_VALUE_GOGO_PANEL_COLUMN_0 - 9,
                         FF6_ROM_VALUE_GOGO_PANEL_ROW_WIDTH_0 & 255,
                         FF6_ROM_VALUE_GOGO_PANEL_ROW_WIDTH_0 >> 8, height});
        for (unsigned i = 0;
             i < FF6_ROM_VALUE_GOGO_COMMAND_VISIBLE_ROWS_0 && scroll_ + i < command_candidates_.size(); ++i) {
            const auto cmd = command_candidates_[scroll_ + i];
            if (cmd < 32)
                panel.text(assets_.command_names[cmd], FF6_ROM_VALUE_GOGO_COMMAND_CURSOR_X_0 - shift + 16,
                           FF6_ROM_VALUE_GOGO_COMMAND_ROWS_0 + 3 +
                               int(i) * FF6_ROM_VALUE_GOGO_COMMAND_ROWS_1, command_color(cmd, stats));
        }
        panel.cursor(FF6_ROM_VALUE_GOGO_COMMAND_CURSOR_X_0 - shift,
                     FF6_ROM_VALUE_GOGO_COMMAND_ROWS_0 +
                         int(cursor_ - scroll_) * FF6_ROM_VALUE_GOGO_COMMAND_ROWS_1);
        auto overlay = panel.finish();
        result.layers.insert(result.layers.end(), overlay.layers.begin(), overlay.layers.end());
        // C3/12B4 applies the BG1 scroll to the portrait after selecting its
        // horizontal page. A short command window exposes its lower edge.
        for (auto& sprite : result.objects->sprites) {
            sprite.x = (sprite.x + 256 - shift) % 256;
            if (sprite.x >= 248 - shift) {
                const int bottom = (int(height) + 3) * 8 - 1;
                const int covered = std::clamp(bottom - sprite.y, 0, int(sprite.height));
                if (covered == sprite.height)
                    continue;
                std::fill_n(sprite.pixels.begin(), covered * sprite.width, 0);
            }
            overlay.objects->sprites.push_back(std::move(sprite));
        }
        result.objects = std::move(overlay.objects);
        return result;
    }
    return canvas.finish();
}
} // namespace ff6
