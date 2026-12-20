#include "ff6/advance_items.hpp"
#include "ff6/advance_den.hpp"
#include "ff6/menu_canvas.hpp"
#include "rom-materials/canvas_inventory_separator.macros.inc"
#include "rom-materials/item_target_default_palette.macros.inc"
#include "rom-materials/canvas_scroll_period.macros.inc"
#include "rom-materials/canvas_scroll_frames.macros.inc"
#include "rom-materials/canvas_page_arrow_tile.macros.inc"
#include "rom-materials/canvas_status_tiles.macros.inc"
#include "rom-materials/canvas_status_pitch.macros.inc"
#include "rom-materials/canvas_colorbar_tiles.macros.inc"
#include "rom-materials/canvas_status_step.macros.inc"
#include "rom-materials/canvas_colorbar_step.macros.inc"
#include "rom-materials/canvas_status_end.macros.inc"
#include "rom-materials/canvas_element_row.macros.inc"
#include "rom-materials/canvas_element_limit.macros.inc"
#include "rom-materials/canvas_wounded_palette.macros.inc"
#include "ff6/advance_catalog.hpp"
#include "ff6/fit_text.hpp"
#include "ff6/pixel_text.hpp"
#include <algorithm>

namespace ff6 {
namespace {
// Prefer the native two-line font. For longer descriptions compose three
// compact lines in the same 28-pixel panel. Reserve the right end of the last
// row for the MP-cost or item-count inset, and balance complete words.
Bytes wrap_words(const MenuLayoutAssets& assets, Bytes encoded, unsigned columns, unsigned last) {
    if (encoded.size() > 160)
        throw std::invalid_argument("Excessive translated description length");
    std::vector<std::size_t> spaces;
    std::vector<unsigned> length{0}, compact{0};
    for (std::size_t i = 0; i < encoded.size(); ++i) {
        if (encoded[i] == 0xff)
            spaces.push_back(i);
        length.push_back(length.back() + assets.widths.at(encoded[i] - 96));
        compact.push_back(compact.back() + small_advance(assets.shared.sidebar_font.at(encoded[i])));
    }
    if (length.back() <= columns * 8 - 2) return encoded;
    // Avoid a one-word widow when a balanced break fits the second line.
    unsigned score = 0;
    std::size_t split = 0;
    for (auto i : spaces) {
        const auto left = length[i], right = length.back() - length[i + 1];
        if (left > columns * 8 - 2 || right > last * 8 - 2) continue;
        const auto cost = std::max(left * last, right * columns);
        if (!score || cost < score) {
            score = cost;
            split = i;
        }
    }
    if (split) {
        encoded[split] = 1;
        return encoded;
    }
    std::size_t a = 0, b = 0;
    unsigned best = 0;
    for (auto first : spaces)
        for (auto second : spaces) {
            if (first >= second) continue;
            const auto need = std::max({compact[first] * last,
                                        (compact[second] - compact[first + 1]) * last,
                                        (compact.back() - compact[second + 1]) * columns});
            if (best && need >= best) continue;
            best = need;
            a = first;
            b = second;
        }
    if (!best) throw std::invalid_argument("Unsupported translated description layout");
    encoded[a] = encoded[b] = 1;
    return encoded;
}

Bytes wrap_description(const MenuLayoutAssets& assets, std::string_view value, unsigned last) {
    return wrap_words(assets, small_menu_text(value), 28, last);
}

void localize_menu(MenuLayoutAssets& assets, const ContentPack& pack) {
    assets.translated = true;
    proportional_widths(assets.large_font, assets.widths);
    // Stop both item windows at the left edge of the party panel. Long
    // names can use both rows instead of crossing the first portrait.
    assets.windows.at("itemtargetitemnamewindow").interior_columns =
        assets.windows.at("itemtargetqtywindow").interior_columns;
    // The full relic notice needs a third row above the equipment slots.
    assets.windows.emplace("reequipnotice", MenuWindowPlacement{0, 1, 1, 28, 3});
    // Give the translated formation heading two more columns. The adjacent
    // prompt can use both interior lines, including for the three-party case.
    auto& heading = assets.windows.at("partytitlewindow");
    auto& message = assets.windows.at("partymsgwindow");
    heading.interior_columns += 2;
    message.column += 2;
    message.interior_columns -= 2;
    for (auto& [id, label] : assets.captions) {
        // The hand occupies x=96..111 on the first configuration page.
        // Move every left-hand label together, including native options.
        if (id.starts_with("config") && label.column == 3 && label.page == 0)
            label.column = 2;
        const auto row = pixel_text(pack, id, 0);
        // The native message-speed label names the slider and fits before the hand.
        if (id == "configmsgspeedtext") {
            label.cells = 10;
            continue;
        }
        if (row.empty()) continue;
        if (id == "equipoptimummsgtext" || id == "equipemptymsgtext") {
            assets.data[id] = wrap_description(assets, row, 28);
            continue;
        }
        label.cells = label.glyphs.size();
        if (id.starts_with("config") && label.column == 2) label.cells = 10;
        if (id == "partytitletext") label.cells = heading.interior_columns;
        if (id == "partyleveltext") label.cells = 3;
        if (id == "configtitletext") {
            // Unused space to the left of the header can fit the full title.
            auto& box = assets.windows.at("configlabelwindow");
            box.column = 16;
            box.interior_columns = 13;
            label.column = 17;
            label.cells = box.interior_columns;
        }
        // Leave the two cells immediately before each command for the hand.
        if (id == "equipoptionoptimumtext") {
            label.column = 8;
            label.cells = 6;
        }
        if (id == "equipoptionremovetext") {
            label.column = 16;
            label.cells = 5;
        }
        if (id == "equipoptionemptytext") {
            label.column = 23;
            label.cells = 7;
        }
        if (id.ends_with("strengthtext") || id.ends_with("speedtext"))
            label.cells = std::max(label.cells, std::size_t{7});
        if (id == "itemmagdeftext" || id == "itemmblocktext" ||
            id == "itemstrengthtext" || id == "itemelementweaktext") label.cells = 8;
        if (id == "statusmagdeftext" || id == "statusmagevadetext") label.cells = 9;
        if (id.ends_with("magdeftext") || id.ends_with("magevadetext") || id == "itemmblocktext") {
            // Equipment only has seven cells before the old value. Shorten
            // the common qualifier, keeping the translated stat distinct.
            const auto space = row.find(' ');
            if (space != std::string_view::npos && row.size() > label.cells) {
                auto stat = row.substr(space + 1);
                // Keep a visible gap before three-digit comparison values.
                if (id.starts_with("equip")) stat = stat.substr(0, 3);
                label.glyphs = small_menu_text(std::string(row.substr(0, 1)) + "." +
                                               std::string(stat));
                continue;
            }
        }
        if (id == "colosseumitemmsgtext")
            label.cells = assets.windows.at("colosseumitemmsgwindow").interior_columns;
        // The narrow header sits over the multiplier, beside the progress
        // column. Use the existing final word when the qualifier won't fit.
        if (id == "genjulearnratetext" && row.find(' ') != row.npos) {
            label.glyphs = small_menu_text(row.substr(row.rfind(' ') + 1));
            continue;
        }
        if (id == "genjulearnpcttext") {
            label.column = 22;
            label.cells = 8;
        }
        // Keep a full cell between the level label and the equipped Esper.
        if (id == "skillscharleveltext") label.column = 19;
        if (id == "skillscharleveltext" || id == "statusleveltext") label.cells = 3;
        if (id == "statusstrengthtext" || id == "statusspeedtext" ||
            id == "statusstaminatext" || id == "statusmagpwrtext") {
            label.column = 2;
            label.cells = 8;
        }
        if (id.starts_with("shoptypetext_") ||
            (id.starts_with("skills") && id.ends_with("titletext"))) {
            const auto& box = assets.windows.at(id.starts_with("shop") ? "shopbuytitlewindow"
                                                                       : "skillsmpwindow");
            label.column = static_cast<std::uint8_t>(box.column + 1);
            label.cells = box.interior_columns;
        }
        if (id.starts_with("shop") && label.column == 11)
            label.cells = assets.windows.at("shopbuymsgwindow").interior_columns;
        if (id.starts_with("game") && label.column == 23) label.cells = 7;
        if (id == "itemoptionraretext") {
            label.column = 22;
            label.cells = 8;
        }
        if (id == "itemattackelementtext" || id == "itemrunictext" ||
            id == "item2handtext" || id == "itembushidotext") label.cells = 12;
        if (id == "finalordermsgtext") {
            label.column = 2;
            label.cells = 28;
        }
        label.glyphs = small_menu_text(row);
    }
    if (const auto row = pixel_text(pack, "genjuatleveluptext", 0); !row.empty())
        assets.data.at("genjuatleveluptext") = small_menu_text(row);
    if (const auto row = pixel_text(pack, "genjuequiperrormsgtext", 0); !row.empty())
        assets.data.at("genjuequiperrormsgtext") = small_menu_text(row);
    for (std::size_t i = 0; i < assets.party_prompts.size(); ++i)
        assets.party_prompts[i] = small_menu_text(pixel_text(pack, "party_prompt", i + 1));
    const auto names = [&](auto& table, std::string_view key) {
        for (std::size_t i = 0; i < table.size(); ++i) {
            const auto row = pixel_text(pack, key, i);
            if (row.empty()) continue;
            auto& name = table[i];
            auto translated = small_menu_text(row);
            name.cells = name.glyphs.size();
            if (key == "item" || (key == "attack" && i < assets.magic_descriptions.size()))
                translated.insert(translated.begin(), name.glyphs.front());
            name.glyphs = std::move(translated);
        }
    };
    auto items = std::span{assets.item_names}.first(native_item_count);
    names(items, "item");
    names(assets.rare_names, "rare");
    names(assets.attack_names, "attack");
    names(assets.command_names, "command");
    auto shared_espers = std::span{assets.esper_names}.first(assets.esper_descriptions.size());
    names(shared_espers, "esper");
    names(assets.bushido_names, "bushido");
    names(assets.dance_names, "dance");
    names(assets.monster_names, "monster");
    names(assets.esper_bonus_names, "bonus");
    const auto descriptions = [&](auto& table, std::string_view key, std::size_t base = 0,
                                  unsigned last = 20) {
        for (std::size_t i = 0; i < table.size(); ++i)
            if (const auto row = pixel_text(pack, key, base + i); !row.empty())
                table[i] = wrap_description(assets, row, last);
    };
    // Both item panels reserve the last four cells for the inventory count.
    auto item_text = std::span{assets.item_descriptions}.first(native_item_count);
    descriptions(item_text, "item_desc", 0, 24);
    descriptions(assets.rare_descriptions, "rare_desc", 0, 24);
    descriptions(assets.magic_descriptions, "attack_desc");
    descriptions(assets.bushido_descriptions, "attack_desc", 85);
    descriptions(assets.blitz_descriptions, "attack_desc", 93);
    descriptions(assets.lore_descriptions, "attack_desc", 139);
    descriptions(assets.dance_descriptions, "dance_desc");
    descriptions(assets.esper_descriptions, "esper_desc");
    descriptions(assets.esper_bonus_descriptions, "bonus_desc");
}
} // namespace

MenuLayoutAssets load_menu_layouts(const ContentPack& pack) {
    MenuLayoutAssets result;
    result.shared = load_main_menu(pack);
    for (const auto& resource : pack.resources) {
        if (resource.id.starts_with("field_menu_label_")) {
            const auto& b = resource.bytes;
            if (b.size() < 3 || b.back() != 0)
                throw std::invalid_argument("Invalid menu caption");
            const auto pos = read16(b, 0);
            const unsigned base = pos < 0x5849 ? 0x3849 : 0x7849;
            if (pos < base || pos >= base + 8192 || ((pos - base) & 1U))
                throw std::invalid_argument("Invalid menu caption position");
            const auto cell = (pos - base) / 2;
            result.captions.emplace(resource.id.substr(17),
                                    MenuCaption{static_cast<std::uint8_t>(cell % 32),
                                                static_cast<std::uint8_t>((cell % 1024) / 32),
                                                static_cast<std::uint8_t>(cell / 1024),
                                                Bytes(b.begin() + 2, b.end() - 1), base == 0x3849});
        } else if (resource.id.starts_with("field_menu_data_")) {
            result.data.emplace(resource.id.substr(16), resource.bytes);
        } else if (resource.id.starts_with("field_menu_window_")) {
            const auto& b = resource.bytes;
            if (b.size() != 4)
                throw std::invalid_argument("Invalid menu window");
            const auto pos = read16(b, 0);
            if (pos < 0x5849 || pos >= 0x7849 || ((pos - 0x5849) & 1U))
                throw std::invalid_argument("Invalid menu window position");
            const auto cell = (pos - 0x5849) / 2;
            // A page is a layout identity only. Native callers select the page's
            // windows directly, so each selected window starts at local x/y.
            result.windows.emplace(
                resource.id.substr(18),
                MenuWindowPlacement{0, static_cast<std::uint8_t>(cell % 32),
                                    static_cast<std::uint8_t>((cell % 1024) / 32), b[2], b[3]});
        }
    }
    const auto names = pack.get("text_item_name_bin");
    if (names.size() != 256 * 13)
        throw std::invalid_argument("Invalid item names");
    for (unsigned i = 0; i < 256; ++i) {
        const auto name = names.subspan(i * 13, 13);
        result.item_names[i].glyphs.assign(name.begin(), name.end());
    }
    const auto symbols = pack.get("text_item_symbol_name_bin");
    if (symbols.size() % 7 || symbols.size() > 17 * 7)
        throw std::invalid_argument("Invalid item symbol names");
    for (unsigned i = 0; i < symbols.size() / 7; ++i)
        result.item_symbols[i].assign(symbols.begin() + i * 7, symbols.begin() + (i + 1) * 7);
    const auto decode_descriptions = [&](auto& destination, const char* pointer_id,
                                         const char* text_id) {
        const auto pointers = pack.get(pointer_id), bytes = pack.get(text_id);
        if (pointers.size() < destination.size() * 2 || pointers.size() % 2)
            throw std::invalid_argument("Invalid description pointers");
        // Padded esper/bonus tables end with one-past-end pointers for unused
        // identities. They are sentinels, not descriptions to dereference.
        for (unsigned i = static_cast<unsigned>(destination.size()) * 2; i < pointers.size();
             i += 2)
            if (read16(pointers, i) != bytes.size())
                throw std::invalid_argument("Invalid unused description sentinel");
        for (unsigned i = 0; i < destination.size(); ++i) {
            auto at = std::size_t{read16(pointers, i * 2)};
            while (at < bytes.size() && bytes[at]) {
                if ((bytes[at] < 128 && bytes[at] != 1) || destination[i].size() >= 128)
                    throw std::invalid_argument("Unsupported menu description glyph");
                destination[i].push_back(bytes[at++]);
            }
            if (at == bytes.size())
                throw std::invalid_argument("Unterminated menu description");
        }
    };
    auto item_text = std::span{result.item_descriptions}.first(native_item_count);
    decode_descriptions(item_text, "text_item_desc_ptr_bin", "text_item_desc_bin");
    decode_descriptions(result.rare_descriptions, "text_rare_item_desc_ptr_bin",
                        "text_rare_item_desc_bin");
    decode_descriptions(result.magic_descriptions, "text_magic_desc_ptr_bin",
                        "text_magic_desc_bin");
    decode_descriptions(result.esper_descriptions, "text_genju_attack_desc_ptr_bin",
                        "text_genju_attack_desc_bin");
    decode_descriptions(result.blitz_descriptions, "text_blitz_desc_ptr_bin",
                        "text_blitz_desc_bin");
    decode_descriptions(result.bushido_descriptions, "text_bushido_desc_ptr_bin",
                        "text_bushido_desc_bin");
    decode_descriptions(result.lore_descriptions, "text_lore_desc_ptr_bin", "text_lore_desc_bin");
    decode_descriptions(result.esper_bonus_descriptions, "text_genju_bonus_desc_ptr_bin",
                        "text_genju_bonus_desc_bin");
    const auto fixed = [&](auto& destination, const char* id, unsigned first, unsigned count,
                           unsigned width) {
        const auto bytes = pack.get(id);
        if (bytes.size() != count * width || first + count > destination.size())
            throw std::invalid_argument(std::string{"Invalid menu names: "} + id);
        for (unsigned i = 0; i < count; ++i)
            destination[first + i].glyphs.assign(bytes.begin() + i * width,
                                                 bytes.begin() + (i + 1) * width);
    };
    fixed(result.attack_names, "text_magic_name_bin", 0, 54, 7);
    fixed(result.attack_names, "text_genju_attack_name_bin", 54, 27, 10);
    fixed(result.attack_names, "text_attack_name_bin", 81, 175, 10);
    fixed(result.command_names, "text_battle_cmd_name_bin", 0, 32, 7);
    fixed(result.esper_names, "text_genju_name_bin", 0, 27, 8);
    fixed(result.bushido_names, "text_bushido_name_bin", 0, 8, 12);
    fixed(result.dance_names, "text_dance_name_bin", 0, 8, 12);
    fixed(result.esper_bonus_names, "text_genju_bonus_name_bin", 0, 17, 9);
    fixed(result.monster_names, "text_monster_name_bin", 0, 384, 10);
    const auto rare = pack.get("text_rare_item_name_bin");
    if (rare.size() != 20 * 13)
        throw std::invalid_argument("Invalid rare item names");
    for (unsigned i = 0; i < 20; ++i)
        result.rare_names[i].glyphs.assign(rare.begin() + i * 13, rare.begin() + (i + 1) * 13);
    result.large_font = decode_glyphs(pack.get("large_font_large_font_rows_1bpp"));
    const auto widths = pack.get("font_tables_widths");
    result.widths.assign(widths.begin(), widths.end());
    result.sprites = decode_tiles(pack.get("menu_graphics_menu_sprite_4bpp"), 4);
    const auto palette = pack.get("interface_palettes_menu_pal_pal");
    for (unsigned i = 0; i < 4; ++i)
        result.status_colors[12 + i] = read16(palette, 192 + i * 2) & 32767U;
    result.data["colorbarpal"] = Bytes(palette.begin() + 128, palette.begin() + 160);
    const auto animation = pack.get("data_d8e8c8_menu_animation_and_letters");
    result.data["elementsymbols"] = Bytes(animation.begin() + 70, animation.begin() + 79);
    const auto blitz = pack.get("data_c47a40_blitz_code");
    if (blitz.size() != 96)
        throw std::invalid_argument("Invalid Blitz inputs");
    for (unsigned i = 0; i < 8; ++i)
        std::copy_n(blitz.begin() + i * 12, 10, result.blitz_inputs[i].begin());
    if (has_pixel_text(pack)) localize_menu(result, pack);
    // Both the field menu and reserve-party preview use these names. Only
    // the common names have SNES/Pixel Remaster variants.
    if (has_advance_feature(pack, AdvanceFeature::adventures)) {
        // The extra story flags are in the same order as the two
        // supplemental rare-item records. Keep base translations intact.
        for (const auto& award : decode_advance_den(pack.get(advance_den_resource)).awards) {
            result.rare_names.push_back({small_menu_text(award.name), 13});
            result.rare_descriptions.push_back(wrap_description(result, award.description, 24));
        }
        const auto extras = decode_advance_items(pack.get(advance_items_resource));
        for (std::size_t i = 0; i < extras.size(); ++i) {
            const auto& item = extras[i];
            auto text = small_menu_text(item.name);
            text.insert(text.begin(), names[item.icon_item * 13]);
            result.item_names[native_item_count + i] = {std::move(text), 13};
            result.item_descriptions[native_item_count + i] = wrap_description(result, item.description, 24);
        }
        const auto labels = decode_advance_catalog(pack.get(advance_labels_resource),
                                                   AdvanceFeature::adventures, true);
        for (unsigned i = 0; i < 4; ++i)
            result.esper_names[27 + i] = {small_menu_text(labels[3 + i].text), 8};
    }
    return result;
}
MenuCanvas::MenuCanvas(const MenuLayoutAssets& assets, const MenuWindowAppearance& appearance,
                       Rgb555 font_color, std::uint8_t intensity)
    : assets_(assets), appearance_(appearance), font_color_(font_color) {
    if (font_color > 32767 || intensity > 15)
        throw std::invalid_argument("Invalid menu colors");
    scene_.intensity.assign(224, intensity);
    scene_.objects.emplace();
    scene_.objects->lines.resize(224);
}
void MenuCanvas::windows(std::initializer_list<std::string_view> names) {
    windows(std::span{names.begin(), names.size()});
}
void MenuCanvas::windows(std::span<const std::string_view> names) {
    std::vector<MenuWindowPlacement> placements;
    for (auto name : names)
        placements.push_back(assets_.windows.at(std::string{name}));
    scene_.layers.push_back(make_menu_windows(assets_.shared.windows, placements, appearance_));
}
void MenuCanvas::rectangle(MenuWindowPlacement placement) {
    scene_.layers.push_back(
        make_menu_windows(assets_.shared.windows, std::span{&placement, 1}, appearance_));
}
void MenuCanvas::glyph(std::uint8_t code, int x, int y, unsigned color, bool flip_x, bool flip_y) {
    const std::array bytes{code};
    text(bytes, x, y, color);
    auto& cell = scene_.layers.back().cells.front();
    cell.flip_x = flip_x;
    cell.flip_y = flip_y;
}
void MenuCanvas::color_bar(unsigned amount, int x, int y) {
    if (amount > 31)
        throw std::invalid_argument("Invalid menu color component");
    const auto& colors = assets_.data.at("colorbarpal");
    constexpr auto partial_start = FF6_ROM_VALUE_CANVAS_COLORBAR_TILES_3;
    constexpr auto partial_step = FF6_ROM_VALUE_CANVAS_COLORBAR_STEP_0;
    for (int i = -1; i <= 8; ++i) {
        glyph(255, x + i * 8, y);
        auto& layer = scene_.layers.back();
        const auto tile = i < 0                       ? FF6_ROM_VALUE_CANVAS_COLORBAR_TILES_0
                          : i == 8                    ? FF6_ROM_VALUE_CANVAS_COLORBAR_TILES_1
                          : unsigned(i) < amount / 4  ? FF6_ROM_VALUE_CANVAS_COLORBAR_TILES_2
                          : unsigned(i) == amount / 4 ? partial_start + (amount % 4) * partial_step
                                                      : partial_start;
        layer.tiles[0] = assets_.shared.body_font[tile];
        for (unsigned p = 0; p < 16; ++p)
            layer.palettes[0][p] = read16(colors, p * 2) & 32767U;
    }
}
void MenuCanvas::elements(std::uint8_t mask, int x, int y) {
    const auto& codes = assets_.data.at("elementsymbols");
    unsigned column = 0;
    for (unsigned i = 0; i < 8 && column < FF6_ROM_VALUE_CANVAS_ELEMENT_LIMIT_0; ++i)
        if (mask & (128U >> i)) {
            const std::array code{codes.at(i)};
            description(code, x + static_cast<int>(column++) * int{FF6_ROM_VALUE_CANVAS_ELEMENT_ROW_0} * 4, y);
        }
}
void MenuCanvas::status(std::uint8_t conditions, std::uint8_t persistent, int x, int y) {
    if (conditions & 128U) {
        text(assets_.shared.wounded_label, x, y + 7, FF6_ROM_VALUE_CANVAS_WOUNDED_PALETTE_0);
        return;
    }
    // Extraction authenticates every frame's equal stride and the last endpoint.
    constexpr auto first_tile = FF6_ROM_VALUE_CANVAS_STATUS_TILES_0;
    constexpr auto tile_step = FF6_ROM_VALUE_CANVAS_STATUS_STEP_0;
    static_assert(first_tile + 7 * tile_step == FF6_ROM_VALUE_CANVAS_STATUS_END_0);
    const auto mask = (conditions & 0x70U) | ((conditions & 7U) << 1) | (persistent & 128U);
    unsigned column = 0;
    for (unsigned i = 0; i < 7; ++i)
        if (mask & (128U >> i)) {
            std::array<Tile, 4> tiles;
            for (unsigned q = 0; q < 4; ++q)
                tiles[q] = assets_.sprites.at(first_tile + i * tile_step + (q / 2) * 16 + q % 2);
            image(tiles, 2, assets_.status_colors,
                  x + int(column++) * int{FF6_ROM_VALUE_CANVAS_STATUS_PITCH_0}, y);
        }
}
void MenuCanvas::swatch(Rgb555 color, int x, int y) {
    glyph(255, x, y);
    auto& layer = scene_.layers.back();
    layer.tiles[0].fill(1);
    layer.palettes[0][1] = color;
}
void MenuCanvas::text(ByteView glyphs, int x, int y, unsigned color, std::size_t cells) {
    text(glyphs, x, y, color, cells, false);
}
void MenuCanvas::text(ByteView glyphs, int x, int y, unsigned color, std::size_t cells,
                      bool center, unsigned revealed) {
    draw_text(glyphs, x, y, color, cells, center, revealed, assets_.translated);
}
void MenuCanvas::label(ByteView glyphs, int x, int y, unsigned color, std::size_t cells, bool center) {
    draw_text(glyphs, x, y, color, cells, center, 256, true);
}
void MenuCanvas::draw_text(ByteView glyphs, int x, int y, unsigned color, std::size_t cells,
                           bool center, unsigned revealed, bool proportional) {
    if (color >= 8 || glyphs.size() > 64)
        throw std::invalid_argument("Invalid menu text");
    if (glyphs.empty())
        return;
    TileLayer layer;
    layer.columns = static_cast<std::uint16_t>(glyphs.size());
    layer.rows = 1;
    layer.wrap_x = layer.wrap_y = false;
    layer.palettes.resize(1);
    std::copy_n(assets_.shared.text_colors.begin() + color * 4, 4, layer.palettes[0].begin());
    if (color == 0)
        layer.palettes[0][3] = font_color_;
    // Captions without an explicit budget retain their original bounds.
    // Quantities, page markers, individual tiles and number padding remain
    // fixed on the grid even with the translated menu selected.
    if (!cells && proportional &&
        std::ranges::any_of(glyphs, [](auto c) { return c >= 0x80 && c < 0xb4; }))
        cells = glyphs.size();
    unsigned clip = 256;
    if (cells && (proportional || glyphs.size() > cells || center || revealed < 256)) {
        auto run = layout_menu_text(assets_.shared.sidebar_font, glyphs, cells, center);
        if (revealed < run.ends.size())
            clip = revealed ? run.ends[revealed - 1] : 0U;
        layer.tiles = std::move(run.tiles);
        layer.columns = static_cast<std::uint16_t>(layer.tiles.size());
    } else {
        bool ended = false;
        for (auto glyph : glyphs) {
            ended = ended || glyph == 0;
            layer.tiles.push_back(ended ? Tile{} : assets_.shared.sidebar_font.at(glyph));
        }
    }
    for (std::uint32_t i = 0; i < layer.columns; ++i)
        layer.cells.push_back({i, 0, 11 * 256});
    layer.lines.resize(224);
    for (auto& line : layer.lines) {
        line.offset_x = -x;
        line.offset_y = -y;
        if (clip < 256)
            line.right = static_cast<std::uint16_t>(std::clamp(x + int(clip), 0, 256));
    }
    scene_.layers.push_back(std::move(layer));
}
std::size_t menu_word_break(ByteView glyphs, std::size_t cells, std::span<const Tile> font) {
    const auto measure = [&](ByteView words) {
        return font.empty() ? words.size() * 8 : small_width(font, words);
    };
    const auto total = measure(glyphs);
    if (!cells || total <= cells * 8) return 0;
    std::size_t split = 0, longest = total;
    for (std::size_t i = 1; i + 1 < glyphs.size(); ++i) {
        if (glyphs[i] != 0xff) continue;
        const auto width = std::max(measure(glyphs.first(i)), measure(glyphs.subspan(i + 1)));
        if (width <= longest) {
            longest = width;
            split = i;
        }
    }
    return split;
}
void MenuCanvas::caption(std::string_view name, unsigned color, int x, int y) {
    const auto& label = assets_.captions.at(std::string{name});
    x += label.column * 8;
    y += label.row * 8 - 1;
    if (assets_.translated && name == "partytitletext") y -= 2;
    // Shop prompts have two interior rows. Final order has room for two
    // centered lines above Reset. All other captions keep their own origin.
    const bool order = name == "finalordermsgtext";
    if (assets_.translated && (order || (name.starts_with("shop") && name.ends_with("msgtext")))) {
        const ByteView words = label.glyphs;
        if (const auto split = menu_word_break(words, label.cells, assets_.shared.sidebar_font)) {
            const auto line = [&](ByteView part, int top) {
                text(part, x, top, color, label.cells, order);
            };
            line(words.first(split), y - (order ? 10 : 3));
            line(words.subspan(split + 1), y + (order ? 0 : 5));
            return;
        }
    }
    const bool center = assets_.translated && (order || name == "configtitletext" || name == "partytitletext" ||
        name == "genjulearnratetext" || name == "genjulearnpcttext" ||
        name == "statustitletext" || name.starts_with("shoptypetext_") ||
        (name.starts_with("skills") && name.ends_with("titletext")));
    text(label.glyphs, x, y, color, label.cells, center);
}
void MenuCanvas::esper_title(const MenuName& name, int x, int y, unsigned color) {
    text(name.glyphs, x, y, color, assets_.translated ? 10 : name.cells);
}
void MenuCanvas::shop_item(const MenuName& name, int x, int y, unsigned price) {
    // The price is right-aligned in five cells. Leave a blank before its first
    // digit and lend any remaining leading spaces to the name.
    const unsigned cells = price >= 10000 ? 12 : price >= 1000 ? 13 : price >= 100 ? 14 : 15;
    text(name.glyphs, x, y, 0, assets_.translated ? cells : name.cells);
}
void MenuCanvas::shop_options(const std::array<int, 3>& cursors, int y_offset) {
    if (!assets_.translated) {
        caption("shopoptionstext", 0, 0, y_offset);
        return;
    }
    // pixel_menu_ids joins the three translated commands with two spaces.
    // Proportional spaces cannot position the labels relative to the hands.
    const auto& label = assets_.captions.at("shopoptionstext");
    ByteView words = label.glyphs;
    constexpr std::array<std::uint8_t, 2> separator{0xff, 0xff};
    const auto& window = assets_.windows.at("shopselloptionswindow");
    const int edge = (window.column + 1 + window.interior_columns) * 8;
    for (std::size_t i = 0; i < cursors.size(); ++i) {
        const auto split = std::ranges::search(words, separator);
        const int left = cursors[i] + 16;
        const int right = i + 1 == cursors.size() ? edge : cursors[i + 1];
        text(words.first(static_cast<std::size_t>(split.begin() - words.begin())),
             left, label.row * 8 - 1 + y_offset, 0, static_cast<unsigned>(right - left) / 8);
        words = words.subspan(static_cast<std::size_t>(split.end() - words.begin()));
    }
}
void MenuCanvas::controller_label(unsigned pad, unsigned member, int dx, int dy, unsigned color) {
    caption("char" + std::to_string(member) + "ctrl" + std::to_string(pad) + "text", color, dx, dy);
}
void MenuCanvas::party_prompt(ByteView words, int y) {
    const auto& box = assets_.windows.at("partymsgwindow");
    const int x = (box.column + 1) * 8;
    const auto cells = box.interior_columns;
    if (const auto split = menu_word_break(words, cells, assets_.shared.sidebar_font)) {
        const int top = (box.row + 1) * 8 - 1;
        text(words.first(split), x, top - 1, 0, cells, true);
        text(words.subspan(split + 1), x, top + 9, 0, cells, true);
    } else {
        text(words, x, y - 2, 0, cells, true);
    }
}
void MenuCanvas::party_message(std::string_view name, unsigned count, int digit_x, int y, int scroll) {
    const auto& label = assets_.captions.at(std::string{name});
    if (!assets_.translated) {
        caption(name, 0, 0, scroll);
        if (count) number(count, 1, digit_x, y);
        return;
    }
    // C3/7562 updates a cell in a fixed-width message. Fill its blank before
    // measuring and centering proportional text, including fallback prompts.
    auto words = label.glyphs;
    if (count) {
        const auto cell = digit_x / 8 - label.column;
        words.at(static_cast<std::size_t>(cell)) = menu_number(count, 1, 1).front();
    }
    while (!words.empty() && words.back() == 0xff) words.pop_back();
    party_prompt(words, y);
}
void MenuCanvas::speed_number(std::uint32_t value, unsigned digits, int x, int y, unsigned color) {
    // The translated scale fits between the two legends. Keep the original
    // positions supplied by each row for the unmodified layout.
    if (assets_.translated)
        x = 143 + (static_cast<int>(value) - 1) * 12;
    number(value, digits, x, y, color);
}
void MenuCanvas::number(std::uint32_t value, unsigned digits, int x, int y, unsigned color) {
    text(menu_number(value, digits, digits), x, y, color);
}
void MenuCanvas::target_item_name(const MenuName& name, int x, int y) {
    if (!assets_.translated) {
        text(name, x, y, FF6_ROM_VALUE_ITEM_TARGET_DEFAULT_PALETTE_0);
        return;
    }
    const auto& box = assets_.windows.at("itemtargetitemnamewindow");
    const int left = (box.column + 1) * 8;
    const auto line = [&](ByteView words, int top) {
        text(words, left, top, 0, box.interior_columns, true);
    };
    ByteView words = name.glyphs;
    while (!words.empty() && words.front() == 0xff) words = words.subspan(1);
    if (const auto split = menu_word_break(words, box.interior_columns, assets_.shared.sidebar_font)) {
        line(words.first(split), y - 6);
        line(words.subspan(split + 1), y + 3);
    } else {
        line(words, y);
    }
}
void MenuCanvas::inventory_name(ItemId item, int x, int y, unsigned color, unsigned extra_cells) {
    // LoadListItemName (C3/80B9) appends a colon after the thirteen-cell name,
    // including its icon and padding. Quantities belong to the caller.
    const auto& name = assets_.item_names.at(item);
    text(name.glyphs, x, y, color, name.cells + extra_cells);
    glyph(FF6_ROM_VALUE_CANVAS_INVENTORY_SEPARATOR_0, x + (13 + static_cast<int>(extra_cells)) * 8, y, color);
}
void MenuCanvas::image(std::span<const Tile> tiles, unsigned columns,
                       const std::array<Rgb555, 16>& colors, int x, int y) {
    if (!columns || tiles.size() % columns)
        throw std::invalid_argument("Invalid menu image");
    RasterSprite sprite;
    sprite.x = x;
    sprite.y = y;
    sprite.width = static_cast<std::uint16_t>(columns * 8);
    sprite.height = static_cast<std::uint16_t>(tiles.size() / columns * 8);
    sprite.depth = 12 * 256;
    sprite.colors = colors;
    sprite.pixels.resize(sprite.width * sprite.height);
    for (unsigned i = 0; i < tiles.size(); ++i)
        for (unsigned py = 0; py < 8; ++py)
            for (unsigned px = 0; px < 8; ++px)
                sprite.pixels[(i / columns * 8 + py) * sprite.width + i % columns * 8 + px] =
                    tiles[i][py * 8 + px];
    // The cursor/portrait object plane precedes text when they overlap.
    scene_.objects->sprites.insert(scene_.objects->sprites.begin(), std::move(sprite));
}
void MenuCanvas::description(std::string_view text, int x, int y, unsigned revealed) {
    const auto last = y == 17 ? 20U : y == 43 ? 24U : 28U;
    description(wrap_description(assets_, text, last), x, y, revealed);
}
void MenuCanvas::relic_description(ByteView text, int x, int y, unsigned revealed) {
    if (!assets_.translated || text.empty()) {
        description(text, x, y, revealed);
        return;
    }
    // Inventory line breaks reserve space for a quantity on the last row.
    // The relic panel instead needs a portrait gutter on every row. Each
    // generated break replaced exactly one space, so reveal indices survive.
    constexpr unsigned columns = 22;
    Bytes words(text.begin(), text.end());
    std::ranges::replace(words, 1, 0xff);
    draw_description(wrap_words(assets_, std::move(words), columns, columns), x, y,
                     revealed, columns);
}
void MenuCanvas::description(ByteView text, int x, int y, unsigned revealed) {
    draw_description(text, x, y, revealed, 28);
}
void MenuCanvas::draw_description(ByteView text, int x, int y, unsigned revealed, unsigned columns) {
    // Both optional dictionaries can generate three rows. The native
    // two-row raster only has one line offset and would overwrite row two.
    if (std::ranges::count(text, 1) == 2) {
        for (int row = 0; row < 3 && revealed; ++row) {
            const auto end = std::ranges::find(text, 1);
            const auto count = static_cast<unsigned>(end - text.begin());
            if (!count) break;
            const auto cells = row < 2 ? columns : y == 17 ? 20U : y == 43 ? 24U : columns;
            // The skills title inset starts at y=32. Finish the second
            // full-width row above it and reserve space on the final line.
            const int top = y == 17 ? 15 : y;
            // Measure the final row once and reveal whole letters, never a
            // fraction of the window or a differently fitted prefix.
            this->text(text.first(count), x, top + row * 9, 0, cells, false, revealed);
            if (revealed <= count) break;
            if (end == text.end()) break;
            text = text.subspan(count + 1);
            revealed -= count + 1;
        }
        return;
    }
    RasterSprite sprite;
    sprite.x = x;
    sprite.y = y;
    sprite.width = 224;
    sprite.height = 28;
    sprite.depth = 11 * 256;
    sprite.colors[1] = font_color_;
    sprite.colors[2] = 0;
    sprite.pixels.resize(224 * 28);
    unsigned column = 0, line = 0, visited = 0;
    for (auto letter : text) {
        if (visited++ >= revealed)
            break;
        if (letter == 1) {
            column = 0;
            line = 16;
            continue;
        }
        if (letter < 128 || line > 16)
            throw std::invalid_argument("Invalid description layout");
        const auto& glyph = assets_.large_font.at(letter - 128);
        for (unsigned row = 0; row < 11; ++row)
            for (unsigned pixel = 0; pixel < 12; ++pixel)
                if (column + pixel < 224 && (glyph[row] & (1U << (11U - pixel)))) {
                    sprite.pixels[(line + row) * 224 + column + pixel] = 1;
                    if (column + pixel + 1 < 224 &&
                        !sprite.pixels[(line + row + 1) * 224 + column + pixel + 1])
                        sprite.pixels[(line + row + 1) * 224 + column + pixel + 1] = 2;
                }
        column += assets_.widths.at(letter - 96);
    }
    TileLayer layer;
    layer.columns = 28;
    layer.rows = 4;
    layer.wrap_x = layer.wrap_y = false;
    layer.palettes.push_back(sprite.colors);
    for (unsigned tile_y = 0; tile_y < 4; ++tile_y)
        for (unsigned tile_x = 0; tile_x < 28; ++tile_x) {
            Tile tile{};
            for (unsigned py = 0; py < 8 && tile_y * 8 + py < 28; ++py)
                for (unsigned px = 0; px < 8; ++px)
                    tile[py * 8 + px] = sprite.pixels[(tile_y * 8 + py) * 224 + tile_x * 8 + px];
            layer.cells.push_back({static_cast<std::uint32_t>(layer.tiles.size()), 0, 11 * 256});
            layer.tiles.push_back(tile);
        }
    layer.lines.resize(224);
    for (auto& line : layer.lines) {
        line.offset_x = -x;
        line.offset_y = -y;
    }
    scene_.layers.push_back(std::move(layer));
}
void MenuCanvas::cursor(int x, int y) {
    image(assets_.shared.cursor_tiles, 2, assets_.shared.cursor_colors, x, y);
}
void MenuCanvas::page_arrow(bool up, int x, int y) {
    // C3/39DD and C3/B45C..B465 specify the top-left tile of a large
    // object. As for the hand, the lower two tiles are one sheet row down.
    constexpr std::size_t first = FF6_ROM_VALUE_CANVAS_PAGE_ARROW_TILE_0;
    if (assets_.sprites.size() < first + 18)
        throw std::invalid_argument("Incomplete page arrow");
    const auto sheet = std::span<const Tile>{assets_.sprites}.subspan(first);
    const std::array arrow{sheet[0], sheet[1], sheet[16], sheet[17]};
    image(arrow, 2, assets_.shared.cursor_colors, x, y);
    scene_.objects->sprites.front().flip_y = up;
}
void MenuCanvas::scroll_indicator(unsigned position, unsigned maximum, unsigned rate, int x, int y,
                                  unsigned ticks) {
    if (!maximum)
        return;
    if (position > maximum || maximum > advance_inventory_slots || rate > 65535)
        throw std::invalid_argument("Invalid menu scroll indicator");
    // ScrollArrowTask uses an eight-fractional-bit visual position and a
    // 16-frame light/dark pulse. Its fixed-point rate is part of each layout.
    y += static_cast<int>((position * rate) >> 8);
    const bool lit = (ticks / FF6_ROM_VALUE_CANVAS_SCROLL_PERIOD_0) % 2 != 0;
    for (unsigned half = 0; half < 2; ++half) {
        const bool available = half ? position < maximum : position != 0;
        const unsigned tile = lit && available ? FF6_ROM_VALUE_CANVAS_SCROLL_FRAMES_0
                                               : FF6_ROM_VALUE_CANVAS_SCROLL_FRAMES_1;
        image(std::span<const Tile>{assets_.sprites}.subspan(tile, 1), 1,
              assets_.shared.cursor_colors, x,
              y + static_cast<int>(half) * int{FF6_ROM_VALUE_CANVAS_SCROLL_FRAMES_2});
        scene_.objects->sprites.front().flip_y = half != 0;
    }
}
void MenuCanvas::portrait(std::uint8_t id, int x, int y) {
    if (id >= 27)
        throw std::invalid_argument("Invalid menu portrait");
    const auto& shared = assets_.shared;
    std::array<Tile, 25> tiles;
    for (unsigned i = 0; i < 25; ++i)
        tiles[i] =
            shared.portraits.at(shared.portrait_graphics[id] * 25 + shared.portrait_order[i]);
    image(tiles, 5, shared.portrait_colors[shared.portrait_palettes[id]], x, y);
    scene_.objects->sprites.front().depth = 7 * 256;
}
RasterScene MenuCanvas::finish() {
    return std::move(scene_);
}
} // namespace ff6
