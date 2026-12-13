#pragma once
#include "ff6/battle_formation.hpp"

namespace ff6 {
inline constexpr std::string_view advance_enemy_actions_resource = "mod_gba_enemy_actions_v1";
inline constexpr std::string_view advance_enemy_actions_hash =
    "1e0c5ac51aa51720eff41e38956b08d55e61912e5e46e56e082d2dfb7f27138f";

struct AdvanceEnemyActions {
    static constexpr std::size_t first = 384, count = 39;
    template <std::size_t N> using Rows = std::array<std::array<std::uint8_t, N>, count>;
    Rows<4> control;
    Rows<2> sketch;
};
Bytes extract_advance_enemy_actions(ByteView gba);
AdvanceEnemyActions decode_advance_enemy_actions(ByteView resource);
AdvanceEnemyActions load_advance_enemy_actions(const ContentPack& pack);

// Confusion and Control share one set of four choices. Sketch has a
// separate pair. In either case the formation owns the identity namespace.
template <std::size_t N>
const std::array<std::uint8_t, N>& monster_action_choices(
    const std::array<std::array<std::uint8_t, N>, AdvanceEnemyActions::first>& native,
    const std::optional<AdvanceEnemyActions::Rows<N>>& extra,
    BattleFormationSource source, std::size_t identity) {
    if (identity < native.size())
        return native[identity];
    if (source != BattleFormationSource::advance || !extra || identity - native.size() >= extra->size())
        throw std::invalid_argument("Invalid battle monster action identity");
    return (*extra)[identity - native.size()];
}
} // namespace ff6
