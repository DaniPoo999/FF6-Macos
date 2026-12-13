#include "ff6/advance_tiers.hpp"
#include "ff6/battle_formation.hpp"
#include <algorithm>

namespace ff6 {
AdvanceTierPortraits::AdvanceTierPortraits(const ContentPack& pack) {
    const auto data = load_battle_formation_data(pack);
    // Same sequence of backgrounds as advance_final_tier. Loading from
    // this pack also selects the user's restored or US artwork.
    for (unsigned tier = 0; tier < 3; ++tier) {
        const auto background = load_battle_background(pack, static_cast<std::uint8_t>(51 + tier));
        const auto& formation = data.formations.at(tier == 0 ? 471U : 511U + tier);
        for (const auto& m : formation.monsters) {
            if (!m.monster || !m.present || *m.monster < 343 || *m.monster > 351) continue;
            const auto x = std::clamp(int(m.x_tiles) * 8 - 56, 0, 128);
            const auto y = std::clamp(int(m.y_tiles) * 8 - 80, 0, 24);
            auto& view = portraits_.at(*m.monster - 343U);
            view = make_battle_background_layer(background, {x, y, 128, 128});
            for (auto& cell : view.cells) cell.depth = 8 * 256;
        }
    }
    for (const auto& view : portraits_)
        if (!view.columns) throw std::invalid_argument("Incomplete final tier portraits");
}

void AdvanceTierPortraits::draw(RasterScene& scene, std::uint16_t identity) const {
    auto layer = portraits_.at(identity - 343U);
    layer.lines.resize(scene.height);
    for (auto& line : layer.lines) {
        line.offset_x = -12;
        line.offset_y = -40;
        line.left = 12;
        line.right = 140;
    }
    scene.layers.push_back(std::move(layer));
}
} // namespace ff6
