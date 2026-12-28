#pragma once
#include "ff6/battle_state.hpp"

namespace ff6 {
// C2/5A4D checks presence and status separately from ordinary target
// selection. Petrified or zombified characters can still be targeted.
inline std::uint16_t battle_present_targets(const BattleState& battle, std::uint16_t targets) {
    constexpr auto absent = status_mask(BattleStatus::dead) | status_mask(BattleStatus::hide);
    constexpr auto monster_only = status_mask(BattleStatus::petrify) | status_mask(BattleStatus::zombie);
    for (unsigned i = 0; i < 10; ++i) {
        const auto bit = 1U << (i < 4 ? i : i + 4);
        if (!(targets & bit)) continue;
        const auto& status = battle.status.targets[i];
        if (!status.present || (status.active & (i < 4 ? absent : absent | monster_only)))
            targets &= static_cast<std::uint16_t>(~bit);
    }
    return targets;
}
} // namespace ff6
