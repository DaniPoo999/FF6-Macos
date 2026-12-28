#include "ff6/battle_flashback.hpp"
#include "ff6/advance_items.hpp"
#include "ff6/battle_readout.hpp"
#include "rom-materials/battle_window_color_arithmetic.macros.inc"
#include "rom-materials/battle_window_gradient_geometry.macros.inc"
#include "rom-materials/battle_window_priority.macros.inc"
#include "rom-materials/battle_window_palette_lift.macros.inc"
#include "rom-materials/battle_window_gradient_period.macros.inc"
#include "rom-materials/battle_atb_palette_flags.macros.inc"
#include "rom-materials/battle_text_initial_flags.macros.inc"
#include "rom-materials/battle_text_layout.macros.inc"
#include "rom-materials/battle_readout_window_rows.macros.inc"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_magic.hpp"
#include "ff6/advance_monsters.hpp"
#include "ff6/event_timer.hpp"
#include "rom-materials/battle_timer_priority.macros.inc"
#include "battle_translation.hpp"
#include <algorithm>
#include <map>
#include "rom-materials/battle_stance_clear_region.macros.inc"
#include <stdexcept>

namespace ff6 {
// The display transfers cells separately from their tile sheet. Build one
// immutable atlas per font so partial row transfers, overlays and retained
// text all agree on the tile IDs. The first 256 slots remain ROM glyphs.
struct BattleLabelTiles {
    using Run = std::vector<std::uint32_t>;
    std::vector<Tile> extra;
    std::array<Run, 384> monsters;
    std::array<Run, 256> attacks;
    // A single identity can be drawn in different-sized fields. Cache each
    // presentation, keeping the narrow one for the original panels.
    std::array<Run, item_count> items, inventory, held;
    std::array<Run, 174> control_attacks;
    std::array<Run, 256> rages;
    std::array<Run, 8> magitek;
    std::array<Run, 24> lores;
    std::array<Run, 27> summons;
    std::array<Run, 32> commands;
    std::array<Run, 8> dances;
    std::array<Run, 2> stance;
    std::array<Run, 3> advance_magic;
    std::array<Run, 4> advance_espers;
    std::array<Run, 39> advance_monsters;
    bool pixel_text = false;
};
bool BattleReadoutAssets::pixel_text_enabled() const {
    return labels && labels->pixel_text;
}
namespace {
std::shared_ptr<const BattleLabelTiles> make_labels(const ContentPack& pack, const BattleReadoutAssets& a) {
    const bool pixel = has_pixel_text(pack);
    const bool adventures = has_advance_feature(pack, AdvanceFeature::adventures);
    if (!pixel && !adventures) return {};
    auto out = std::make_shared<BattleLabelTiles>();
    out->pixel_text = pixel;
    std::map<Tile, std::uint32_t> atlas;
    for (unsigned i = 0; i < a.font.size(); ++i)
        atlas.emplace(a.font[i], i);
    const auto fit = [&](BattleLabelTiles::Run& dest, std::string_view text, unsigned width,
                         std::uint8_t icon = 255, MenuTextInsets inset = {}, ByteView fallback = {}) {
        // Where the translation has no entry, keep the extracted label in
        // the same layout. Some ROM slots intentionally contain only blanks.
        const auto translated = small_menu_text(battle_ascii(text));
        const ByteView glyphs = translated.empty() ? fallback : ByteView{translated};
        if (glyphs.empty() || std::ranges::all_of(glyphs, [](auto c) { return c == 255; })) return;
        if (icon != 255) {
            dest.push_back(icon);
            --width;
        }
        for (const auto& tile : layout_menu_text(a.font, glyphs, width, false, inset).tiles) {
            const auto [it, inserted] = atlas.emplace(tile,
                static_cast<std::uint32_t>(a.font.size() + out->extra.size()));
            if (inserted) out->extra.push_back(tile);
            dest.push_back(it->second);
        }
    };
    const auto item_label = [&](std::size_t id, std::string_view text, std::uint8_t icon) {
        fit(out->items.at(id), text, 13, icon);
        if (!pixel) return;
        fit(out->inventory[id], text, translated_item_width, icon);
        // Keep the icon in the header and give the item the whole lower row.
        auto& held = out->held[id];
        if (!text.empty()) held.push_back(icon);
        fit(held, text, translated_skills.width);
    };
    const auto enemy_label = [&](BattleLabelTiles::Run& dest, std::string_view text,
                                 ByteView fallback = {}) {
        if (pixel)
            fit(dest, text, translated_enemy_width, 255, enemy_insets, fallback);
        else
            fit(dest, text, 10);
    };
    const auto items = pack.get("text_item_name_bin"), magic = pack.get("text_magic_name_bin");
    if (adventures) {
        const auto rows = decode_advance_items(pack.get(advance_items_resource));
        for (std::size_t n = 0; n < rows.size(); ++n) {
            const auto& row = rows[n];
            const auto icon = slice(items, row.icon_item * 13, 1)[0];
            item_label(native_item_count + n, row.name, icon);
        }
        const auto catalog = decode_advance_catalog(pack.get(advance_labels_resource),
                                                    AdvanceFeature::adventures, true);
        constexpr std::array<unsigned, 3> starts{0, 24, 45};
        for (std::size_t i = 0; i < out->advance_magic.size(); ++i) {
            const auto group = catalog.at(i).category.value();
            fit(out->advance_magic[i], catalog[i].text, pixel ? translated_spells.width : 7,
                slice(magic, starts.at(group) * 7, 1)[0]);
        }
        for (std::size_t i = 0; i < out->advance_espers.size(); ++i)
            fit(out->advance_espers[i], catalog.at(3 + i).text,
                pixel ? translated_summon.width : 8);
        const auto monsters = decode_advance_monsters(pack.get(advance_monsters_resource));
        for (std::size_t i = 0; i < out->advance_monsters.size(); ++i)
            enemy_label(out->advance_monsters[i], monsters.names.at(i));
    }
    if (!pixel) return out;
    for (unsigned i = 0; i < out->monsters.size(); ++i) {
        const auto text = battle_ascii(pixel_text(pack, "monster", i));
        enemy_label(out->monsters[i], target_list_name(a.font, text, 10), a.monster_names[i]);
        if (i < out->rages.size())
            fit(out->rages[i], target_list_name(a.font, text, translated_skills.width),
                translated_skills.width);
    }
    for (unsigned i = 0; i < out->commands.size(); ++i)
        fit(out->commands[i], pixel_text(pack, "command", i), 7);
    for (unsigned i = 0; i < out->stance.size(); ++i)
        fit(out->stance[i], pixel_text(pack, "command", 20 + i), 5);
    for (unsigned i = 0; i < out->dances.size(); ++i)
        fit(out->dances[i], pixel_text(pack, "dance", i), translated_skills.width);
    const auto attacks = pack.get("text_attack_name_bin");
    for (unsigned i = 0; i < native_item_count; ++i) {
        const auto icon = slice(items, i * 13, 1)[0];
        const auto item = pixel_text(pack, "item", i);
        item_label(i, item, icon);
        if (i < 54) {
            fit(out->attacks[i], pixel_text(pack, "attack", i), translated_spells.width,
                slice(magic, i * 7, 1)[0]);
        } else if (i < 81) {
            const auto name = pixel_text(pack, "esper", i - 54);
            fit(out->attacks[i], name, 8);
            fit(out->summons[i - 54], name, translated_summon.width);
        } else {
            const auto name = pixel_text(pack, "attack", i);
            fit(out->attacks[i], name, 10);
            if (i < 255)
                fit(out->control_attacks[i - 81], name, translated_control.width, 255, control_insets,
                    slice(attacks, (i - 81) * 10, 10));
            if (i >= 131 && i < 139) fit(out->magitek[i - 131], name, translated_skills.width);
            if (i >= 139 && i < 163) fit(out->lores[i - 139], name, translated_lore_width);
        }
    }
    return out;
}
void require(bool condition, const char* reason) {
    if (!condition)
        throw std::invalid_argument(reason);
}
void validate(BattleReadoutRectangle r) {
    require(r.width > 0 && r.height > 0 && unsigned{r.x} + r.width <= 32 &&
                unsigned{r.y} + r.height <= 8,
            "Battle readout rectangle exceeds canvas");
}
// Scoped battle text languages. Unsupported commands never disappear silently.
class ReadoutText {
  public:
    ReadoutText(const BattleReadoutAssets& assets, const BattleReadoutView& view,
                BattleReadoutRectangle region, TileLayer& output, const BattleTextNames* names,
                BattleTextLanguage language)
        : assets_(assets), view_(view), region_(region), output_(output), names_(names),
          language_(language) {}
    void run(ByteView script, std::span<const BattleAttackBank> banks) {
        std::size_t position = 0, label = 0;
        // The text program carries one byte per identity. Keep its original
        // bytes and pass the bank for each field separately, including holes.
        const auto next_bank = [&] {
            if (banks.empty()) return BattleAttackBank::native;
            require(label < banks.size(), "Missing battle label bank");
            return banks[label++];
        };
        const auto next = [&]() {
            require(position < script.size(), "Truncated battle readout command");
            return script[position++];
        };
        while (position < script.size()) {
            const auto command = next();
            if (command == 0) {
                require(position == script.size() && label == banks.size(),
                        "Trailing battle readout program data");
                return;
            }
            if (command >= 32) {
                glyph(command);
            } else if (language_ == BattleTextLanguage::menu && command == 1) {
                row_ += 2;
                column_ = 0;
            } else if (command == 3) {
                glyph(next());
            } else if (command == 4) {
                flags_ = next();
            } else if (command == 5) {
                const auto count = next();
                spaces(count == 0 ? 256 : count);
            } else if (language_ == BattleTextLanguage::list && command == 2) {
                const auto quantity = next();
                require(quantity <= 99, "Invalid displayed item quantity");
                glyph(quantity >= 10 ? static_cast<std::uint8_t>(180 + quantity / 10) : 255);
                glyph(quantity ? static_cast<std::uint8_t>(180 + quantity % 10) : 255);
            } else if (language_ == BattleTextLanguage::list && (command == 14 || command == 18)) {
                const auto operand = next();
                const auto identity = view_.list_item.value_or(operand);
                require(names_ != nullptr && identity < item_count, "Missing item names");
                // Item and Throw use full rows. Tools and hand equipment
                // address a single narrow column of the same canvas.
                const bool inventory = wide_list() && region_.width == 32;
                const auto field = inventory ? &BattleLabelTiles::inventory : &BattleLabelTiles::items;
                if (identity >= native_item_count) {
                    require(assets_.labels && !assets_.labels->items[identity].empty(),
                            "Missing Advance item name");
                    if (command == 14) {
                        require(translated(field, identity), "Missing Advance item field");
                    } else {
                        const auto symbol = assets_.labels->items[identity].front();
                        name(names_->item_symbols.at(symbol - 216U));
                    }
                    continue;
                }
                if (command == 14) {
                    if (identity == 255)
                        spaces(inventory ? translated_item_width : 13);
                    else
                        name(names_->items[identity], field, identity, inventory ? translated_item_width : 13);
                } else if (identity == 255 || names_->items[identity][0] == 255) {
                    spaces(7); // The English ListTextCmd_12 blank-width quirk.
                } else {
                    const unsigned symbol = names_->items[identity][0];
                    require(symbol >= 216 && symbol < 216 + names_->item_symbols.size(),
                            "Invalid item symbol");
                    name(names_->item_symbols[symbol - 216]);
                }
            } else if (language_ == BattleTextLanguage::list && command == 6) {
                const auto identity = next();
                if (identity == 255)
                    spaces(wide_list() ? translated_skills.width : 10);
                else {
                    require(names_ && identity < 8, "Invalid Magitek name identity");
                    name(names_->attacks[50U + identity], &BattleLabelTiles::magitek, identity,
                         wide_list() ? translated_skills.width : 10);
                }
            } else if (language_ == BattleTextLanguage::menu && command == 22) {
                // English command layouts use the original unused-command
                // handler as explicit padding. It consumes no operand.
            } else if (language_ == BattleTextLanguage::menu && command == 13) {
                const auto identity = next();
                if (identity == 255)
                    spaces(7);
                else {
                    require(names_ && identity < names_->commands.size(),
                            "Invalid battle command name");
                    if (region_.width == FF6_ROM_VALUE_BATTLE_STANCE_CLEAR_REGION_0 && column_ == 2 && (identity == 20 || identity == 21)) {
                        const auto& original = names_->commands[identity];
                        if (!translated(&BattleLabelTiles::stance, identity - 20U))
                            for (unsigned i = 0; i < 5; ++i) glyph(original[i]);
                    } else
                        name(names_->commands[identity], &BattleLabelTiles::commands, identity);
                }
            } else if ((command == 15 ||
                        (language_ == BattleTextLanguage::menu && command == 17))) {
                const auto identity = next();
                const auto bank = next_bank();
                const unsigned spell_width = assets_.pixel_text_enabled() ? translated_spells.width : 7;
                if (bank == BattleAttackBank::advance_magic) {
                    require(language_ == BattleTextLanguage::list &&
                                identity >= AdvanceMagic::first_spell && identity < 57 &&
                                translated(&BattleLabelTiles::advance_magic, identity - 54U),
                            "Invalid Advance magic label");
                } else if (bank != BattleAttackBank::native)
                    throw std::invalid_argument("Invalid battle attack label bank");
                else if (identity == 255)
                    spaces(spell_width);
                else {
                    require(names_ != nullptr, "Missing battle attack names");
                    if (identity < 54)
                        name(names_->magic[identity], &BattleLabelTiles::attacks, identity, spell_width);
                    else if (identity < 81)
                        name(names_->esper[identity - 54U], &BattleLabelTiles::attacks, identity);
                    else if (command == 17 && assets_.pixel_text_enabled())
                        name(names_->attacks[identity - 81U], &BattleLabelTiles::control_attacks,
                             identity - 81U, translated_control.width);
                    else if (wide_list() && identity >= 139 && identity < 163)
                        name(names_->attacks[identity - 81U], &BattleLabelTiles::lores,
                             identity - 139U, translated_lore_width);
                    else
                        name(names_->attacks[identity - 81U], &BattleLabelTiles::attacks, identity);
                }
                if (command == 17) {
                    if (assets_.pixel_text_enabled()) {
                        require(column_ <= translated_control.width, "Control label exceeds its row");
                        spaces(translated_control.width - column_);
                    } else if (identity == 255 || identity < 54)
                        spaces(10 - spell_width);
                }
            } else if (language_ == BattleTextLanguage::list && command == 26) {
                const auto identity = next();
                const auto bank = next_bank();
                if (bank == BattleAttackBank::advance_summon) {
                    require(identity >= AdvanceMagic::first_esper && identity < 31 &&
                                translated(&BattleLabelTiles::advance_espers, identity - 27U),
                            "Invalid Advance summon label");
                } else if (bank != BattleAttackBank::native)
                    throw std::invalid_argument("Invalid battle summon label bank");
                else if (identity == 255) spaces(wide_list() ? translated_summon.width : 8);
                else {
                    require(names_ && identity < 27, "Invalid summon menu identity");
                    name(names_->summon_names[identity], &BattleLabelTiles::summons, identity,
                         wide_list() ? translated_summon.width : 8);
                }
            } else if (language_ == BattleTextLanguage::list && command == 22) {
                const auto value = next();
                glyph(value >= 100 ? static_cast<std::uint8_t>(180 + value / 100) : 255);
                glyph(value >= 10 ? static_cast<std::uint8_t>(180 + value / 10 % 10) : 255);
                glyph(static_cast<std::uint8_t>(180 + value % 10));
            } else if (language_ == BattleTextLanguage::list && command == 23) {
                const auto identity = next();
                const unsigned width = wide_list() ? translated_skills.width : 12;
                if (identity == 255) spaces(width);
                else {
                    require(names_ && identity < 8, "Invalid Dance menu identity");
                    name(names_->dances[identity], &BattleLabelTiles::dances, identity, width);
                }
            } else if (language_ == BattleTextLanguage::list && command == 24) {
                const auto identity = next();
                const unsigned width = wide_list() ? translated_skills.width : 10;
                if (identity == 255) spaces(width);
                else name(assets_.monster_names[identity], &BattleLabelTiles::rages, identity, width);
                if (!wide_list()) glyph(255); // English ListTextCmd_18 adds a blank.
            } else if (language_ == BattleTextLanguage::menu && command >= 7 && command <= 10) {
                character(command - 7U, next());
            } else if (language_ == BattleTextLanguage::menu && command == 11) {
                const auto slot = next();
                const auto width = assets_.pixel_text_enabled() ? translated_enemy_width : 10U;
                require(slot < 4, "Invalid battle monster name row");
                if (const auto identity = view_.monsters[slot]) {
                    if (*identity < assets_.monster_names.size())
                        name(assets_.monster_names[*identity], &BattleLabelTiles::monsters, *identity, width);
                    else
                        require(*identity < 423 &&
                                    translated(&BattleLabelTiles::advance_monsters, *identity - 384U),
                                "Invalid monster name identity");
                } else
                    spaces(width);
                if (!assets_.pixel_text_enabled()) glyph(255);
            } else
                throw std::invalid_argument("Unsupported battle readout command");
        }
        throw std::invalid_argument("Unterminated battle readout program");
    }

  private:
    template <std::size_t N> void name(const std::array<std::uint8_t, N>& text) {
        for (const auto value : text)
            glyph(value);
    }
    bool translated(auto member, unsigned identity) {
        if (!assets_.labels) return false;
        const auto& run = ((*assets_.labels).*member).at(identity);
        for (auto tile : run) glyph(tile);
        return !run.empty();
    }
    bool wide_list() const {
        return language_ == BattleTextLanguage::list && assets_.pixel_text_enabled();
    }
    void name(const auto& original, auto member, unsigned identity, unsigned width = 0) {
        if (translated(member, identity)) return;
        name(original);
        // Keep the following column aligned even if an optional label is absent.
        if (width > original.size()) spaces(width - static_cast<unsigned>(original.size()));
    }
    void glyph(std::uint32_t value) {
        require(column_ < region_.width && row_ + 1 < region_.height,
                "Battle readout text exceeds its region");
        require((flags_ & 0xe3U) == 0x21U, "Unsupported battle readout glyph bank/priority");
        const auto at = (unsigned{region_.y} + row_) * 32 + region_.x + column_++;
        const auto palette = (flags_ >> 2U) & 7U;
        require(palette != 4, "Battle text selects an unowned retained palette");
        output_.cells[at] = {255, palette, 10};
        output_.cells[at + 32] = {value, palette, 10};
    }
    void spaces(unsigned count) {
        for (unsigned i = 0; i < count; ++i)
            glyph(255);
    }
    void number(std::uint16_t value, unsigned digits) {
        // The thousands byte is not reduced modulo ten. TrimZeroes3 also
        // examines it before the caller skips it, even for out-of-range MP.
        std::array<std::uint8_t, 4> text{static_cast<std::uint8_t>(180U + value / 1000U),
                                         static_cast<std::uint8_t>(180U + (value / 100U) % 10U),
                                         static_cast<std::uint8_t>(180U + (value / 10U) % 10U),
                                         static_cast<std::uint8_t>(180U + value % 10U)};
        bool leading = true;
        for (unsigned n = 0; n < 3; ++n) {
            if (text[n] != 180)
                leading = false;
            if (leading)
                text[n] = digits == 4 ? 255 : 200;
        }
        for (unsigned n = 4 - digits; n < 4; ++n)
            glyph(text[n]);
    }
    static std::array<std::uint8_t, 6> gauge_tiles(int filled) {
        std::array<std::uint8_t, 6> tiles{249, 0, 0, 0, 0, 250};
        for (unsigned column = 1; column <= 4; ++column, filled -= 8)
            tiles[column] = static_cast<std::uint8_t>(240 + std::clamp(filled, 0, 8));
        return tiles;
    }
    void gauge(std::uint8_t value, std::optional<std::uint16_t> sample = {}, bool morph = false) {
        const auto native = gauge_tiles((value >> 3U) + 1);
        if (sample && (!morph || *sample >= 256)) {
            // Both gauges span one through 32 dots. Only ATB wraps to
            // yellow when its high byte reaches zero.
            const bool ready = *sample < 256;
            const unsigned fill = ready || *sample == 65535 ? 32U * 256U : 256U + (*sample - 256U) * 31U / 255U;
            const auto lower = gauge_tiles(static_cast<int>(fill >> 8U));
            const auto palette = static_cast<std::uint8_t>(
                ((morph ? FF6_ROM_VALUE_BATTLE_ATB_PALETTE_FLAGS_2
                        : ready ? FF6_ROM_VALUE_BATTLE_ATB_PALETTE_FLAGS_0
                                : FF6_ROM_VALUE_BATTLE_ATB_PALETTE_FLAGS_1) >> 2U) & 7U);
            const auto fraction = static_cast<std::uint8_t>(fill & 255U);
            if (fraction || lower != native || palette != ((flags_ >> 2U) & 7U)) {
                const unsigned first = (region_.y + row_ + 1U) * 32U + region_.x + column_;
                output_.battle_gauges.push_back({first, lower, gauge_tiles(static_cast<int>(fill >> 8U) + 1),
                                                 palette, fraction});
            }
        }
        for (auto tile : native) glyph(tile);
    }
    void character(unsigned slot, std::uint8_t kind) {
        constexpr std::array<unsigned, 7> widths{
#include "rom-materials/battle_readout_widths.inc"
        };
        require(kind < widths.size(), "Invalid battle character readout kind");
        const auto& c = view_.characters[slot];
        if (!c) {
            spaces(widths[kind]);
            return;
        }
        switch (kind) {
        case 0:
            for (auto value : c->name)
                glyph(value);
            break;
        case 1:
            number(c->hp.current, 4);
            break;
        case 2:
            if (c->counters.morph) {
                // C1/4A97 selects the Morph program before consulting the
                // gauge setting. It replaces this row only, in palette six.
                const auto saved = flags_;
                flags_ = FF6_ROM_VALUE_BATTLE_ATB_PALETTE_FLAGS_2;
                gauge(c->counters.morph, c->smooth_morph, true);
                flags_ = saved;
            } else if (view_.show_gauges) {
                const auto saved = flags_;
                // Use the original tile attributes for both display paths.
                flags_ = c->counters.atb == 255 ? FF6_ROM_VALUE_BATTLE_ATB_PALETTE_FLAGS_0
                                                : FF6_ROM_VALUE_BATTLE_ATB_PALETTE_FLAGS_1;
                gauge(c->counters.atb, c->smooth_atb);
                flags_ = saved;
            } else {
                glyph(206);
                number(c->hp.maximum, 4);
                glyph(255);
            }
            break;
        case 3:
            number(c->mp.current, 3);
            break;
        case 4:
            number(c->mp.maximum, 3);
            break;
        case 5:
            gauge(c->counters.morph, c->smooth_morph, true);
            break;
        case 6:
            gauge(c->counters.condemned);
            break;
        }
    }
    const BattleReadoutAssets& assets_;
    const BattleReadoutView& view_;
    BattleReadoutRectangle region_;
    TileLayer& output_;
    const BattleTextNames* names_;
    BattleTextLanguage language_;
    unsigned row_ = 0, column_ = 0;
    std::uint8_t flags_ = FF6_ROM_VALUE_BATTLE_TEXT_INITIAL_FLAGS_0;
};
} // namespace

bool draw_translated_hand(const BattleReadoutAssets& assets, unsigned hand,
                          unsigned identity, TileLayer& layer) {
    if (!assets.pixel_text_enabled()) return false;
    const auto& run = assets.labels->held.at(identity);
    if (run.empty()) return false;
    require(hand < 2 && run.size() == translated_skills.width + 1U,
            "Invalid translated hand label");
    const auto first = translated_skills.end(hand) - translated_skills.width;
    layer.cells.at(32 + first) = {run.front(), 0, 10};
    for (unsigned i = 0; i < translated_skills.width; ++i)
        layer.cells.at(96 + first + i) = {run[i + 1], 0, 10};
    return true;
}

void draw_battle_text(const BattleReadoutAssets& assets, const BattleReadoutView& view,
                      BattleReadoutRectangle region, ByteView program, TileLayer& canvas,
                      const BattleTextNames* names, BattleTextLanguage language,
                      std::span<const BattleAttackBank> attack_banks) {
    validate(region);
    require(canvas.columns == 32 && canvas.rows == 8 && canvas.cells.size() == 256,
            "Invalid battle text canvas");
    ReadoutText(assets, view, region, canvas, names, language).run(program, attack_banks);
}
void draw_battle_window(const BattleReadoutAssets& assets, BattleReadoutRectangle rectangle,
                        TileLayer& canvas) {
    require(canvas.columns == 32 && canvas.rows == 8 && canvas.cells.size() == 256,
            "Invalid battle window canvas");
    const auto& p = assets.window_pattern;

    validate(rectangle);
    require(rectangle.width >= 2 && rectangle.height >= 2, "Battle window lacks borders");
    const auto set = [&](unsigned x, unsigned y, unsigned pattern_index) {
        require(p[pattern_index] < 28, "Invalid battle window tile");
        canvas.cells[(rectangle.y + y) * 32 + rectangle.x + x].tile = p[pattern_index];
    };
    for (unsigned y = 0; y < rectangle.height; ++y)
        for (unsigned x = 0; x < rectangle.width; ++x)
            set(x, y,
                y == 0                      ? 16 + x % 4
                : y + 1 == rectangle.height ? 20 + x % 4
                                            : ((y - 1) % 4) * 4 + x % 4);
    for (unsigned y = 0; y < rectangle.height; ++y) {
        set(0, y, 28 + y % 2);
        set(rectangle.width - 1U, y, 32 + y % 2);
    }
    set(0, 0, 24);
    set(rectangle.width - 1U, 0, 25);
    set(0, rectangle.height - 1U, 26);
    set(rectangle.width - 1U, rectangle.height - 1U, 27);
}

std::uint16_t BattleGaugePublication::sample_atb(unsigned row, std::uint16_t value, std::uint16_t rate) {
    const unsigned prior = previous_atb.at(row);
    previous_atb[row] = value;
    // Battle time can advance once per two pictures. Split only an
    // observed normal increment. The following held picture reaches the
    // exact value. Never project past a pause, reset or ready transition.
    if (prior >= 256 && prior + rate == value)
        return static_cast<std::uint16_t>((prior + value) / 2U);
    return value;
}
std::optional<std::uint16_t> BattleGaugePublication::sample_morph(
    unsigned row, unsigned slot, const BattleMorphState& morph) {
    auto& previous = previous_morph.at(row);
    if (morph.owner != slot || morph.counter < 256) {
        previous = 0;
        return {};
    }
    // Interpolate only a confirmed depletion. Revert, expiration and an
    // interrupted transformation can all leave an unrelated low byte.
    const unsigned prior = previous;
    previous = morph.counter;
    if (prior == unsigned{morph.counter} + morph.rate)
        return static_cast<std::uint16_t>((prior + morph.counter) / 2U);
    return morph.counter;
}
void advance_battle_gauge_publication(BattleGaugePublication& gauges,
                                      const std::array<BattleCounterReadout, 4>& counters,
                                      bool prepare, bool hold_hp,
                                      std::optional<std::uint8_t> window_transfer_clock) {
    require(gauges.phase < 4, "Invalid battle gauge publication phase");
    // C1/AC4A..AC75 pairs a gauge with two text strips while the window
    // transfers. Outside that transfer it uses the previous prepared row.
    const auto row = window_transfer_clock ? (*window_transfer_clock >> 1U) & 3U
                                           : (unsigned{gauges.phase} + 3U) & 3U;
    gauges.visible[row] = gauges.prepared[row];
    if (!prepare)
        return;
    gauges.phase = static_cast<std::uint8_t>((unsigned{gauges.phase} + 1U) & 3U);
    // C1/44BB keeps the gauge moving while the opening window owns HP/MP text.
    if (!hold_hp)
        gauges.readout_phase = static_cast<std::uint8_t>((gauges.readout_phase + 1U) & 7U);
    gauges.prepared[gauges.phase] = counters[gauges.phase];
}

BattleReadoutAssets load_battle_readout_assets(const ContentPack& pack) {
    BattleReadoutAssets a;
    a.skins = load_menu_window_skins(pack);
    const auto font = decode_tiles(pack.get("menu_graphics_small_font_2bpp"), 2);
    const auto palette = pack.get("menu_graphics_battle_font_pal_pal");
    const auto names = pack.get("text_monster_name_bin");
    const auto pattern = pack.get("battle_window_pattern");
    const auto windows = pack.get("battle_readout_windows");
    const auto positions = pack.get("battle_readout_positions");
    const auto programs = pack.get("battle_readout_programs");
    require(font.size() == 256 && palette.size() == 64 && names.size() == 3840 &&
                pattern.size() == 36 && windows.size() == 8 && positions.size() == 32 &&
                programs.size() == 56,
            "Invalid battle readout resource extent");
    std::ranges::copy(font, a.font.begin());
    for (unsigned i = 0; i < 32; ++i)
        a.font_colors[i] = read16(palette, i * 2) & 32767U;
    for (unsigned i = 0; i < 384; ++i)
        std::copy_n(names.begin() + i * 10, 10, a.monster_names[i].begin());
    a.labels = make_labels(pack, a);
    for (unsigned i = 0; i < 36; ++i) {
        require(pattern[i] >= 32 && pattern[i] < 60, "Invalid battle window pattern tile");
        a.window_pattern[i] = static_cast<std::uint8_t>(pattern[i] - 32U);
    }
    for (unsigned i = 0; i < 2; ++i) {
        const auto address = read16(windows, i * 4 + 2);
        require(address >= 0x8d13 && (address - 0x8d13) % 2 == 0,
                "Invalid battle window position encoding");
        const auto cell = (address - 0x8d13U) / 2U;
        require(cell < 256, "Battle window position exceeds canvas");
        a.windows[i] = {static_cast<std::uint8_t>(cell % 32), static_cast<std::uint8_t>(cell / 32),
                        windows[i * 4], windows[i * 4 + 1]};
        validate(a.windows[i]);
    }
    constexpr std::array<unsigned, 5> starts{0, 16, 32, 44, 56};
    for (unsigned i = 0; i < 4; ++i) {
        const auto address = read16(positions, i * 8 + 2);
        require(address >= 0x5855 && (address - 0x5855) % 2 == 0,
                "Invalid battle text position encoding");
        const auto cell = (address - 0x5855U) / 2U;
        const auto width = read16(positions, i * 8 + 4), height = read16(positions, i * 8 + 6);
        require(cell < 256 && width <= 64 && width % 2 == 0 && height <= 8,
                "Invalid battle text region");
        a.text_regions[i] = {
            static_cast<std::uint8_t>(cell % 32), static_cast<std::uint8_t>(cell / 32),
            static_cast<std::uint8_t>(width / 2), static_cast<std::uint8_t>(height)};
        validate(a.text_regions[i]);
        a.programs[i].assign(programs.begin() + starts[i], programs.begin() + starts[i + 1]);
    }
    if (a.pixel_text_enabled()) {
        // The extracted program adds one blank after each enemy name.
        auto& enemies = a.text_regions[0];
        enemies.x = a.windows[0].x;
        enemies.width = translated_enemy_width + 1;
        require(enemies.x + enemies.width <= a.text_regions[1].x,
                "Enemy names reach the party readout");
    }
    return a;
}
BattleReadoutView make_battle_readout_view(const BattleParty& party, const BattleState& battle,
                                           bool hide_names, bool show_gauges, BattleGaugePublication* gauges) {
    BattleReadoutView view;
    view.show_gauges = show_gauges;
    unsigned row = 0;
    if (!hide_names)
        for (unsigned i = 0; i < 4; ++i) {
            const auto& slot = party.slots[i];
            if (slot.graphics && slot.present && !slot.enemy) {
                const auto& display = battle.character_display[i];
                auto& character = view.characters[row];
                character = BattleReadoutCharacter{slot.name, display.hp, display.mp, battle.display.counters[i]};
                if (gauges) {
                    const auto& turn = battle.turns[i];
                    if (show_gauges)
                        character->smooth_atb = gauges->sample_atb(row, turn.atb, turn.rates.atb);
                    character->smooth_morph = gauges->sample_morph(row, i, battle.morph);
                }
                ++row;
            }
        }
    for (unsigned i = 0; i < 4; ++i)
        view.monsters[i] = battle.display.names[i].identity;
    return view;
}
void clear_battle_text(TileLayer& canvas) {
    // List, equipment and Slot pages reuse the party's font and palettes.
    // The animation belongs to the old glyphs, not the shared font.
    canvas.cells.assign(256, RasterCell{255, 0, 10});
    canvas.battle_gauges.clear();
}
void draw_battle_event_timer(TileLayer& readout, std::uint16_t frames) {
    // C1/0BEA writes five cells at $78E4 in the $7800 page. The menu's
    // normal line bindings choose when each part of that page is visible.
    constexpr auto byte_offset = FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_5 + FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_6;
    static_assert(byte_offset % sizeof(RasterCell) == 0);
    constexpr unsigned first = byte_offset / sizeof(RasterCell);
    constexpr unsigned depth = 1 + 9 * FF6_ROM_VALUE_BATTLE_TIMER_PRIORITY_0;
    const auto digits = event_timer_digits(frames);
    require(readout.columns == 32 && readout.rows == 8 && readout.cells.size() == 256,
            "Invalid battle timer canvas");
    for (unsigned i = 0; i < digits.size(); ++i) {
        const auto glyph = i == 0 && !digits[i] ? 0xffU : digits[i] == 10 ? 0xc1U : 0xb4U + digits[i];
        readout.cells[first + i] = {glyph, 0, depth};
    }
}
BattleReadoutLayers make_battle_readout_layers(const BattleReadoutAssets& assets,
                                               const BattleReadoutView& view) {
    require(view.window.skin < 8 && view.font_color <= 32767, "Invalid battle readout appearance");
    BattleReadoutLayers out;
    auto& window = out.windows;
    const auto& skin = assets.skins[view.window.skin];
    window.columns = 32;
    window.rows = 8;
    window.wrap_x = window.wrap_y = false;
    window.tiles.assign(skin.tiles.begin(), skin.tiles.end());
    window.tiles.emplace_back();
    window.cells.assign(256, RasterCell{28, 0, 4 + 3 * FF6_ROM_VALUE_BATTLE_WINDOW_PRIORITY_0});
    window.palettes.resize(1);
    const auto colors = view.window.colors.value_or(skin.colors);
    for (unsigned i = 0; i < 7; ++i)
        window.palettes[0][i + 1] = blend_color(colors[i], FF6_ROM_VALUE_BATTLE_WINDOW_PALETTE_LIFT_0 * 1057U, ColorBlend::add);
    for (const auto rectangle : assets.windows)
        draw_battle_window(assets, rectangle, window);
    window.lines.resize(224);
    for (unsigned y = 0; y < 224; ++y) {
        auto& line = window.lines[y];
        line.enabled = y >= FF6_ROM_VALUE_BATTLE_READOUT_WINDOW_ROWS_1 && y < FF6_ROM_VALUE_BATTLE_READOUT_WINDOW_ROWS_0;
        line.offset_y = -FF6_ROM_VALUE_BATTLE_READOUT_WINDOW_ROWS_1;
        line.blend = static_cast<ColorBlend>(FF6_ROM_VALUE_BATTLE_WINDOW_COLOR_ARITHMETIC_0);
        line.operand = static_cast<Rgb555>((y >= FF6_ROM_VALUE_BATTLE_WINDOW_GRADIENT_GEOMETRY_0 ? (y - FF6_ROM_VALUE_BATTLE_WINDOW_GRADIENT_GEOMETRY_0) / FF6_ROM_VALUE_BATTLE_WINDOW_GRADIENT_PERIOD_0 : 0) * 1057);
    }
    auto& text = out.text;
    text.columns = 32;
    text.rows = 8;
    text.wrap_x = text.wrap_y = false;
    text.tiles.assign(assets.font.begin(), assets.font.end());
    if (assets.labels)
        text.tiles.insert(text.tiles.end(), assets.labels->extra.begin(), assets.labels->extra.end());
    clear_battle_text(text);
    text.palettes.resize(8);
    for (unsigned palette = 0; palette < 8; ++palette)
        for (unsigned c = 0; c < 4; ++c)
            text.palettes[palette][c] = assets.font_colors[palette * 4 + c];
    text.palettes[0][3] = view.font_color;
    if (view.flashback) {
        filter_battle_flashback(window.palettes[0]);
        for (auto& bank : text.palettes)
            filter_battle_flashback(bank);
    }
    for (unsigned i = 0; i < 4; ++i) {
        validate(assets.text_regions[i]);
        draw_battle_text(assets, view, assets.text_regions[i], assets.programs[i], text);
    }
    text.lines.resize(224);
    for (unsigned y = 0; y < 224; ++y) {
        auto& line = text.lines[y];
        line.enabled = y >= FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_1 && y < FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_0;
        // The original visible/skipped bands compress the stored glyph rows.
        line.offset_y = y >= FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_1
            ? static_cast<std::int32_t>((y - FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_1) /
                FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_2 * FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_3) - FF6_ROM_VALUE_BATTLE_TEXT_LAYOUT_4 : 0;
    }
    return out;
}
} // namespace ff6
