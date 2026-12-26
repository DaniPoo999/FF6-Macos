#include "ff6/battle_scene.hpp"
#include "rom-materials/battlefield_wave_banks.macros.inc"
#include "rom-materials/battlefield_wave_phase_terms.macros.inc"
#include "ff6/battle_character_motion.hpp"
#include <algorithm>
#include <stdexcept>

namespace ff6 {
namespace {
// C1/03E2 chooses a different scrolling region for these three stages.
// The train roof, cart and dream floor use the fixed lower strip. Running
// on the tracks uses the ordinary full-height scroll.
unsigned moving_rows(std::uint8_t background) {
    switch (background) {
    case 15: case 44: return 87;
    case 46: return 80;
    default: return 151;
    }
}
} // namespace
void cycle_battle_terrain_colors(TileLayer& layer, std::uint8_t background, std::uint16_t clock) {
    // UpdateBattleBG starts from the current source palettes every frame.
    // Never cycle the retained colors in place or touch color zero.
    const auto cycle = [&](unsigned bank, unsigned first, unsigned count, unsigned step) {
        auto start = layer.palettes[bank].begin() + first;
        std::rotate(start, start + step % count, start + count);
    };
    switch (background) {
    case 13: // Two independent river ramps run backwards.
        cycle(0, 1, 4, 3U - (clock / 8U) % 4U);
        cycle(0, 5, 4, 3U - (clock / 8U) % 4U);
        break;
    case 31: cycle(0, 1, 8, clock / 4U); break;
    case 46:
        cycle(0, 1, 8, clock / 8U);
        cycle(2, 1, 8, clock / 8U);
        break;
    }
}
void initialize_battle_background_motion(const ContentPack& pack, BattleBackground& background) {
    if (background.identity == 44) {
        const auto heights = pack.get("battle_train_bounce");
        if (heights.size() != 256 * 64) throw std::invalid_argument("Invalid train bounce data");
        background.train_bounce.assign(heights.begin(), heights.end());
    }
    if (!background.definition.wave) return;
    const auto data = pack.get("data_c2fc6d_btlgfx_lookup_tables");
    if (data.size() != 768) throw std::invalid_argument("Invalid battle wave arithmetic table");
    std::array<std::uint16_t, 256> sine;
    for (unsigned i = 0; i < sine.size(); ++i) sine[i] = read16(data, i * 2);
    // InitSineBuf banks contain word samples and advance amplitude by two.
    // Selected bank offsets and the initial/step phases come from the ROM.
    const std::uint16_t amplitude = background.identity == 46
        ? FF6_ROM_VALUE_BATTLEFIELD_WAVE_BANKS_0 / 32U : FF6_ROM_VALUE_BATTLEFIELD_WAVE_BANKS_1 / 32U;
    for (unsigned i = 0; i < background.wave_samples.size(); ++i)
        background.wave_samples[i] = static_cast<std::int16_t>(
            battle_sine16(sine, wrap8(FF6_ROM_VALUE_BATTLEFIELD_WAVE_PHASE_TERMS_0 / 2U +
                                    i * (FF6_ROM_VALUE_BATTLEFIELD_WAVE_PHASE_TERMS_1 / 2U)), amplitude) - 2);
}
void advance_battle_background_motion(BattleBackgroundMotion& motion, const BattleBackground& background,
                                      std::uint8_t& graphics_index) {
    // UpdateBattleBG runs outside the active-battle pause gate. Scroll values
    // wrap at sixteen bits; the renderer handles the source plane's period.
    switch (background.identity) {
    case 7: case 31: motion.y = wrap16(std::uint32_t{motion.y} + 6U); break;
    case 15: case 33: motion.x = wrap16(std::uint32_t{motion.x} + 65532U); break;
    case 44: {
        motion.x = wrap16(std::uint32_t{motion.x} + 65528U);
        const unsigned band = 255U - (motion.x >> 8U);
        const unsigned heights = background.train_bounce.at(unsigned{graphics_index} * 64 + band / 4);
        motion.y = wrap16(65536U - ((heights >> (2 * (band % 4))) & 3U));
        graphics_index = wrap8(unsigned{graphics_index} + 1U);
        break;
    }
    default: break;
    }
}
RasterScene make_battle_scene_layers(const BattleBackground& background,
                                     const BattleReadoutAssets& readout_assets,
                                     const BattleReadoutView& readout, BattleBackgroundView viewport,
                                     std::uint16_t clock, BattleBackgroundMotion motion) {
    if (viewport.width != 256 || viewport.height != (FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_0 + FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_1))
        throw std::invalid_argument("Closed battle scene requires the battlefield viewport");
    RasterScene scene;
    scene.intensity.assign(224, 15);
    auto layer = make_battle_background_plane(background, viewport);
    const auto moving = moving_rows(background.identity);
    layer.adaptive_battle_ground=background.identity;
    layer.lines.resize(224);
    for (unsigned y = viewport.height; y < 224; ++y)
        layer.lines[y].enabled = false;
    // InitBattleGfx supplies inclusive endpoints; native clips use an exclusive end.
    for (unsigned y = 0; y < viewport.height; ++y) {
        if (y < moving && background.definition.wave) {
            // The authored heat/dream waves repeat every 32 rows and advance
            // once per four presentation frames. They replace base scroll.
            const auto phase = (clock / 4U + y) & 31U;
            const auto displacement = background.wave_samples[phase];
            const int delta = background.wave_samples[(phase + 1U) & 31U] - displacement;
            // Keep each authored crest. The stopped action clock also
            // freezes the in-between positions during a pause.
            const auto fraction = static_cast<std::int16_t>(delta * (clock % 4) * 64);
            auto& line = layer.lines[y];
            line.offset_y = displacement + 1;
            line.battle_scroll.y = fraction;
            if (background.identity != 46 && background.identity != 55) {
                line.offset_x = displacement;
                line.battle_scroll.x = fraction;
            }
        }
        if (y < moving) {
            layer.lines[y].offset_x += signed16(motion.x);
            layer.lines[y].offset_y += signed16(motion.y);
        }
        // InitBattleGfx/HDMA7Tbl leave the first four display rows disabled.
        layer.lines[y].enabled = y >= FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_0;
        layer.lines[y].left = FF6_ROM_VALUE_BATTLEFIELD_HORIZONTAL_WINDOW_0;
        layer.lines[y].right = FF6_ROM_VALUE_BATTLEFIELD_HORIZONTAL_WINDOW_1 + 1;
    }
    scene.layers.push_back(std::move(layer));
    auto menu = make_battle_readout_layers(readout_assets, readout);
    scene.layers.push_back(std::move(menu.windows));
    scene.layers.push_back(std::move(menu.text));
    scene.objects.emplace();
    scene.objects->lines.resize(224);
    for (unsigned y = 0; y < 224; ++y) {
        auto& line = scene.objects->lines[y];
        line.enabled = y >= FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_0 && y < (FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_0 + FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_1);
        line.left = FF6_ROM_VALUE_BATTLEFIELD_HORIZONTAL_WINDOW_0;
        line.right = FF6_ROM_VALUE_BATTLEFIELD_HORIZONTAL_WINDOW_1 + 1;
    }
    return scene;
}
RasterScene compose_battle_scene(const BattleBackground& background,
                                 const BattleReadoutAssets& readout_assets,
                                 const BattleReadoutView& readout,
                                 std::span<const RasterSprite> pieces,
                                 BattleBackgroundView viewport, std::uint16_t clock,
                                 std::optional<std::uint16_t> timer, BattleBackgroundMotion motion) {
    auto scene = make_battle_scene_layers(background, readout_assets, readout, viewport, clock, motion);
    cycle_battle_terrain_colors(scene.layers.front(), background.identity, clock);
    if (timer) draw_battle_event_timer(scene.layers.back(), *timer);
    scene.objects->sprites.assign(pieces.begin(), pieces.end());
    return scene;
}
} // namespace ff6
