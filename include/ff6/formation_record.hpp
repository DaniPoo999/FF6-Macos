#pragma once
#include "ff6/battle_formation.hpp"

namespace ff6 {
// Both cartridge releases use the same packed placement and property fields,
// with a different monster catalog size. 511 remains the empty slot sentinel.
inline BattleFormation decode_formation_record(ByteView prop, ByteView group,
                                              std::size_t monster_count) {
    if (prop.size() != 4 || group.size() != 15 || monster_count > 511)
        throw std::invalid_argument("Invalid battle formation record extent");
    BattleFormation out{};
    out.entrance = prop[0] & 15U;
    for (unsigned approach = 0; approach < 4; ++approach)
        out.allowed_approaches[approach] = (prop[0] & (16U << approach)) == 0;
    out.victory_music = (prop[1] & 2U) == 0;
    out.joker_doom = (prop[1] & 4U) == 0;
    out.leap = (prop[1] & 8U) == 0;
    out.character_ai_enabled = (prop[1] & 128U) != 0;
    out.character_ai = prop[2];
    if (out.character_ai_enabled && out.character_ai >= 24)
        throw std::invalid_argument("Formation character AI identity outside table");
    out.reserved_behavior = prop[1] & 0x71U;
    out.escape = (prop[3] & 1U) == 0;
    out.veldt = (prop[3] & 2U) == 0;
    out.preemptive = (prop[3] & 4U) == 0;
    out.song_slot = (prop[3] >> 3U) & 7U;
    out.continue_music = (prop[3] & 128U) != 0;
    out.reserved_music = prop[3] & 64U;
    out.graphics_layout = group[0] >> 4U;
    if (out.graphics_layout >= 13)
        throw std::invalid_argument("Formation graphics layout outside table");
    out.reserved_monsters = group[14] >> 6U;
    const unsigned backgrounds = ((group[0] & 15U) << 2U) | (group[1] >> 6U);
    for (unsigned slot = 0; slot < 6; ++slot) {
        auto& placement = out.monsters[slot];
        const unsigned identity = group[2 + slot] | (((group[14] >> slot) & 1U) << 8U);
        if (identity < monster_count)
            placement.monster = static_cast<std::uint16_t>(identity);
        else if (identity != 511)
            throw std::invalid_argument("Formation monster identity outside table");
        placement.present = (group[1] & (1U << slot)) != 0;
        placement.background_one = (backgrounds & (1U << slot)) != 0;
        placement.x_tiles = group[8 + slot] >> 4U;
        placement.y_tiles = group[8 + slot] & 15U;
    }
    return out;
}
} // namespace ff6
