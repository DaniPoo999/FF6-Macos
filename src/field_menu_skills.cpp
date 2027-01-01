#include "ff6/field_menu.hpp"
#include "rom-materials/menu_imp_portrait.macros.inc"
#include "rom-materials/menu_healing_sound.macros.inc"
#include "rom-materials/skills_vital_columns.macros.inc"
#include "rom-materials/skills_equipped_esper_column.macros.inc"
#include "rom-materials/skills_status_x.macros.inc"
#include "rom-materials/skills_vital_rows.macros.inc"
#include "rom-materials/skills_equipped_esper_row.macros.inc"
#include "rom-materials/skills_status_y.macros.inc"
#include "rom-materials/main_menu_portrait_x.macros.inc"
#include "rom-materials/status_portrait_y.macros.inc"
#include "rom-materials/skills_scroll_rates.macros.inc"
#include "rom-materials/skills_scroll_y.macros.inc"
#include "rom-materials/skills_esper_error_hold.macros.inc"
#include "rom-materials/shop_sell_scroll_x.macros.inc"
#include "rom-materials/skills_esper_name_column.macros.inc"
#include "rom-materials/skills_esper_name_row.macros.inc"
#include "rom-materials/skills_esper_spell_column.macros.inc"
#include "rom-materials/skills_esper_progress_column.macros.inc"
#include "rom-materials/skills_esper_spell_first_row.macros.inc"
#include "rom-materials/skills_esper_bonus_column.macros.inc"
#include "rom-materials/skills_esper_bonus_row.macros.inc"
#include "rom-materials/skills_esper_error_column.macros.inc"
#include "rom-materials/skills_esper_error_row.macros.inc"
#include "rom-materials/skills_list_cost_column.macros.inc"
#include "rom-materials/skills_list_cost_row.macros.inc"
#include "rom-materials/skills_target_name_column.macros.inc"
#include "rom-materials/skills_target_name_row.macros.inc"
#include "rom-materials/skills_target_cost_column.macros.inc"
#include "rom-materials/skills_target_cost_row.macros.inc"
#include "rom-materials/skills_target_window_column.macros.inc"
#include "rom-materials/skills_target_window_height.macros.inc"
#include "rom-materials/skills_esper_cursor_name_x.macros.inc"
#include "rom-materials/skills_esper_cursor_detail_x.macros.inc"
#include "rom-materials/skills_esper_cursor_y.macros.inc"
#include "rom-materials/skills_esper_cursor_pitch.macros.inc"
#include "rom-materials/main_menu_target_scroll.macros.inc"
#include "rom-materials/item_detail_learn_multiplier_glyph.macros.inc"
#include "rom-materials/skills_target_window_row_width.macros.inc"
#include "rom-materials/skills_list_magic_column_step.macros.inc"
#include "rom-materials/skills_list_other_column_step.macros.inc"
#include "rom-materials/skills_list_row_steps.macros.inc"
#include "rom-materials/skills_list_cursor_y.macros.inc"
#include "rom-materials/skills_list_cursor_x.macros.inc"
#include "rom-materials/skills_list_name_column.macros.inc"
#include "rom-materials/skills_list_text_scroll.macros.inc"
#include "rom-materials/skills_description_column.macros.inc"
#include "rom-materials/skills_description_scrolled_y.macros.inc"
#include "rom-materials/skills_text_vertical_scroll.macros.inc"
#include "rom-materials/item_detail_label_palette.macros.inc"
#include "rom-materials/skills_character_label_palette.macros.inc"
#include "rom-materials/skills_character_hp_caption_scroll.macros.inc"
#include "rom-materials/skills_character_mp_caption_scroll.macros.inc"
#include "rom-materials/config_select_publication_cue.macros.inc"
#include "rom-materials/config_move_publication_cue.macros.inc"
#include "rom-materials/skills_sparse_rows.macros.inc"
#include "rom-materials/skills_dense_rows.macros.inc"
#include "rom-materials/skills_single_column.macros.inc"
#include "rom-materials/skills_double_columns.macros.inc"
#include "rom-materials/skills_magic_scroll_maximum.macros.inc"
#include "rom-materials/skills_option_enabled_palette.macros.inc"
#include "rom-materials/skills_option_disabled_palette.macros.inc"
#include "rom-materials/skills_list_enabled_palette.macros.inc"
#include "rom-materials/skills_list_disabled_palette.macros.inc"
#include "rom-materials/skills_target_default_palette.macros.inc"
#include "rom-materials/skills_character_default_palette.macros.inc"
#include "rom-materials/skills_equipped_esper_palette.macros.inc"
#include "rom-materials/skills_esper_detail_palette.macros.inc"
#include "rom-materials/skills_esper_name_default_palette.macros.inc"
#include "rom-materials/skills_esper_error_palette.macros.inc"
#include "rom-materials/skills_blitz_input_palette.macros.inc"
#include "rom-materials/skills_lore_cost_palette.macros.inc"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_learning.hpp"
#include "ff6/advance_magic.hpp"
#include "ff6/fit_text.hpp"
#include <algorithm>
#include <numeric>
namespace ff6 {
FieldMenu::AdvanceSkills::AdvanceSkills(const ContentPack& pack, const MenuLayoutAssets& assets) {
    const auto magic = decode_advance_magic(pack.get(advance_magic_resource));
    const auto labels = decode_advance_catalog(pack.get(advance_labels_resource),
                                               AdvanceFeature::adventures, true);
    espers = magic.espers;
    for (unsigned i = 0; i < espers.size(); ++i) {
        esper_descriptions[i] = labels[10 + i].text;
        summon_costs[i] = magic.summons[i].original_mp_cost;
    }
    constexpr std::array<unsigned, 3> starts{0, 24, 45};
    for (unsigned i = 0; i < spell_names.size(); ++i) {
        categories[i] = labels[i].category.value();
        const auto icon = assets.attack_names[starts.at(categories[i])].glyphs.at(0);
        auto glyphs = small_menu_text(labels[i].text);
        glyphs.insert(glyphs.begin(), icon);
        spell_names[i] = {std::move(glyphs), 7};
        spell_descriptions[i] = labels[7 + i].text;
        spell_costs[i] = magic.spells[i].original_mp_cost;
    }
}
const AdvanceProgress* FieldMenu::skill_progress() const {
    return advance_skills_ ? &values_.advance.value() : nullptr;
}
const MenuName& FieldMenu::magic_name(unsigned id) const {
    return id < 54 ? assets_.attack_names[id] : advance_skills_.value().spell_names.at(id - 54);
}
std::optional<std::uint8_t> FieldMenu::esper_owner(std::uint8_t id) const {
    for (std::uint8_t i = 0; i < values_.roster.characters.size(); ++i)
        if (equipped_esper(values_.roster, skill_progress(), i) == id)
            return i;
    return {};
}
void FieldMenu::skill_description(MenuCanvas& c, unsigned id, bool summon) const {
    constexpr int x = FF6_ROM_VALUE_SKILLS_DESCRIPTION_COLUMN_0 * 8;
    constexpr int y = FF6_ROM_VALUE_SKILLS_DESCRIPTION_SCROLLED_Y_0 + 3;
    if (summon && id >= 27)
        c.description(advance_skills_.value().esper_descriptions.at(id - 27), x, y,
                      description_ticks_);
    else if (!summon && id >= 54)
        c.description(advance_skills_.value().spell_descriptions.at(id - 54), x, y,
                      description_ticks_);
    else
        c.description(summon ? assets_.esper_descriptions[id] : assets_.magic_descriptions[id],
                      x, y, description_ticks_);
}
std::uint8_t FieldMenu::skill_cost(std::uint8_t id, const EquipmentStats& stats) const {
    if (skill_ == 0 && id >= 27)
        return battle_mp_cost(advance_skills_.value().summon_costs.at(id - 27), stats.relic_effects[2]);
    if (skill_ == 1 && id >= 54)
        return battle_mp_cost(advance_skills_.value().spell_costs.at(id - 54), stats.relic_effects[2]);
    return menu_spell_cost(skills_, skill_ == 0 ? wrap8(54U + id) : id, stats,
                           values_.preferences.time);
}

void FieldMenu::prepare_skill_list() {
    skill_list_.clear();
    const auto& learned = values_.roster.abilities;
    if (skill_ == 0) {
        const auto append = [&](std::uint8_t id) {
            skill_list_.push_back(owns_esper(values_.roster, skill_progress(), id) ? id : 255);
        };
        for (auto id : skills_.esper_order)
            append(id);
        // US Advance 62CC40 retains the original order and appends the four
        // additions in identity order. The empty slot still removes equipment.
        if (advance_skills_)
            for (std::uint8_t id = 27; id < 31; ++id)
                append(id);
        skill_list_.push_back(255);
    } else if (skill_ == 1) {
        const auto fill = [&](auto& order) {
            skill_list_.assign(order.size() + order.size() % 2, 255);
            for (std::uint8_t i = 0; i < order.size(); ++i) {
                const auto progress =
                    menu_magic_progress(values_.roster, selected_character(), i, skill_progress());
                if (progress && (!magic_costs_ || progress == 255))
                    skill_list_[order[i]] = i;
            }
        };
        const auto& order = skills_.commands.magic_order.at(values_.preferences.magic_order);
        if (advance_skills_) {
            const auto extended = advance_magic_order(order, advance_skills_->categories);
            fill(extended);
        } else
            fill(order);
    } else {
        const unsigned count = skill_ == 5 ? 256 : skill_ == 4 ? 24 : 8;
        for (unsigned i = 0; i < count; ++i) {
            const bool known = skill_ == 2   ? (learned.bushido & (1U << i)) != 0
                               : skill_ == 3 ? (learned.blitz & (1U << i)) != 0
                               : skill_ == 4 ? (learned.lores[i / 8] & (1U << (i % 8))) != 0
                               : skill_ == 5 ? (learned.rages[i / 8] & (1U << (i % 8))) != 0
                                             : (learned.dances & (1U << i)) != 0;
            skill_list_.push_back(known ? static_cast<std::uint8_t>(i) : 255);
        }
    }
}
void FieldMenu::advance_skills(Buttons press, Buttons repeat, FieldMenuUpdate& out) {
    if (esper_error_ticks_) {
        --esper_error_ticks_;
        return;
    }
    if (page_ == FieldMenuPage::skills) {
        const auto before = cursor_;
        if (held(repeat, Button::up))
            cursor_ = (cursor_ + 6) % 7;
        else if (held(repeat, Button::down))
            cursor_ = (cursor_ + 1) % 7;
        if (before != cursor_)
            out.sounds.push_back(FF6_ROM_VALUE_CONFIG_MOVE_PUBLICATION_CUE_0);
        values_.preferences.cursors.skills[character_slot_].y = static_cast<std::uint8_t>(cursor_);
        if (held(press, Button::b)) {
            out.sounds.push_back(FF6_ROM_VALUE_CONFIG_MOVE_PUBLICATION_CUE_0);
            transition(FieldMenuPage::main);
        } else if (held(press, Button::a)) {
            if (!available_menu_skills(party_,
                                       values_.roster.characters[selected_character()])[cursor_])
                reject(out);
            else {
                out.sounds.push_back(FF6_ROM_VALUE_CONFIG_SELECT_PUBLICATION_CUE_0);
                skill_ = cursor_;
                cursor_ = scroll_ = description_ticks_ = 0;
                magic_costs_ = false;
                prepare_skill_list();
                flash_start_ = ticks_;
                page_ = FieldMenuPage::skill_list;
                if (skill_ == 1 && values_.preferences.cursor_memory) {
                    const auto saved = values_.preferences.cursors.magic[character_slot_];
                    scroll_ = saved.scroll * FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0;
                    cursor_ = scroll_ + saved.position.y * FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0 + saved.position.x;
                    static_assert((FF6_ROM_VALUE_SKILLS_MAGIC_SCROLL_MAXIMUM_0 + FF6_ROM_VALUE_SKILLS_DENSE_ROWS_0) *
                                      FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0 == 54);
                    if (cursor_ >= skill_list_.size() ||
                        scroll_ + FF6_ROM_VALUE_SKILLS_DENSE_ROWS_0 * FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0 > skill_list_.size())
                        throw std::invalid_argument("Invalid saved magic cursor");
                }
            }
        } else
            change_character(press, out);
        return;
    }
    if (page_ == FieldMenuPage::esper_details) {
        const auto before = cursor_;
        if (held(repeat, Button::up))
            cursor_ = (cursor_ + 6) % 7;
        else if (held(repeat, Button::down))
            cursor_ = (cursor_ + 1) % 7;
        if (before != cursor_) {
            out.sounds.push_back(FF6_ROM_VALUE_CONFIG_MOVE_PUBLICATION_CUE_0);
            description_ticks_ = 0;
        }
        if (held(press, Button::b) || (held(press, Button::a) && cursor_ == 0)) {
            if (held(press, Button::a)) {
                esper_owner_ = esper_owner(static_cast<std::uint8_t>(selected_));
                if (esper_owner_) {
                    esper_error_ticks_ = FF6_ROM_VALUE_SKILLS_ESPER_ERROR_HOLD_0;
                    reject(out);
                    return;
                }
                if (!equip_menu_esper(values_.roster, selected_character(),
                                      static_cast<std::uint8_t>(selected_),
                                      values_.advance ? &*values_.advance : nullptr)) {
                    reject(out);
                    return;
                }
                out.sounds.push_back(FF6_ROM_VALUE_CONFIG_SELECT_PUBLICATION_CUE_0);
            } else
                out.sounds.push_back(FF6_ROM_VALUE_CONFIG_MOVE_PUBLICATION_CUE_0);
            page_ = FieldMenuPage::skill_list;
            cursor_ = saved_skill_cursor_;
            scroll_ = saved_skill_scroll_;
        }
        return;
    }
    if (page_ == FieldMenuPage::magic_target) {
        const auto party = current_menu_party(values_.roster);
        const auto caster = selected_character();
        if (held(press, Button::left) || held(press, Button::right) || held(press, Button::l) ||
            held(press, Button::r)) {
            out.sounds.push_back(FF6_ROM_VALUE_CONFIG_MOVE_PUBLICATION_CUE_0);
            if (skills_.spells[selected_].targeting & 32U) {
                multi_target_ = !multi_target_;
                flash_start_ = ticks_;
                return;
            }
        }
        if (held(press, Button::a)) {
            std::vector<std::uint8_t> targets;
            if (multi_target_) {
                for (auto id : party)
                    if (id)
                        targets.push_back(*id);
            } else
                targets.push_back(*party[target_slot_]);
            const auto result = use_menu_spell(skills_, values_.roster, caster, party_, equipment_,
                                               static_cast<std::uint8_t>(selected_), targets,
                                               multi_target_, values_.permissions);
            if (result == FieldItemResult::invalid)
                reject(out);
            else {
                out.game_sounds.push_back(FF6_ROM_VALUE_MENU_HEALING_SOUND_0);
                const auto stats =
                    calculate_equipment(values_.roster.characters[caster], party_, equipment_);
                if (!menu_spell_available(skills_, values_.roster, caster, stats,
                                          static_cast<std::uint8_t>(selected_),
                                          values_.permissions)) {
                    transition(FieldMenuPage::skill_list);
                }
            }
        } else if (held(press, Button::b)) {
            out.sounds.push_back(FF6_ROM_VALUE_CONFIG_MOVE_PUBLICATION_CUE_0);
            multi_target_ = false;
            transition(FieldMenuPage::skill_list);
        } else if (!multi_target_)
            move_character(repeat, out);
        return;
    }
    const auto columns = skill_ == 4 ? unsigned(FF6_ROM_VALUE_SKILLS_SINGLE_COLUMN_0) : unsigned(FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0);
    const auto rows = skill_ == 2 || skill_ == 3 || skill_ == 6 ? unsigned(FF6_ROM_VALUE_SKILLS_SPARSE_ROWS_0) : unsigned(FF6_ROM_VALUE_SKILLS_DENSE_ROWS_0);
    const auto size = static_cast<unsigned>(skill_list_.size());
    const bool fixed = skill_ == 2 || skill_ == 3 || skill_ == 6;
    if (fixed)
        move_grid(size, columns, repeat, out);
    const bool paged = !fixed && move_list(size, rows, repeat, out, columns);
    if (skill_ == 1)
        values_.preferences.cursors.magic[character_slot_] = {
            {static_cast<std::uint8_t>(cursor_ % FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0),
             static_cast<std::uint8_t>((cursor_ - scroll_) / FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0)},
            static_cast<std::uint16_t>(scroll_ / FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0)};
    if (paged)
        return;
    if (held(press, Button::b)) {
        out.sounds.push_back(menu_sound_effect(MenuSound::cancel));
        page_ = FieldMenuPage::skills;
        cursor_ = skill_;
        scroll_ = 0;
    } else if (skill_ == 1 && held(press, Button::y)) {
        magic_costs_ = !magic_costs_;
        prepare_skill_list();
        out.sounds.push_back(FF6_ROM_VALUE_CONFIG_SELECT_PUBLICATION_CUE_0);
    } else if (held(press, Button::a)) {
        const auto selected = skill_list_.at(cursor_);
        if (skill_ == 0) {
            out.sounds.push_back(FF6_ROM_VALUE_CONFIG_SELECT_PUBLICATION_CUE_0);
            if (selected == 255)
                equip_menu_esper(values_.roster, selected_character(), {},
                                  values_.advance ? &*values_.advance : nullptr);
            else {
                selected_ = selected;
                saved_skill_cursor_ = cursor_;
                saved_skill_scroll_ = scroll_;
                cursor_ = 0;
                page_ = FieldMenuPage::esper_details;
            }
        } else if (skill_ == 1) {
            const auto stats = calculate_equipment(values_.roster.characters[selected_character()],
                                                   party_, equipment_);
            if (!menu_spell_available(skills_, values_.roster, selected_character(), stats,
                                      selected, values_.permissions))
                reject(out);
            else {
                out.sounds.push_back(FF6_ROM_VALUE_CONFIG_SELECT_PUBLICATION_CUE_0);
                selected_ = selected;
                saved_skill_cursor_ = cursor_;
                saved_skill_scroll_ = scroll_;
                if (selected == 42) {
                    item_handoff_ = use_menu_spell(skills_, values_.roster, selected_character(),
                                                   party_, equipment_, selected, {}, false,
                                                   values_.permissions);
                    transition(FieldMenuPage::closed);
                } else {
                    transition(FieldMenuPage::magic_target);
                }
            }
        }
    }
}
RasterScene FieldMenu::skill_scene() {
    const MenuWindowAppearance appearance{values_.window_skin,
                                          values_.window_colors[values_.window_skin]};
    MenuCanvas canvas(assets_, appearance, values_.font_color, intensity_);
    if (page_ == FieldMenuPage::magic_target) {
        auto scene = make_menu_target_party_scene(assets_.shared, party_view());
        draw_party_status(canvas, 65536 - FF6_ROM_VALUE_MAIN_MENU_TARGET_SCROLL_0);
        // The Magic target caller uses a seven-tile name panel and retains
        // SkillsBG3VScrollHDMATbl's two-pixel text shift (_c35812/_c3584b).
        canvas.windows({"itemtargetcharwindow", "itemtargetqtywindow"});
        canvas.rectangle({0, FF6_ROM_VALUE_SKILLS_TARGET_WINDOW_COLUMN_0,
                          (FF6_ROM_VALUE_SKILLS_TARGET_WINDOW_ROW_WIDTH_0 & 255U), (FF6_ROM_VALUE_SKILLS_TARGET_WINDOW_ROW_WIDTH_0 >> 8U),
                          FF6_ROM_VALUE_SKILLS_TARGET_WINDOW_HEIGHT_0});
        canvas.text(assets_.attack_names[selected_], FF6_ROM_VALUE_SKILLS_TARGET_NAME_COLUMN_0 * 8,
                    FF6_ROM_VALUE_SKILLS_TARGET_NAME_ROW_0 * 8 - 3, FF6_ROM_VALUE_SKILLS_TARGET_DEFAULT_PALETTE_0);
        canvas.caption("skillsmpneededtext", FF6_ROM_VALUE_SKILLS_TARGET_DEFAULT_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_TEXT_VERTICAL_SCROLL_0);
        canvas.caption("skillsmpneededtext2", FF6_ROM_VALUE_SKILLS_TARGET_DEFAULT_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_TEXT_VERTICAL_SCROLL_0);
        const auto caster = selected_character();
        const auto stats =
            calculate_equipment(values_.roster.characters[caster], party_, equipment_);
        canvas.number(menu_spell_cost(skills_, static_cast<std::uint8_t>(selected_), stats,
                                      values_.preferences.time),
                      2, FF6_ROM_VALUE_SKILLS_TARGET_COST_COLUMN_0 * 8,
                      FF6_ROM_VALUE_SKILLS_TARGET_COST_ROW_0 * 8 - 3, FF6_ROM_VALUE_SKILLS_TARGET_DEFAULT_PALETTE_0);
        for (unsigned i = 0; i < 4; ++i)
            if (current_menu_party(values_.roster)[i] && (multi_target_ ? flashing_cursor() : i == target_slot_)) {
                const auto cursor = assets_.shared.character_cursor_positions[i];
                canvas.cursor(cursor[0] + 65536 - FF6_ROM_VALUE_MAIN_MENU_TARGET_SCROLL_0, cursor[1]);
            }
        auto overlay = canvas.finish();
        scene.layers.insert(scene.layers.end(), overlay.layers.begin(), overlay.layers.end());
        scene.objects = std::move(overlay.objects);
        return scene;
    }
    if (page_ == FieldMenuPage::skills)
        canvas.windows({"skillsmagicwindow1", "skillscharwindow1", "skillsdescwindow1",
                        "skillsoptionswindow2", "skillsoptionswindow1"});
    else
        canvas.windows(
            {"skillsmagicwindow2", "skillscharwindow2", "skillsdescwindow2", "skillsmpwindow"});
    const auto& c = values_.roster.characters[selected_character()];
    const auto stats = calculate_equipment(c, party_, equipment_);
    if (const auto portrait = menu_portrait(c); portrait && page_ != FieldMenuPage::skills)
        canvas.portrait(*portrait, values_.roster.membership[selected_character()].back_row ? FF6_ROM_VALUE_MAIN_MENU_PORTRAIT_X_0
                            : FF6_ROM_VALUE_MAIN_MENU_PORTRAIT_X_1, FF6_ROM_VALUE_STATUS_PORTRAIT_Y_0);
    if (const auto id = equipped_esper(values_.roster, skill_progress(), selected_character()))
        canvas.text(assets_.esper_names.at(*id), FF6_ROM_VALUE_SKILLS_EQUIPPED_ESPER_COLUMN_0 * 8,
                    FF6_ROM_VALUE_SKILLS_EQUIPPED_ESPER_ROW_0 * 8 - 1, FF6_ROM_VALUE_SKILLS_EQUIPPED_ESPER_PALETTE_0);
    canvas.status(c.status, c.persistent_effects, FF6_ROM_VALUE_SKILLS_STATUS_X_0,
                  FF6_ROM_VALUE_SKILLS_STATUS_Y_0);
    canvas.caption("skillscharleveltext", FF6_ROM_VALUE_SKILLS_CHARACTER_LABEL_PALETTE_0);
    canvas.caption("skillscharhptext", FF6_ROM_VALUE_SKILLS_CHARACTER_LABEL_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_CHARACTER_HP_CAPTION_SCROLL_0);
    canvas.number(c.level % 100U, 2, FF6_ROM_VALUE_SKILLS_VITAL_COLUMNS_0 * 8,
                  FF6_ROM_VALUE_SKILLS_VITAL_ROWS_0 * 6 + 13, FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0);
    canvas.number(c.hp.current, 4, FF6_ROM_VALUE_SKILLS_VITAL_COLUMNS_1 * 8,
                  FF6_ROM_VALUE_SKILLS_VITAL_ROWS_1 * 6 + 13, FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0);
    canvas.number(maximum_vital(c.hp, 9999), 4, FF6_ROM_VALUE_SKILLS_VITAL_COLUMNS_2 * 8,
                  FF6_ROM_VALUE_SKILLS_VITAL_ROWS_2 * 6 + 13, FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0);
    if (menu_mp_visible(values_.roster, c)) {
        canvas.caption("skillscharmptext", FF6_ROM_VALUE_SKILLS_CHARACTER_LABEL_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_CHARACTER_MP_CAPTION_SCROLL_0);
        canvas.caption("skillscharmpslashtext", FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_CHARACTER_MP_CAPTION_SCROLL_0);
        canvas.number(c.mp.current, 3, FF6_ROM_VALUE_SKILLS_VITAL_COLUMNS_3 * 8 + 8,
                      FF6_ROM_VALUE_SKILLS_VITAL_ROWS_3 * 6 + 13, FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0);
        canvas.number(maximum_vital(c.mp, 999), 3, FF6_ROM_VALUE_SKILLS_VITAL_COLUMNS_4 * 8 + 8,
                      FF6_ROM_VALUE_SKILLS_VITAL_ROWS_4 * 6 + 13, FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0);
    }
    canvas.caption("skillscharhpslashtext", FF6_ROM_VALUE_SKILLS_CHARACTER_DEFAULT_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_CHARACTER_HP_CAPTION_SCROLL_0);
    constexpr std::array option_labels{"skillsgenjutext", "skillsmagictext", "skillsbushidotext",
                                       "skillsblitztext", "skillsloretext",  "skillsragetext",
                                       "skillsdancetext"};
    if (page_ == FieldMenuPage::skills) {
        const auto enabled = available_menu_skills(party_, c);
        for (unsigned i = 0; i < 7; ++i)
            canvas.caption(option_labels[i], enabled[i] ? FF6_ROM_VALUE_SKILLS_OPTION_ENABLED_PALETTE_0 : FF6_ROM_VALUE_SKILLS_OPTION_DISABLED_PALETTE_0, 0, -FF6_ROM_VALUE_SKILLS_TEXT_VERTICAL_SCROLL_0);
        canvas.cursor(0, int(assets_.captions.at(option_labels[cursor_]).row) * 8 - 4);
        return canvas.finish();
    }
    constexpr std::array titles{"skillsgenjutitletext",   "skillsmpcosttext",
                                "skillsbushidotitletext", "skillsblitztitletext",
                                "skillsloretitletext",    "skillsragetitletext",
                                "skillsdancetitletext"};
    canvas.caption(titles[skill_], FF6_ROM_VALUE_ITEM_DETAIL_LABEL_PALETTE_0);
    // C3/2EEB retains the flashing hand beside the equipped Esper.
    if (skill_ == 0 && flashing_cursor())
        canvas.cursor(FF6_ROM_VALUE_SKILLS_EQUIPPED_ESPER_COLUMN_0 * 8 - 24, 54);
    if (page_ == FieldMenuPage::esper_details) {
        const auto& esper = selected_ < 27 ? skills_.espers[selected_]
                                            : advance_skills_.value().espers.at(selected_ - 27);
        canvas.esper_title(assets_.esper_names.at(selected_), FF6_ROM_VALUE_SKILLS_ESPER_NAME_COLUMN_0 * 8,
                    FF6_ROM_VALUE_SKILLS_ESPER_NAME_ROW_0 * 8 - 5, FF6_ROM_VALUE_SKILLS_ESPER_NAME_DEFAULT_PALETTE_0);
        canvas.caption("genjulearnratetext", FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0, 0, -4);
        canvas.caption("genjulearnpcttext", FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0, 0, -4);
        for (unsigned i = 0; i < 5; ++i)
            if (esper.spells[i] < (advance_skills_ ? 57 : 54)) {
                const auto spell = esper.spells[i];
                const auto& name = magic_name(spell);
                canvas.text(name.glyphs, FF6_ROM_VALUE_SKILLS_ESPER_SPELL_COLUMN_0 * 8,
                            FF6_ROM_VALUE_SKILLS_ESPER_SPELL_FIRST_ROW_0 * 6 + 25 + int(i) * 12, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0, name.cells ? 8 : 0);
                canvas.glyph(0xd3, FF6_ROM_VALUE_SKILLS_ESPER_SPELL_COLUMN_0 * 8 + (name.cells ? 8 : 7) * 8 +
                                 (assets_.translated ? 4 : 0),
                             FF6_ROM_VALUE_SKILLS_ESPER_SPELL_FIRST_ROW_0 * 6 + 25 + int(i) * 12, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0);
                canvas.glyph(FF6_ROM_VALUE_ITEM_DETAIL_LEARN_MULTIPLIER_GLYPH_0,
                             FF6_ROM_VALUE_SKILLS_ESPER_SPELL_COLUMN_0 * 8 + 10 * 8,
                             FF6_ROM_VALUE_SKILLS_ESPER_SPELL_FIRST_ROW_0 * 6 + 25 + int(i) * 12, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0);
                canvas.number(esper.rates[i], 2, FF6_ROM_VALUE_SKILLS_ESPER_SPELL_COLUMN_0 * 8 + 11 * 8,
                              FF6_ROM_VALUE_SKILLS_ESPER_SPELL_FIRST_ROW_0 * 6 + 25 + int(i) * 12, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0);
                const auto progress =
                    menu_magic_progress(values_.roster, selected_character(), spell, skill_progress());
                canvas.number(progress == 255 ? 100 : progress % 100U, 3,
                              FF6_ROM_VALUE_SKILLS_ESPER_PROGRESS_COLUMN_0 * 8,
                              FF6_ROM_VALUE_SKILLS_ESPER_SPELL_FIRST_ROW_0 * 6 + 25 + int(i) * 12, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0);
                canvas.glyph(0xcd, FF6_ROM_VALUE_SKILLS_ESPER_PROGRESS_COLUMN_0 * 8 + 3 * 8,
                             FF6_ROM_VALUE_SKILLS_ESPER_SPELL_FIRST_ROW_0 * 6 + 25 + int(i) * 12, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0);
            }
        if (esper.bonus < 17) {
            auto text = assets_.data.at("genjuatleveluptext");
            const auto& bonus = assets_.esper_bonus_names[esper.bonus].glyphs;
            text.insert(text.end(), bonus.begin(), bonus.end());
            canvas.text(text, FF6_ROM_VALUE_SKILLS_ESPER_BONUS_COLUMN_0 * 8,
                        FF6_ROM_VALUE_SKILLS_ESPER_BONUS_ROW_0 * 6 + 25, FF6_ROM_VALUE_SKILLS_ESPER_DETAIL_PALETTE_0, 25);
        }
        canvas.cursor(cursor_ ? FF6_ROM_VALUE_SKILLS_ESPER_CURSOR_DETAIL_X_0 : FF6_ROM_VALUE_SKILLS_ESPER_CURSOR_NAME_X_0,
                      cursor_ ? FF6_ROM_VALUE_SKILLS_ESPER_CURSOR_Y_0 + int(cursor_) * FF6_ROM_VALUE_SKILLS_ESPER_CURSOR_PITCH_0
                              : FF6_ROM_VALUE_SKILLS_ESPER_CURSOR_Y_0);
        if (esper_error_ticks_ && esper_owner_) {
            Bytes message;
            const auto& wording = assets_.data.at("genjuequiperrormsgtext");
            if (assets_.translated) {
                message = assets_.esper_names.at(selected_).glyphs;
                message.insert(message.end(), wording.begin(), wording.end());
            }
            for (auto glyph : assets_.shared.actor_names(values_.roster.characters[*esper_owner_])) {
                if (glyph == 255)
                    break;
                message.push_back(glyph);
            }
            if (assets_.translated)
                message.push_back(0xc5);
            else
                message.insert(message.end(), wording.begin(), wording.end());
            canvas.text(message, FF6_ROM_VALUE_SKILLS_ESPER_ERROR_COLUMN_0 * 8,
                        FF6_ROM_VALUE_SKILLS_ESPER_ERROR_ROW_0 * 8 - 1, FF6_ROM_VALUE_SKILLS_ESPER_ERROR_PALETTE_0,
                        assets_.translated ? 28 : 0);
        } else if (cursor_ == 0)
            skill_description(canvas, selected_, true);
        else if (cursor_ == 6 && esper.bonus < 17)
            canvas.description(assets_.esper_bonus_descriptions[esper.bonus], FF6_ROM_VALUE_SKILLS_DESCRIPTION_COLUMN_0 * 8,
                               FF6_ROM_VALUE_SKILLS_DESCRIPTION_SCROLLED_Y_0 + 3,
                               description_ticks_);
        else if (cursor_ < 6 && esper.spells[cursor_ - 1] < (advance_skills_ ? 57 : 54))
            skill_description(canvas, esper.spells[cursor_ - 1], false);
        return canvas.finish();
    }
    const unsigned columns = skill_ == 4 ? FF6_ROM_VALUE_SKILLS_SINGLE_COLUMN_0 : FF6_ROM_VALUE_SKILLS_DOUBLE_COLUMNS_0,
                   rows = (skill_ == 2 || skill_ == 3 || skill_ == 6) ? FF6_ROM_VALUE_SKILLS_SPARSE_ROWS_0 : FF6_ROM_VALUE_SKILLS_DENSE_ROWS_0;
    const unsigned pitch = rows == FF6_ROM_VALUE_SKILLS_SPARSE_ROWS_0 ? FF6_ROM_VALUE_SKILLS_LIST_ROW_STEPS_0 : FF6_ROM_VALUE_SKILLS_LIST_ROW_STEPS_2;
    if (skill_ == 0 || skill_ == 1 || skill_ == 4 || skill_ == 5) {
        const auto maximum = static_cast<unsigned>(skill_list_.size()) / columns - rows;
        const unsigned rate = (skill_ == 0 || skill_ == 1) && advance_skills_
                            ? 96U * 256 / maximum
                            : skill_ == 0 ? FF6_ROM_VALUE_SKILLS_SCROLL_RATES_0
                            : skill_ == 1 ? FF6_ROM_VALUE_SKILLS_SCROLL_RATES_1
                            : skill_ == 4 ? FF6_ROM_VALUE_SKILLS_SCROLL_RATES_2
                                          : FF6_ROM_VALUE_SKILLS_SCROLL_RATES_3;
        canvas.scroll_indicator(scroll_ / columns, maximum, rate, FF6_ROM_VALUE_SHOP_SELL_SCROLL_X_0,
                                FF6_ROM_VALUE_SKILLS_SCROLL_Y_0, ticks_);
    }
    // The original Rage grid has an extra two cells of indentation.
    // Keep the second column anchored. Give the first column the same
    // clearance for names, values and the neighbouring hand as the second.
    const bool translated = assets_.translated;
    int inset = skill_ == 5 ? 16 : 0;
    int stride = skill_ == 1 ? FF6_ROM_VALUE_SKILLS_LIST_MAGIC_COLUMN_STEP_0 : FF6_ROM_VALUE_SKILLS_LIST_OTHER_COLUMN_STEP_0;
    if (translated) {
        inset = 0;
        if (skill_ <= 1 || skill_ == 5) // Espers, Magic and Rage
            inset = -4;
        if (skill_ == 6) // Dance has no scroll indicator.
            inset = -8;
        stride = FF6_ROM_VALUE_SKILLS_LIST_OTHER_COLUMN_STEP_0 - inset;
    }
    for (unsigned i = 0; i < rows * columns && scroll_ + i < skill_list_.size(); ++i) {
        const auto id = skill_list_[scroll_ + i];
        if (id == 255)
            continue;
        const int x = inset + FF6_ROM_VALUE_SKILLS_LIST_NAME_COLUMN_0 * 8 + int(i % columns) * stride,
                  y = 65535 - FF6_ROM_VALUE_SKILLS_LIST_TEXT_SCROLL_0 + 8 + int(i / columns) * int(pitch);
        unsigned color = FF6_ROM_VALUE_SKILLS_LIST_ENABLED_PALETTE_0;
        if (skill_ == 0 && esper_owner(id))
            color = FF6_ROM_VALUE_SKILLS_LIST_DISABLED_PALETTE_0;
        if (skill_ == 1 && !menu_spell_available(skills_, values_.roster, selected_character(),
                                                 stats, id, values_.permissions))
            color = FF6_ROM_VALUE_SKILLS_LIST_DISABLED_PALETTE_0;
        const auto& name = skill_ == 0   ? assets_.esper_names.at(id)
                           : skill_ == 1 ? magic_name(id)
                           : skill_ == 2 ? assets_.bushido_names[id]
                           : skill_ == 3 ? assets_.attack_names[93 + id]
                           : skill_ == 4 ? assets_.attack_names[139 + id]
                           : skill_ == 5 ? assets_.monster_names[id]
                                         : assets_.dance_names[id];
        // C3/55D4–56DE draws only learned input sequences in the Blitz list.
        // The supported USA Rev 1 submenu intentionally has no attack-name labels.
        if (skill_ == 3 && name.cells)
            canvas.text(name.glyphs, x + 8, y, 3, 12);
        else if (skill_ == 1 && name.cells)
            canvas.text(name.glyphs, x, y, color, 8);
        else if (translated && (skill_ == 4 || skill_ == 5 || skill_ == 6))
            canvas.text(name.glyphs, x, y, color, skill_ == 6 ? 13 : 12);
        else if (skill_ == 5 && name.cells)
            canvas.text(name.glyphs, x, y, color, 11);
        else if (skill_ != 3)
            canvas.text(name, x, y, color);
        if (skill_ == 0) {
            const int separator = x + (translated ? 68 : 64);
            canvas.glyph(0xc7, separator, y, color);
            canvas.number(skill_cost(id, stats), 3, separator + 8, y, color);
        }
        if (skill_ == 3) {
            const auto& table = assets_.data.at("blitzinputtiletbl");
            for (unsigned input = 0; input < 10; ++input) {
                const auto command = assets_.blitz_inputs[id][input];
                if (command >= 15)
                    throw std::invalid_argument("Invalid Blitz button");
                const auto glyph = read16(table, command * 2);
                if (!glyph)
                    break;
                canvas.glyph(static_cast<std::uint8_t>(glyph), x + 8 + int(input) * 8,
                             y + (name.cells ? 10 : 0), FF6_ROM_VALUE_SKILLS_BLITZ_INPUT_PALETTE_0,
                             (glyph & 0x4000U) != 0, (glyph & 0x8000U) != 0);
            }
        }
        if (skill_ == 1) {
            const auto progress =
                menu_magic_progress(values_.roster, selected_character(), id, skill_progress());
            const int value = x + (translated ? 72 : 64);
            if (magic_costs_)
                canvas.number(skill_cost(id, stats) % 100U, 2, value, y, color);
            else if (progress != 255) {
                canvas.number(progress % 100U, 2, value, y, FF6_ROM_VALUE_ITEM_DETAIL_LABEL_PALETTE_0);
                const std::array<std::uint8_t, 1> percent{0xcd};
                canvas.text(percent, value + 16, y, FF6_ROM_VALUE_ITEM_DETAIL_LABEL_PALETTE_0);
            }
        }
        if (skill_ == 4) {
            const int separator = x + (translated ? 100 : 80);
            canvas.glyph(0xc7, separator, y, color);
            canvas.number(menu_spell_cost(skills_, static_cast<std::uint8_t>(139 + id), stats,
                                          values_.preferences.time),
                          3, separator + 8, y, FF6_ROM_VALUE_SKILLS_LORE_COST_PALETTE_0);
        }
    }
    canvas.cursor(inset + FF6_ROM_VALUE_SKILLS_LIST_CURSOR_X_0 + int(cursor_ % columns) * stride,
                  FF6_ROM_VALUE_SKILLS_LIST_CURSOR_Y_0 + int((cursor_ - scroll_) / columns) * int(pitch));
    const auto id = skill_list_.at(cursor_);
    if (id != 255) {
        const Bytes* description = skill_ == 2   ? &assets_.bushido_descriptions[id]
                                   : skill_ == 3 ? &assets_.blitz_descriptions[id]
                                   : skill_ == 4 ? &assets_.lore_descriptions[id]
                                   : skill_ == 6 && !assets_.dance_descriptions[id].empty()
                                       ? &assets_.dance_descriptions[id]
                                                 : nullptr;
        if (skill_ == 0 || skill_ == 1)
            skill_description(canvas, id, skill_ == 0);
        else if (description)
            canvas.description(*description, FF6_ROM_VALUE_SKILLS_DESCRIPTION_COLUMN_0 * 8,
                               FF6_ROM_VALUE_SKILLS_DESCRIPTION_SCROLLED_Y_0 + 3, description_ticks_);
        if (skill_ == 1)
            canvas.number(skill_cost(id, stats), 3, (FF6_ROM_VALUE_SKILLS_LIST_COST_COLUMN_0 - 1) * 8,
                          FF6_ROM_VALUE_SKILLS_LIST_COST_ROW_0 * 8 - 1, FF6_ROM_VALUE_SKILLS_TARGET_DEFAULT_PALETTE_0);
    }
    return canvas.finish();
}
} // namespace ff6
