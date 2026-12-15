#include "ff6/advance_bestiary.hpp"
#include "ff6/advance_catalog.hpp"
#include "ff6/advance_graphics.hpp"
#include "ff6/advance_monsters.hpp"
#include "ff6/advance_tiers.hpp"
#include "ff6/battle_monster_graphics.hpp"
#include "ff6/battle_stats.hpp"
#include "ff6/battle_status.hpp"
#include "ff6/fit_text.hpp"
#include <algorithm>

namespace ff6 {
namespace {
constexpr std::size_t visible = 10;
constexpr std::uint16_t first_caption = 0x9a5, last_caption = 0x9d3;

Bytes caption(const ContentPack& pack, std::uint16_t id) {
    auto text = advance_caption(pack, id);
    while (text.starts_with(' '))
        text.remove_prefix(1);
    return small_menu_text(text);
}

} // namespace

// Advance 0811CA2C..0811CAA4 totals grouped records before the display
// limit. Saved counts retain their original fifteen-bit range.
unsigned advance_bestiary_count(const AdvanceEntry& entry, const AdvanceProgress& progress) {
    unsigned count = progress.bestiary_defeats.at(entry.identity);
    if (entry.alternate)
        count += progress.bestiary_defeats.at(*entry.alternate);
    return std::min(count, 999U);
}

namespace {
// The train's property points to an empty tile. As in battle, the separate
// assembly template supplies a 16 by 14 tile image.
MonsterGraphic train_portrait(const ContentPack& pack) {
    const auto source = load_battle_train_graphics(pack);
    MonsterGraphic image;
    image.colors = source.colors;
    image.dimensions = {16, 14, 0};
    image.stencil_extent = 16;
    std::fill_n(image.stencil.begin(), 14, 0xffff);
    image.packed_tiles.assign(source.tiles.begin(), source.tiles.begin() + 16 * 14);
    return image;
}

// Use the occupied stencil rather than scaling a big monster down to the
// size of an actor. Window and text keep their own palette and priority.
void portrait(RasterScene& scene, const MonsterGraphic& graphic) {
    TileLayer layer;
    layer.columns = graphic.dimensions.width;
    layer.rows = graphic.dimensions.height;
    layer.wrap_x = layer.wrap_y = false;
    layer.palettes.push_back(graphic.colors);
    layer.tiles.emplace_back();
    layer.tiles.insert(layer.tiles.end(), graphic.packed_tiles.begin(), graphic.packed_tiles.end());
    unsigned left = layer.columns;
    std::uint32_t tile = 0;
    for (unsigned y = 0; y < layer.rows; ++y)
        for (unsigned x = 0; x < layer.columns; ++x) {
            const bool occupied = (graphic.stencil[y] & (0x8000U >> x)) != 0;
            if (occupied)
                left = std::min(left, x);
            layer.cells.push_back({occupied ? ++tile : 0U, 0, 8 * 256});
        }
    layer.lines.resize(scene.height);
    for (auto& line : layer.lines) {
        line.offset_x = 4 * (int(layer.columns) + int(left)) - 76;
        line.offset_y = 4 * int(layer.rows) - 104;
    }
    scene.layers.push_back(std::move(layer));
}
} // namespace

struct AdvanceBestiary::Assets {
    AdvanceCatalog entries;
    MenuLayoutAssets layouts;
    MonsterStatsData stats;
    std::optional<AdvanceMonsters> extra;
    std::array<std::optional<MonsterGraphic>, 423> graphics;
    std::shared_ptr<const AdvanceTierPortraits> tiers;
    Bytes title;
    std::array<Bytes, last_caption - first_caption + 1> captions;
    ByteView label(unsigned id) const { return captions.at(id - first_caption); }

    explicit Assets(const ContentPack& pack)
        : entries(decode_advance_catalog(pack.get(advance_book_resource), AdvanceFeature::bestiary,
                                        has_advance_feature(pack, AdvanceFeature::adventures))),
          layouts(load_menu_layouts(pack)), stats(load_monster_stats(pack)),
          tiers(std::make_shared<AdvanceTierPortraits>(pack)), title(caption(pack, 0xe2)) {
        if (has_advance_feature(pack, AdvanceFeature::adventures)) {
            extra = decode_advance_monsters(pack.get(advance_monsters_resource));
            auto art = decode_advance_graphics(pack.get(advance_graphics_resource));
            for (std::size_t i = 0; i < art.monsters.size(); ++i)
                graphics.at(AdvanceMonsters::first + i) = std::move(art.monsters[i]);
        }
        for (std::uint16_t id = first_caption; id <= last_caption; ++id)
            captions[id - first_caption] = caption(pack, id);
        for (const auto& entry : entries) {
            const auto id = entry.identity;
            // The final tiers use a battle background, not the sprite table.
            // Likewise the SNES graphics after 383 are not Advance enemies.
            if (id == 262)
                graphics[id] = train_portrait(pack);
            else if (id < AdvanceMonsters::first && (id < 343 || id > 351))
                graphics[id] = load_battle_monster_graphic(pack, id);
        }
    }

    Bytes name(const AdvanceEntry& entry) const {
        // Follow the active battle translation for existing enemies. Advance
        // supplies names only for additions with no SNES localization key.
        if (entry.identity < layouts.monster_names.size())
            return layouts.monster_names[entry.identity].glyphs;
        return small_menu_text(entry.text);
    }

    void list(MenuCanvas& c, const AdvanceProgress& progress, std::size_t cursor,
              std::size_t scroll) const {
        const auto unlocked = std::ranges::count_if(entries, [&](const auto& e) {
            return advance_bestiary_count(e, progress) != 0;
        });
        c.text(title, 16, 15, 3);
        c.number(static_cast<unsigned>(unlocked), 3, 92, 15);
        c.glyph(0xc0, 116, 15);
        c.number(static_cast<unsigned>(entries.size()), 3, 124, 15);
        c.text(label(0x9a5), 160, 15, 3, 10);
        c.rectangle({0, 1, 4, 28, 21});
        for (std::size_t pos = scroll; pos < scroll + visible; ++pos) {
            const auto& e = entries.at(pos);
            const auto count = advance_bestiary_count(e, progress);
            const int y = 46 + 16 * int(pos - scroll);
            c.text(menu_number(static_cast<unsigned>(pos + 1), 3, 3, true), 32, y, 3);
            if (count) {
                c.text(name(e), 64, y,
                       progress.bestiary_seen.test(e.identity) ? 0 : 4, 18);
                c.number(count, 3, 216, y);
            } else {
                c.text(label(0x9d1), 64, y, 1);
                c.text(label(0x9d3), 216, y, 1);
            }
        }
        c.cursor(14, 43 + 16 * int(cursor - scroll));
        if (scroll)
            c.page_arrow(true, 120, 32);
        if (scroll + visible < entries.size())
            c.page_arrow(false, 120, 198);
    }

    void properties(MenuCanvas& c, const MonsterStatsRecord& m) const {
        const std::array<unsigned, 11> values = {
            m.level, m.hp, m.mp, m.attack, m.defense, m.evade, m.magic_power,
            m.magic_defense, m.magic_evade, m.gil, m.experience};
        for (unsigned i = 0; i < values.size(); ++i) {
            const int y = 40 + int(i) * 12;
            const auto digits = (i == 1 || i == 2 || i >= 9) ? 5U : 3U;
            c.text(label(0x9a6 + i), 142, y, 3, 12 - digits);
            c.number(values[i], digits, 240 - int(digits) * 8, y);
        }
        c.rectangle({0, 1, 22, 28, 3});
        for (unsigned row = 0; row < 2; ++row) {
            const auto& items = row ? m.drop_items : m.steal_items;
            const int y = 184 + int(row) * 14;
            c.text(label(0x9b1 + row), 16, y, 3, 5);
            // Common slot followed by rare. An empty slot or a duplicate
            // should not obscure the sole possible item.
            const auto first = items[1] == 255 ? items[0] : items[1];
            const bool pair = items[0] != 255 && items[0] != first;
            if (first == 255)
                c.text(label(0x9c1), 64, y);
            else
                c.text(layouts.item_names[first].glyphs, 64, y, 0, pair ? 11 : 22);
            if (pair)
                c.text(layouts.item_names[items[0]].glyphs, 152, y, 0, 11);
        }
    }

    void attributes(MenuCanvas& c, const MonsterStatsRecord& m) const {
        c.text(label(0x9c2), 16, 43, 3);
        int x = 104;
        if (m.flags & 16U) {
            c.text(label(0x9c3), x, 43);
            x += 80;
        }
        if (m.flags & 128U)
            c.text(label(0x9c4), x, 43);
        else if (x == 104)
            c.text(label(0x9c1), x, 43);
        c.text(label(0x9b5), 16, 61, 3);
        const std::array masks{m.nullified, m.weak, m.absorbed};
        for (unsigned row = 0; row < masks.size(); ++row) {
            const int y = 79 + int(row) * 17;
            c.text(label(0x9b6 + row), 16, y, 0, 11);
            if (!masks[row])
                c.text(label(0x9c1), 112, y);
            // Native item descriptions stop at six symbols. The book has
            // room for all eight, in the same water-to-fire icon order.
            int next = 112;
            for (unsigned bit = 128; bit; bit >>= 1)
                if (masks[row] & bit) {
                    c.elements(static_cast<std::uint8_t>(bit), next, y - 4);
                    next += 16;
                }
        }
        c.rectangle({0, 1, 17, 28, 8});
        c.text(label(0x9c5), 16, 146, 3);
        using S = BattleStatus;
        constexpr std::array statuses{S::blind, S::poison, S::imp, S::petrify, S::dead, S::silence,
                                      S::berserk, S::confuse, S::sleep, S::slow, S::stop};
        for (unsigned i = 0; i < statuses.size(); ++i) {
            const bool immune = m.blocked_status & (1U << static_cast<unsigned>(statuses[i]));
            c.text(label(0x9c6 + i), 16 + int(i % 3) * 76, 159 + int(i / 3) * 13,
                   immune ? 0 : 1, 9);
        }
    }
};

AdvanceBestiary::AdvanceBestiary(const ContentPack& pack) : assets_(std::make_shared<Assets>(pack)) {}
ByteView AdvanceBestiary::title() const { return assets_->title; }

AdvanceBestiaryUpdate AdvanceBestiary::advance(Buttons press, Buttons repeat, AdvanceProgress& p) {
    if (held(press, Button::b)) {
        const bool close = page_ == Page::list;
        page_ = Page::list;
        return {close, MenuSound::cancel};
    }
    const auto& entries = assets_->entries;
    const auto was = cursor_;
    const bool next = held(repeat, Button::r), previous = held(repeat, Button::l);
    const bool down = held(repeat, Button::down), up = held(repeat, Button::up);
    const bool right = held(repeat, Button::right), left = held(repeat, Button::left);
    if (page_ == Page::list) {
        if (held(press, Button::a)) {
            const auto& e = entries.at(cursor_);
            if (!advance_bestiary_count(e, p))
                return {false, MenuSound::invalid};
            p.bestiary_seen.set(e.identity);
            page_ = Page::stats;
            return {false, MenuSound::select};
        }
        if (up || previous || left) {
            const auto step = up ? 1U : visible;
            cursor_ -= std::min(cursor_, step);
        } else if (down || next || right) {
            cursor_ = std::min(entries.size() - 1, cursor_ + (down ? 1U : visible));
        }
    } else if (held(press, Button::a) || left || right) {
        page_ = page_ == Page::stats ? Page::attributes : Page::stats;
        return {false, MenuSound::select};
    } else if (up || down || next || previous) {
        const auto step = up || previous ? entries.size() - 1 : 1;
        do {
            cursor_ = (cursor_ + step) % entries.size();
        } while (cursor_ != was && !advance_bestiary_count(entries[cursor_], p));
        if (cursor_ != was)
            p.bestiary_seen.set(entries[cursor_].identity);
    }
    if (was == cursor_)
        return {};
    if (cursor_ < scroll_)
        scroll_ = cursor_;
    if (cursor_ >= scroll_ + visible)
        scroll_ = cursor_ + 1 - visible;
    return {false, MenuSound::move};
}

RasterScene AdvanceBestiary::scene(const AdvanceProgress& p, const MenuWindowAppearance& appearance,
                                   Rgb555 color, std::uint8_t intensity) const {
    MenuCanvas c(assets_->layouts, appearance, color, intensity);
    c.rectangle({0, 1, 1, 28, 1});
    const auto& entry = assets_->entries.at(cursor_);
    const auto count = advance_bestiary_count(entry, p);
    if (page_ == Page::list || !count) {
        assets_->list(c, p, cursor_, scroll_);
        return c.finish();
    }
    c.text(menu_number(static_cast<unsigned>(cursor_ + 1), 3, 3, true), 16, 15, 3);
    // Long localized names can use the whole row up to the kill counter.
    const auto name = assets_->name(entry);
    c.text(name, 48, 15, 0, 19);
    if (assets_->layouts.translated
            ? small_width(assets_->layouts.shared.sidebar_font, name) <= 88
            : name.size() <= 11)
        c.text(assets_->label(0x9a5), 140, 15, 3, 9);
    else
        c.text(small_menu_text("x"), 208, 15, 3);
    c.number(count, 3, 216, 15);
    c.rectangle({0, 1, 4, 28, static_cast<std::uint8_t>(page_ == Page::stats ? 16 : 11)});
    const auto& monster = entry.identity < assets_->stats.monsters.size()
                              ? assets_->stats.monsters[entry.identity]
                              : assets_->extra.value().at(entry.identity);
    if (page_ == Page::attributes) {
        assets_->attributes(c, monster);
        return c.finish();
    }
    assets_->properties(c, monster);
    auto result = c.finish();
    if (entry.identity >= 343 && entry.identity <= 351)
        assets_->tiers->draw(result, entry.identity);
    else
        portrait(result, assets_->graphics.at(entry.identity).value());
    return result;
}
} // namespace ff6
