#pragma once
#include "ff6/main_menu.hpp"
#include <map>
#include <string>
#include <vector>

namespace ff6 {
struct MenuCaption {
    std::uint8_t column = 0, row = 0, page = 0;
    Bytes glyphs;
    bool body = false;
    std::size_t cells = 0;
};
struct MenuName {
    Bytes glyphs;
    std::size_t cells = 0;
};
// Inventory and Sell share the same name, colon, count and category row.
// The translated list uses the gap before the category for two extra cells.
struct StockColumns {
    unsigned extra_cells;
    int quantity, category;
};
constexpr StockColumns stock_columns(bool translated, int quantity, int category) {
    return translated ? StockColumns{2, quantity + 16, category + 4}
                      : StockColumns{0, quantity, category};
}

struct MenuLayoutAssets {
    MainMenuAssets shared;
    std::map<std::string, MenuCaption, std::less<>> captions;
    std::map<std::string, MenuWindowPlacement, std::less<>> windows;
    std::map<std::string, Bytes, std::less<>> data;
    std::array<std::array<std::uint8_t, 10>, 8> blitz_inputs{};
    std::array<MenuName, item_count> item_names;
    std::array<Bytes, 17> item_symbols;
    std::array<Bytes, item_count> item_descriptions;
    std::vector<MenuName> rare_names = std::vector<MenuName>(20);
    std::vector<Bytes> rare_descriptions = std::vector<Bytes>(20);
    std::array<MenuName, 256> attack_names;
    std::array<Bytes, 54> magic_descriptions;
    std::array<MenuName, 32> command_names;
    std::array<MenuName, 31> esper_names;
    std::array<Bytes, 27> esper_descriptions;
    std::array<MenuName, 8> bushido_names, dance_names;
    std::array<Bytes, 8> blitz_descriptions, bushido_descriptions, dance_descriptions;
    std::array<Bytes, 24> lore_descriptions;
    std::array<MenuName, 17> esper_bonus_names;
    std::array<Bytes, 17> esper_bonus_descriptions;
    std::array<MenuName, 384> monster_names;
    std::vector<Glyph> large_font;
    Bytes widths;
    std::vector<Tile> sprites;
    std::array<Rgb555, 16> status_colors{};
    std::array<Bytes, 3> party_prompts;
    bool translated = false;
};
MenuLayoutAssets load_menu_layouts(const ContentPack& pack);
// Space nearest the midpoint of a two-line caption, or zero to keep one line.
std::size_t menu_word_break(ByteView glyphs, std::size_t cells, std::span<const Tile> font = {});
// Menu text is a native positioned graphic, independent of tilemap pages and
// video transfers. Callers supply recovered visible geometry for each screen.
class MenuCanvas {
  public:
    MenuCanvas(const MenuLayoutAssets& assets, const MenuWindowAppearance& appearance,
               Rgb555 font_color, std::uint8_t intensity = 15);
    void windows(std::initializer_list<std::string_view> names);
    void windows(std::span<const std::string_view> names);
    // Extra menus share the same proportional layout with either localization.
    void label(ByteView glyphs, int x, int y, unsigned color, std::size_t cells, bool center = false);
    void caption(std::string_view name, unsigned color = 0, int x_offset = 0, int y_offset = 0);
    void text(ByteView glyphs, int x, int y, unsigned color = 0, std::size_t cells = 0);
    void text(ByteView glyphs, int x, int y, unsigned color, std::size_t cells,
              bool center, unsigned revealed = 256);
    void text(const MenuCaption& label, int x, int y, unsigned color = 0) {
        text(label.glyphs, x, y, color, label.cells);
    }
    void text(const MenuName& name, int x, int y, unsigned color = 0) {
        text(name.glyphs, x, y, color, name.cells);
    }
    void esper_title(const MenuName& name, int x, int y, unsigned color = 0);
    void shop_item(const MenuName& name, int x, int y, unsigned price);
    void shop_options(const std::array<int, 3>& cursors, int y_offset);
    void controller_label(unsigned pad, unsigned member, int dx, int dy, unsigned color);
    void party_prompt(ByteView words, int y);
    void party_message(std::string_view name, unsigned count, int digit_x, int y, int scroll);
    void speed_number(std::uint32_t value, unsigned digits, int x, int y, unsigned color);
    void number(std::uint32_t value, unsigned digits, int x, int y, unsigned color = 0);
    void inventory_name(ItemId item, int x, int y, unsigned color = 0, unsigned extra_cells = 0);
    void target_item_name(const MenuName& name, int x, int y);
    void relic_description(ByteView glyphs, int x, int y, unsigned revealed);
    void description(ByteView glyphs, int x, int y, unsigned revealed = 256);
    void description(std::string_view text, int x, int y, unsigned revealed = 256);
    void cursor(int x, int y);
    void page_arrow(bool up, int x, int y);
    void scroll_indicator(unsigned position, unsigned maximum, unsigned rate, int x, int y,
                          unsigned ticks);
    void portrait(std::uint8_t identity, int x, int y);
    void rectangle(MenuWindowPlacement placement);
    void glyph(std::uint8_t code, int x, int y, unsigned color = 0, bool flip_x = false,
               bool flip_y = false);
    void color_bar(unsigned amount, int x, int y);
    void elements(std::uint8_t mask, int x, int y);
    void status(std::uint8_t conditions, std::uint8_t persistent, int x, int y);
    void swatch(Rgb555 color, int x, int y);
    void actor(std::span<const Tile> tiles, const std::array<Rgb555, 16>& colors, int x, int y) {
        image(tiles, 2, colors, x, y);
        // Menu actors use the priority below foreground text. Cursor and
        // portrait images retain their separate foreground ownership.
        scene_.objects->sprites.front().depth = 10 * 256;
    }
    RasterScene finish();

  private:
    void draw_text(ByteView glyphs, int x, int y, unsigned color, std::size_t cells,
                   bool center, unsigned revealed, bool proportional);
    const MenuLayoutAssets& assets_;
    MenuWindowAppearance appearance_;
    Rgb555 font_color_;
    RasterScene scene_;
    void draw_description(ByteView glyphs, int x, int y, unsigned revealed, unsigned columns);
    void image(std::span<const Tile> tiles, unsigned columns, const std::array<Rgb555, 16>& colors,
               int x, int y);
};
} // namespace ff6
