#include "ff6/event_timer.hpp"
#include "rom-materials/field_timer_priority.macros.inc"
#include "rom-materials/field_viewport_bounds.macros.inc"
#include "rom-materials/field_timer_position.macros.inc"

namespace ff6 {
EventTimerGraphics load_event_timer_graphics(const ContentPack& pack) {
    const auto font = decode_tiles(pack.get("menu_graphics_small_font_2bpp"), 2);
    EventTimerGraphics result;
    for (unsigned i = 0; i < 10; ++i)
        result.glyphs[i] = font.at(0xb4 + i);
    result.glyphs[10] = font.at(0xc1);
    return result;
}
void draw_field_event_timer(RasterScene& scene, const EventTimerGraphics& graphics,
                            std::uint16_t frames, const std::array<Rgb555, 16>& colors) {
    // DrawTimer selects the coordinates and sprite priority. Native depth
    // ranks preserve relative layer ordering; the 2bpp plane conversion is fixed.
    RasterSprite sprite;
    sprite.x = FF6_ROM_VALUE_FIELD_TIMER_POSITION_0; sprite.y = FF6_ROM_VALUE_FIELD_TIMER_POSITION_1 + 1;
    sprite.width = 40; sprite.height = 8;
    constexpr auto priority = FF6_ROM_VALUE_FIELD_TIMER_PRIORITY_0;
    sprite.depth = priority == 0 ? 2 : priority * 3;
    sprite.colors = colors;
    sprite.pixels.resize(320);
    const auto digits = event_timer_digits(frames);
    for (unsigned column = 0; column < digits.size(); ++column)
        for (unsigned y = 0; y < 8; ++y)
            for (unsigned x = 0; x < 8; ++x) {
                const auto pixel = graphics.glyphs[digits[column]][y * 8 + x];
                sprite.pixels[y * 40 + column * 8 + x] = pixel ^ ((pixel >> 1U) & 1U);
            }
    if (!scene.objects) {
        scene.objects.emplace();
        scene.objects->clip_operand = false;
        scene.objects->lines.resize(scene.height);
        for (unsigned y = 0; y < scene.height; ++y) {
            auto& line = scene.objects->lines[y];
            line.left = FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_0;
            line.right = FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_1 + 1;
            line.enabled = y >= FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_3 && y < FF6_ROM_VALUE_FIELD_VIEWPORT_BOUNDS_2;
        }
    }
    scene.objects->sprites.insert(scene.objects->sprites.begin(), std::move(sprite));
}
} // namespace ff6
