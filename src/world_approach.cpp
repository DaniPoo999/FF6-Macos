#include "ff6/world_map.hpp"
#include "rom-materials/approach_duration.macros.inc"
#include "rom-materials/approach_forward_step.macros.inc"
#include "rom-materials/approach_spotlight_height.macros.inc"
#include "rom-materials/approach_palette_bank.macros.inc"
#include "rom-materials/approach_fade_threshold.macros.inc"
#include "rom-materials/approach_red_gradient.macros.inc"
#include "rom-materials/approach_cyan_step.macros.inc"
#include "rom-materials/approach_cyan_intercept.macros.inc"
#include "rom-materials/approach_skyline_blend.macros.inc"
#include "rom-materials/approach_terrain_blend.macros.inc"
#include <algorithm>
#include "world_spotlight.hpp"

namespace ff6 {
constexpr auto skyline_arithmetic = static_cast<ColorBlend>(FF6_ROM_VALUE_APPROACH_SKYLINE_BLEND_0);
constexpr auto terrain_arithmetic = static_cast<ColorBlend>(FF6_ROM_VALUE_APPROACH_TERRAIN_BLEND_0);
void advance_world_approach(const WorldAssets& assets, WorldApproach& scene, WorldState& world) {
    if (scene.frame >= FF6_ROM_VALUE_APPROACH_DURATION_0) return;
    if (!scene.frame)
        for (auto& row : scene.windows) row = {255, 0, 255, 0};
    auto& vehicle = world.vehicle.value();
    if (scene.skyline_scroll + FF6_ROM_VALUE_APPROACH_SKYLINE_SCROLL_2 <
        FF6_ROM_VALUE_APPROACH_SKYLINE_SCROLL_1)
        scene.skyline_scroll += FF6_ROM_VALUE_APPROACH_SKYLINE_SCROLL_2;
    const unsigned y = (unsigned{world.y} * 256 + vehicle.fraction_y + FF6_ROM_VALUE_APPROACH_FORWARD_STEP_0) & 0xfffffU;
    world.y = static_cast<std::uint16_t>(y / 256);
    vehicle.fraction_y = static_cast<std::uint8_t>(y & 255U);
    // The source visits one of four pairs per picture; two pairs share each
    // visible window. Do not update all searchlights simultaneously.
    const unsigned pair = (scene.frame + 1U) & 3U, window = (pair & 1U) * 2;
    constexpr std::array<unsigned, 8> bases{
#include "rom-materials/approach_spotlight_bases.inc"
};
    spotlight_edge(scene.windows, window, scene.tops[pair * 2], bases[pair * 2], 0, FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0);
    spotlight_edge(scene.windows, window + 1, scene.tops[pair * 2 + 1], bases[pair * 2 + 1], 0, FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0);
    constexpr std::array<unsigned, 4> rates{
#include "rom-materials/approach_spotlight_rates.inc"
}, centers{
#include "rom-materials/approach_spotlight_centers.inc"
}, widths{
#include "rom-materials/approach_spotlight_widths.inc"
};
    auto& angle = scene.angles[pair];
    angle = static_cast<std::uint16_t>((angle + rates[pair]) % 360);
    const int offset = static_cast<int>(assets.sine.at(angle % 180) / 8) * (angle < 180 ? 1 : -1);
    const int center = static_cast<int>(centers[pair]) + offset;
    scene.tops[pair * 2 + 1] = wrap8(static_cast<unsigned>(center + static_cast<int>(widths[pair])));
    // The preceding byte addition clears carry at these bounded coordinates;
    // SBC therefore subtracts width plus one for the left edge.
    scene.tops[pair * 2] = wrap8(static_cast<unsigned>(center - static_cast<int>(widths[pair]) - 1));
    // EE/0AEB presents the step before computing the next target.
    // The target therefore uses the count on entry to this picture.
    const unsigned remaining = unsigned{FF6_ROM_VALUE_APPROACH_DURATION_0} - scene.frame;
    const unsigned target = remaining < FF6_ROM_VALUE_APPROACH_FADE_THRESHOLD_0 ? remaining / 16 : 15;
    if (scene.brightness < target) ++scene.brightness;
    else if (scene.brightness > target) --scene.brightness;
    ++scene.frame;
}
void compose_world_approach(const WorldAssets& assets, const WorldApproach& approach,
                            RasterScene& scene) {
    if (assets.approach_cells.size() != 2048 || assets.approach_tiles.empty())
        throw std::invalid_argument("Missing Vector approach skyline");
    const int margin=(int(scene.width)-256)/2;
    const int inset=(int(scene.height)-224)/2;
    TileLayer skyline;
    skyline.columns = skyline.rows = 32;
    if(margin){skyline.adaptive_mode=AdaptiveTileMode::mirrored;skyline.adaptive_margin=margin;}
    skyline.tiles = assets.approach_tiles;
    skyline.palettes.resize(8);
    skyline.palettes[FF6_ROM_VALUE_APPROACH_PALETTE_BANK_0] = assets.approach_colors;
    skyline.cells.resize(1024);
    for (unsigned i = 0; i < 1024; ++i) {
        const unsigned cell = read16(assets.approach_cells, i * 2);
        skyline.cells[i] = {cell & 1023U, (cell >> 10U) & 7U, 2,
                            (cell & 16384U) != 0, (cell & 32768U) != 0};
    }
    skyline.lines.resize(scene.height);
    // The top span adds the skyline to itself inside either searchlight;
    // outside the windows it keeps the base color. The lower terrain span
    // subtracts a fixed gradient. These are independent native blend owners.
    AffineLayer lighting;
    lighting.columns=static_cast<std::uint16_t>((scene.width+7U)/8U);lighting.rows=static_cast<std::uint16_t>((scene.height+7U)/8U);
    const auto cells=std::size_t{lighting.columns}*lighting.rows;
    lighting.tiles.resize(cells);lighting.cells.resize(cells);lighting.lines.resize(scene.height);
    lighting.visible = false; lighting.operand = true;
    std::copy(assets.approach_colors.begin(), assets.approach_colors.end(), lighting.colors.begin());
    for (std::size_t i = 0; i < cells; ++i) lighting.cells[i] = static_cast<std::uint32_t>(i);
    scene.operand_fallback_rows.resize(scene.height);
    scene.backdrop_mix = {terrain_arithmetic, terrain_arithmetic};
    skyline.mix = {skyline_arithmetic, ColorBlend::none};
    for (unsigned y = 0; y < scene.height; ++y) {
        const int logical=int(y)-inset;
        auto& row = skyline.lines[y];
        row.enabled = logical < FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0; row.left = 0; row.right = scene.width;
        // Arithmetic floor for a negative initial signed scroll byte.
        row.offset_y = (approach.skyline_scroll < 0
                           ? -((-approach.skyline_scroll + 255) / 256)
                           : approach.skyline_scroll / 256) + 1 - inset;
        lighting.lines[y].enabled = row.enabled;
        lighting.lines[y].source_y = static_cast<int>(y * 256);
        lighting.lines[y].left=static_cast<std::uint16_t>(margin); lighting.lines[y].right=static_cast<std::uint16_t>(256+margin);
        // Each light is refreshed on a different tick. Extend the lines
        // from the published windows, never the next animation's endpoints.
        auto windows = approach.windows[static_cast<unsigned>(std::clamp(logical,0,(FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1)))];
        if(logical<0)for(unsigned edge=0;edge<4;++edge){
            const int delta=(int(approach.windows[(FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1)][edge])-windows[edge])*logical;
            windows[edge]=static_cast<std::uint8_t>(std::clamp(windows[edge]+(delta+(delta<0?-((FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1) / 2):((FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1) / 2)))/(FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1),0,255));
        }
        for (unsigned x = 0; row.enabled && x < 256; ++x) {
            const bool lit = (x >= windows[0] && x <= windows[1]) ||
                             (x >= windows[2] && x <= windows[3]);
            const unsigned sy = static_cast<unsigned>(static_cast<int>(y) + row.offset_y) & 255U;
            const auto& cell = skyline.cells[sy / 8 * 32 + x / 8];
            const unsigned px = cell.flip_x ? 7 - x % 8 : x % 8;
            const unsigned py = cell.flip_y ? 7 - sy % 8 : sy % 8;
            const auto dest=static_cast<unsigned>(int(x)+margin);
            lighting.tiles[y / 8 * lighting.columns + dest / 8][y % 8 * 8 + dest % 8] =
                lit ? assets.approach_tiles.at(cell.tile)[py * 8 + px] : 0;
        }
        if (logical >= FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0) {
            const unsigned distance = static_cast<unsigned>(logical - (FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1));
            const unsigned red = (unsigned{FF6_ROM_VALUE_APPROACH_RED_GRADIENT_0} -
                                  distance * FF6_ROM_VALUE_APPROACH_RED_GRADIENT_1) / 256;
            // The extracted affine intercept also covers the compiler-folded
            // constant. Convert back to the first-sample origin for this loop.
            const unsigned cyan = (unsigned{FF6_ROM_VALUE_APPROACH_CYAN_INTERCEPT_0} -
                (FF6_ROM_VALUE_APPROACH_SPOTLIGHT_HEIGHT_0 - 1U) * FF6_ROM_VALUE_APPROACH_CYAN_STEP_0 -
                distance * FF6_ROM_VALUE_APPROACH_CYAN_STEP_0) / 256;
            scene.operand_fallback_rows[y] = static_cast<Rgb555>(red | (cyan << 5) | (cyan << 10));
        }
    }
    for (auto& ground : scene.affine_layers)
        ground.mix = {terrain_arithmetic, terrain_arithmetic};
    scene.affine_layers.push_back(std::move(lighting));
    scene.layers.push_back(std::move(skyline));
}
} // namespace ff6
