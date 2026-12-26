#pragma once
#include "ff6/battle_character_presentation.hpp"
#include "ff6/battle_readout.hpp"
#include "rom-materials/final_battle_viewport.macros.inc"
#include "rom-materials/battlefield_horizontal_window.macros.inc"
#include <algorithm>

namespace ff6 {
// Keep the full excursion and timing of the 16-step shake. Ease only
// intermediate taps toward their neighbours, by at most a quarter pixel.
// The vertical path reads its own 16-byte window starting one byte later.
inline std::int16_t battle_shake_fraction(std::span<const std::uint8_t, 16> samples,
                                           unsigned phase) {
    const auto [low, high] = std::ranges::minmax(samples);
    const int value = samples[phase & 15U];
    if (value == low || value == high) return 0;
    const int bend = samples[(phase + 15U) & 15U] + samples[(phase + 1U) & 15U] - 2 * value;
    return static_cast<std::int16_t>(std::clamp(bend, -2, 2) * 32);
}
void initialize_battle_background_motion(const ContentPack& pack, BattleBackground& background);
// Background scrolling continues during Start pause; actor/palette clocks do not.
struct BattleBackgroundMotion {
    std::uint16_t x = 0, y = 0;
};
void advance_battle_background_motion(BattleBackgroundMotion&, const BattleBackground&,
                                      std::uint8_t& graphics_index);
// Effects can replace the source terrain colors. For those scenes, build
// layers first, compose effects, then cycle the final terrain palette once.
RasterScene make_battle_scene_layers(const BattleBackground& background,
                                     const BattleReadoutAssets& readout_assets,
                                     const BattleReadoutView& readout, BattleBackgroundView viewport,
                                     std::uint16_t clock, BattleBackgroundMotion motion);
void cycle_battle_terrain_colors(TileLayer& layer, std::uint8_t background, std::uint16_t clock);
// Canonical closed-menu battlefield composition. Callers supply native pieces,
// never device registers, sprite descriptors, or transfer programs.
RasterScene compose_battle_scene(const BattleBackground& background,
                                 const BattleReadoutAssets& readout_assets,
                                 const BattleReadoutView& readout,
                                 std::span<const RasterSprite> pieces,
                                 BattleBackgroundView viewport = {0, 1, 256, (FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_0 + FF6_ROM_VALUE_FINAL_BATTLE_VIEWPORT_1)},
                                 std::uint16_t clock = 0,
                                 std::optional<std::uint16_t> timer = {},
                                 BattleBackgroundMotion motion = {});
struct BattleSceneAppearance {
    std::uint8_t background = 0;
    MenuWindowAppearance window;
    Rgb555 font_color = 32767;
    bool green_soldier_disguise = false;
};
} // namespace ff6
