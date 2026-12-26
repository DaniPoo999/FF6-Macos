#include "ff6/battle_fade.hpp"
#include "rom-materials/battle_entry_fade_arithmetic.macros.inc"
#include <algorithm>
#include <stdexcept>
namespace ff6 {
namespace {
void validate(const BattleEntryFade& fade) {
    if (fade.brightness > 15 || fade.remaining > FF6_ROM_VALUE_BATTLE_ENTRY_FADE_ORIGIN_0 || (fade.remaining & 1U) != 0 ||
        std::ranges::any_of(fade.subtraction, [](auto c) { return c > 31; }))
        throw std::invalid_argument("Invalid battle entry fade state");
}
unsigned first_updated_row(const BattleEntryFade& fade, BattleEntryFadeView view) {
    // C1/0CBC prepares actors before C1/0B73 updates the reveal. Estimate
    // the visible boundary in half rows from the empty, walking and armored
    // display passes. This only selects colors, never the number of frames.
    const unsigned refreshes = std::min(view.characters, view.refreshed);
    // C1/04CA publishes one menu strip on each of the first eight
    // pictures. After that, the same sprite work meets the ramp earlier.
    const unsigned opening = fade.remaining > 76U - 2U * 8U ? 3U : 0U;
    // The rotating graphics slot changes the crossing by roughly a row.
    // Use the display phase, including slots without a party member.
    const unsigned rotation = (view.even_slot ? 3U : 0U) +
                              unsigned{view.active_slot && (!view.magitek || view.armor_image)};
    // A flash switches the sprites being prepared before the fade runs.
    // It has no attack image task of its own.
    using Monsters = BattleEntryFadeView::Monsters;
    // The transfer and effect estimates already include the display pass.
    const unsigned display = view.monsters == Monsters::animating ? 72U :
                             view.monsters == Monsters::loading ? 60U :
                             46U + opening + rotation + 11U * view.prepared_monsters;
    const unsigned refresh = view.magitek ? (view.armor_image ? 20U : 17U) : 22U;
    const unsigned actors = view.magitek ? 18U * view.characters :
                            15U * view.characters + unsigned{view.even_slot && view.characters != 0};
    const unsigned start = display + actors + refreshes * refresh + (view.armor_image ? 7U : 0U);
    // C2/B8C4 writes pairs from the opening outward. The display and the
    // upper edge meet while the ramp is still being updated. Once the
    // display has passed the opening, the whole upper ramp stays retained.
    if (start > 2U * fade.remaining)
        return 76;
    return (3U * start + fade.remaining + 3U) / 7U;
}
} // namespace
void advance_battle_entry_fade(BattleEntryFade& fade) {
    validate(fade);
    if (fade.complete())
        return;
    fade.brightness = static_cast<std::uint8_t>(std::min(15U, unsigned{fade.brightness} + 1U));
    const auto upper = unsigned{fade.remaining}, lower = 152U - upper;
    for (unsigned i = 0; i < upper / 2; ++i) {
        const auto amount = static_cast<std::uint8_t>(std::min(31U, i));
        fade.subtraction[upper - 1 - i * 2] = fade.subtraction[upper - i * 2] = amount;
        fade.subtraction[lower + i * 2] = fade.subtraction[lower + 1 + i * 2] = amount;
    }
    fade.remaining = static_cast<std::uint8_t>(upper - 2);
}
void apply_battle_entry_fade(const BattleEntryFade& fade, RasterScene& scene,
                             BattleEntryFadeView view) {
    validate(fade);
    // C1/0328 switches the window and the opening ramp on the same
    // channel. Preserve the effect's own operands, masks and blend modes.
    if (fade.effect_window) {
        if (scene.intensity.empty())
            scene.intensity.assign(scene.height, fade.brightness);
        else
            for (auto& level : scene.intensity)
                level = std::min(level, fade.brightness);
        return;
    }
    if (scene.height < 152 || !scene.affine_layers.empty() || !scene.blend_rows.empty())
        throw std::invalid_argument("Unsupported battle fade composition");
    for (const auto& layer : scene.layers)
        if (layer.lines.size() < 151)
            throw std::invalid_argument("Incomplete battle layer lines");
    const unsigned split = first_updated_row(fade, view);
    auto updated = fade;
    advance_battle_entry_fade(updated);
    std::vector<Rgb555> operands(scene.height);
    for (unsigned y = 0; y < 151; ++y)
        operands[y] = static_cast<Rgb555>(unsigned{(y < split ? fade : updated).subtraction[y]} * 1057U);
    std::vector<std::uint8_t> intensity(scene.height, fade.brightness);
    for (auto& layer : scene.layers)
        for (unsigned y = 0; y < 151; ++y) {
            layer.lines[y].blend = static_cast<ColorBlend>(FF6_ROM_VALUE_BATTLE_ENTRY_FADE_ARITHMETIC_0);
            layer.lines[y].operand = operands[y];
        }
    scene.adaptive_battle_opening=true;
    scene.operand_fallback_rows = std::move(operands);
    scene.intensity = std::move(intensity);
}
} // namespace ff6
